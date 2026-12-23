// Bills Board firmware -- Phase 4: WiFi (captive portal), NTP, relay polling, all screens, event
// animations, demo mode. Drawing is portable (src/render): screens draw into a Frame, display.cpp shows it.
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "colors.h"
#include "config.h"
#include "display.h"
#include "health.h"
#include "model/bills_state.h"
#include "model/brightness.h"
#include "model/demo.h"
#include "model/event_player.h"
#include "model/panel_reinit.h"
#include "net.h"
#include "ota.h"
#include "pins.h"
#include "relay.h"
#include "render/frame.h"
#include "render/screens.h"
#include "watchdog.h"

#ifndef BB_DEMO
#define BB_DEMO 0   // -DBB_DEMO=1 boots straight into demo mode (pio env "demo")
#endif

static Frame frame;
static Frame shown;            // what is on the panel now (present only on change)
static bool haveShown = false;

// Serial-driven overrides for hardware checks.
enum class Override : uint8_t { None, Calibration, TestOrientation, TestBars };
static Override override_ = Override::None;
static uint8_t calLevel = CAL_START;
static uint32_t lastOnlineMs = 0;

// Night dimming (SPEC section 7): the target comes from the clock and the relay state, the fader walks the panel
// there over ~2 s. `+` / `-` outside calibration take manual control until `x`.
static BrightnessFader fader;
static bool faderStarted = false;
static bool manualBrightness = false;

// Last played event id in NVS (namespace "bb", key "evid"), so a reboot never replays the same event.
class NvsEventIdStore : public EventIdStore {
 public:
  void load(char *out, size_t n) override {
    Preferences p;
    p.begin("bb", false);   // read-write: opening a missing namespace read-only logs an error
    const String v = p.isKey("evid") ? p.getString("evid", "") : String();   // isKey: a missing key logs NOT_FOUND
    p.end();
    strncpy(out, v.c_str(), n - 1);
    out[n - 1] = 0;
  }
  void save(const char *id) override {
    Preferences p;
    p.begin("bb", false);
    p.putString("evid", id);
    p.end();
  }
};
static NvsEventIdStore evStore;
static EventPlayer player(&evStore);
static bool prevMock = false;

// Demo mode (serial `d`, or -DBB_DEMO=1): loops every screen and animation with built-in sample data.
static bool demoOn = false;
static int demoIdx = 0;
static uint32_t demoStepStart = 0;
static bool demoAnimStarted = false;

// Panel self-heal (SPEC section 7): full display restart every PANEL_REINIT_MS, and at once when the register health
// check fails PANEL_HEALTH_FAILS times in a row (model/panel_reinit.*).
static uint32_t lastPanelRestartMs = 0;
static uint32_t lastHealthCheckMs = 0;
static uint32_t lastHealthRestartMs = 0;
static int healthBad = 0;
constexpr int PANEL_STRESS_DEFAULT = 100;
constexpr int PANEL_STRESS_MAX = 500;   // a rebuild takes tens of ms; the task watchdog is fed every iteration anyway

static int pct(uint8_t b) { return (b * 100 + 127) / 255; }

// ---------------------------------------------------------------- hardware test screens
static void drawOrientation(Frame &f) {
  f.clear();
  const uint32_t g = COLOR_DGRAY;
  f.rect(0, 0, FRAME_W - 1, 0, g);
  f.rect(0, FRAME_H - 1, FRAME_W - 1, FRAME_H - 1, g);
  f.rect(0, 0, 0, FRAME_H - 1, g);
  f.rect(FRAME_W - 1, 0, FRAME_W - 1, FRAME_H - 1, g);
  drawText(f, "TOP", 2, 2, COLOR_WHITE);
  const int ax = 57;   // up arrow, top-right
  f.rect(ax, 2, ax + 1, 3, COLOR_WHITE);
  f.rect(ax - 2, 4, ax + 3, 5, COLOR_WHITE);
  f.rect(ax, 6, ax + 1, 10, COLOR_WHITE);
  drawTextCentered(f, "BOTTOM", 22, COLOR_WHITE);
  f.set(0, 0, COLOR_GREEN);                          // top-left
  f.set(FRAME_W - 1, FRAME_H - 1, COLOR_RED);        // bottom-right
}

static void drawColorBars(Frame &f) {
  static const uint32_t bars[8] = {COLOR_BLUE,  COLOR_RED,  COLOR_WHITE, COLOR_YELLOW,
                                   COLOR_AMBER, COLOR_GRAY, COLOR_GREEN, COLOR_BROWN};
  for (int i = 0; i < 8; i++) f.rect(i * 8, 0, i * 8 + 7, FRAME_H - 1, bars[i]);
}

// ---------------------------------------------------------------- serial
static void printHelp() {
  Serial.println("Commands:");
  Serial.println("  h          help");
  Serial.println("  s          status: state, screen, WiFi, RSSI, time, last poll");
  Serial.println("  S          soak stats: uptime, reset reason, min heap, max loop gap, polls, safe mode");
  Serial.println("  r          poll the relay now");
  Serial.println("  m <name>   show a relay mock fixture (m list = names, m live = back to real data)");
  Serial.println("  a <type>   play an animation now: td | xp | 2pt | fg | safety | int | fumble | take | win");
  Serial.println("  d          toggle demo mode: loop every screen and animation (no network needed)");
  Serial.println("  W          erase saved WiFi and reboot into the setup portal (same as BOOT held 5 s)");
  Serial.println("  t          hardware test screens: orientation -> color bars -> off");
  Serial.println("  w          calibration: full-screen white, up to BRIGHTNESS_CAP");
  Serial.println("  + / -      brightness up / down (step 8, max = cap); pauses night dimming until x");
  Serial.println("  c          show the current cap");
  Serial.println("  x          exit calibration / test screen; resume automatic day/night brightness");
  Serial.println("  v          version, channel, running partition, OTA state");
  Serial.println("  u          check for a firmware update now (Enter); respects the in-game guard");
  Serial.println("  u!         same, but forces the update even during a game (Enter)");
#ifdef BB_DEV_TOOLS
  Serial.println("  K          dev: steal the OE pin (dark panel; the health check should restart it within ~2 s)");
  Serial.println("  J          dev: FM6126A output-enable off (dark panel; only the 5-min timer or i fixes it)");
#endif
  Serial.println("  i          restart the display now (self-heal: also every 5 min, and when the health check fails)");
  Serial.println("  I <n>      stress: n display restarts back to back (default 100, max 500), heap before/after (Enter)");
  Serial.println("  k          panel health check now (LCD_CAM running, pins routed)");
}

static void printBanner() {
  Serial.println();
  Serial.println("=== Bills Board ===");
  Serial.printf("firmware %s, channel %s\n", FW_VERSION, BB_CHANNEL);
  Serial.printf("flash %u MB, PSRAM %u MB, free heap %u\n", (unsigned)(ESP.getFlashChipSize() / (1024 * 1024)),
                (unsigned)(ESP.getPsramSize() / (1024 * 1024)), (unsigned)ESP.getFreeHeap());
  Serial.printf("panel %dx%d, ROTATE_180=%d, BRIGHTNESS_CAP=%u (%d%%), day=%u night=%u (22:00-07:00 ET, day while a game is live)\n",
                PANEL_W, PANEL_H, (int)ROTATE_180, (unsigned)BRIGHTNESS_CAP, pct(BRIGHTNESS_CAP), (unsigned)BRIGHTNESS_DAY,
                (unsigned)BRIGHTNESS_NIGHT);
  Serial.printf("relay %s\n", RELAY_URL);
  printHelp();
}

static void printStatus() {
  BillsState s;
  const bool have = relayGet(s);
  const RelayStatus st = relayStatus();
  char net[200];
  netDescribe(net, sizeof net);
  Serial.printf("state=%s q=%s %d-%d poll=%ds stale=%d brk=%s\n", have ? gameStateName(s.state) : "(none yet)",
                have ? s.q : "", have ? s.bufScore : 0, have ? s.oppScore : 0, have ? s.poll : 0,
                have ? (int)s.stale : 0, have && s.brk != Brk::None ? breakLabel(s.brk) : "-");
  Serial.printf("%s\n", net);
  Serial.printf("safe mode=%s brightness=%u%s\n", healthSafeMode() ? "ACTIVE" : "off", currentBrightness(),
                manualBrightness ? " (manual, x resumes auto)" : "");
  const uint32_t now = millis();
  Serial.printf("polls=%u last=%s http=%d fails=%d lastGood=%s next=%us mock=%s uptime=%us heap=%u\n",
                (unsigned)st.polls, st.polls ? (st.lastOk ? "ok" : "FAIL") : "-", st.lastHttp, st.fails,
                st.lastGoodMs ? (String((now - st.lastGoodMs) / 1000) + "s ago").c_str() : "never",
                (unsigned)(st.nextPollInMs / 1000), st.mock ? "on" : "off", (unsigned)(now / 1000),
                (unsigned)ESP.getFreeHeap());
}

static void showCalibration() {
  setBrightnessRaw(calLevel);
  frame.clear(rgb(255, 255, 255));
  displayPresent(frame);
  haveShown = false;
  Serial.printf("brightness=%u (%d%%)\n", calLevel, pct(calLevel));
}

static void leaveOverride() {
  if (override_ == Override::Calibration) {
    setBrightnessCapped(BRIGHTNESS_CAP);
    Serial.printf("calibration off; brightness restored to cap %u, automatic day/night resumes\n", BRIGHTNESS_CAP);
  }
  fader.jumpTo(currentBrightness());   // whatever is on the panel now: auto dimming fades on from there
  manualBrightness = false;
  override_ = Override::None;
  haveShown = false;   // redraw the normal screen
}

static void cycleTest() {
  if (override_ == Override::Calibration) {
    setBrightnessCapped(BRIGHTNESS_CAP);
    fader.jumpTo(BRIGHTNESS_CAP);
  }
  if (override_ == Override::None) override_ = Override::TestOrientation;
  else if (override_ == Override::TestOrientation) override_ = Override::TestBars;
  else {
    leaveOverride();
    Serial.println("test screens off");
    return;
  }
  frame.clear();
  if (override_ == Override::TestOrientation) drawOrientation(frame);
  else drawColorBars(frame);
  displayPresent(frame);
  haveShown = false;
  Serial.println(override_ == Override::TestOrientation ? "test: ORIENTATION" : "test: COLOR BARS");
}

static void calStep(int delta) {
  if (override_ != Override::Calibration) {
    int v = (int)currentBrightness() + delta;
    if (v < CAL_MIN) v = CAL_MIN;
    setBrightnessCapped((uint8_t)v);
    fader.jumpTo(currentBrightness());
    manualBrightness = true;   // auto dimming would fight this: paused until x
    Serial.printf("screen brightness=%u (%d%%), cap %u (automatic day/night paused; x resumes)\n", currentBrightness(),
                  pct(currentBrightness()), BRIGHTNESS_CAP);
    return;
  }
  int v = (int)calLevel + delta;
  if (v < CAL_MIN) v = CAL_MIN;
  if (v > CAL_MAX) v = CAL_MAX;
  calLevel = (uint8_t)v;
  showCalibration();
}

static void stopDemo() {
  if (!demoOn) return;
  demoOn = false;
  player.stop();
  haveShown = false;
  Serial.println("demo off");
}

static void startDemo() {
  if (healthSafeMode()) {
    Serial.println("safe mode: demo is disabled (animations are off)");
    return;
  }
  leaveOverride();
  player.stop();
  demoOn = true;
  demoIdx = 0;
  demoStepStart = millis();
  demoAnimStarted = false;
  haveShown = false;
  Serial.println("demo on (d again to stop)");
  Serial.printf("demo: %s\n", demoStep(0).name);
}

static void printRestart(const char *what, const PanelRestartResult &r) {
  Serial.printf("panel: %s #%u: %s, dark %u us, with redraw %u us\n", what, (unsigned)displayRestartStats().restarts,
                !r.ok ? "FAILED (no panel)" : r.rebuilt ? "rebuilt" : "in place (low memory)", (unsigned)r.darkUs,
                (unsigned)r.totalUs);
}

static void forcePanelRestart() {
  if (otaUpdating(nullptr)) {
    Serial.println("panel: an OTA update is running; restart refused");
    return;
  }
  const PanelRestartResult r = displayRestart();
  lastPanelRestartMs = millis();   // the periodic one counts from here
  printRestart("restart", r);
}

static void printPanelHealth() {
  char why[96];
  if (displayHealthy(why, sizeof why)) Serial.println("panel health: ok");
  else Serial.printf("panel health: FAIL: %s\n", why);
}

// Serial `I <n>`: n full restarts back to back. Each frees and re-allocates the panel's frame buffers, DMA descriptors
// and GDMA channel, so a leak shows as a falling free heap (other tasks, e.g. a relay poll, can move it by a few
// hundred bytes either way). The DMA-capable figure is where the frame buffers live.
static void stressPanelRestart(const char *arg) {
  if (otaUpdating(nullptr)) {
    Serial.println("panel: an OTA update is running; stress refused");
    return;
  }
  int n = PANEL_STRESS_DEFAULT;
  if (*arg) {
    char *end = nullptr;
    const long v = strtol(arg, &end, 10);
    if (!end || *end || v < 1) {
      Serial.printf("usage: I <n>   (1..%d)\n", PANEL_STRESS_MAX);
      return;
    }
    n = v > PANEL_STRESS_MAX ? PANEL_STRESS_MAX : (int)v;
  }
  const uint32_t heap0 = ESP.getFreeHeap();
  const uint32_t dma0 = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  const uint32_t blk0 = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  Serial.printf("panel stress: %d restarts; before: heap %u, DMA heap %u (largest block %u)\n", n, (unsigned)heap0,
                (unsigned)dma0, (unsigned)blk0);
  Serial.flush();
  const uint32_t t0 = millis();
  uint32_t maxDark = 0, maxTotal = 0;
  int rebuilt = 0, failed = 0;
  for (int i = 0; i < n; i++) {
    wdtFeed();
    const PanelRestartResult r = displayRestart();
    if (r.darkUs > maxDark) maxDark = r.darkUs;
    if (r.totalUs > maxTotal) maxTotal = r.totalUs;
    rebuilt += r.rebuilt;
    failed += !r.ok;
  }
  const uint32_t ms = millis() - t0;
  lastPanelRestartMs = millis();
  const uint32_t heap1 = ESP.getFreeHeap();
  const uint32_t dma1 = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  const uint32_t blk1 = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  Serial.printf("panel stress: done in %u ms (%d rebuilt, %d in place, %d failed); max dark %u us, max with redraw %u us\n",
                (unsigned)ms, rebuilt, n - rebuilt - failed, failed, (unsigned)maxDark, (unsigned)maxTotal);
  Serial.printf("panel stress: after:  heap %u (%+d), DMA heap %u (%+d), largest block %u (%+d)\n", (unsigned)heap1,
                (int)(heap1 - heap0), (unsigned)dma1, (int)(dma1 - dma0), (unsigned)blk1, (int)(blk1 - blk0));
  printPanelHealth();
}

// Every PANEL_HEALTH_CHECK_MS: register health check; then the 5-minute timer. Runs after this pass's frame is on the
// panel, so a restart redraws the current screen.
static void panelSelfHeal(bool otaBusy) {
  const uint32_t now = millis();
  if (now - lastHealthCheckMs >= PANEL_HEALTH_CHECK_MS) {
    lastHealthCheckMs = now;
    char why[96];
    if (displayHealthy(why, sizeof why)) {
      healthBad = 0;
    } else if (++healthBad == 1) {
      Serial.printf("panel health: FAIL: %s\n", why);
    }
    if (panelHealthRestartDue(now, lastHealthRestartMs, healthBad, otaBusy)) {
      Serial.printf("panel health: %d failed checks in a row, restarting the display\n", healthBad);
      const PanelRestartResult r = displayRestart(true);
      lastHealthRestartMs = lastPanelRestartMs = millis();
      healthBad = 0;
      printRestart("health restart", r);
      return;
    }
  }
  if (panelReinitDue(now, lastPanelRestartMs, player.active(), otaBusy)) {
    const PanelRestartResult r = displayRestart();
    lastPanelRestartMs = millis();
    if (!r.ok || !r.rebuilt) printRestart("timer restart", r);   // the normal case stays quiet (counted in S)
  }
}

static void handleLine(char *line) {   // "m <name>", "a <type>", "u", "u!" or "I <n>"
  char *arg = line + 1;
  while (*arg == ' ') arg++;
  char *end = arg + strlen(arg);
  while (end > arg && (end[-1] == ' ' || end[-1] == '\r')) *--end = 0;
  if (line[0] == 'I') {
    stressPanelRestart(arg);
    return;
  }
  if (line[0] == 'u') {
    if (!*arg) otaRequestCheck(false);
    else if (!strcmp(arg, "!")) otaRequestCheck(true);
    else Serial.println("usage: u | u!");
    return;
  }
  if (line[0] == 'a') {
    const AnimId id = animForCommand(arg);
    if (id == AnimId::None) {
      Serial.println("usage: a <td|xp|2pt|fg|safety|int|fumble|take|win>");
    } else if (healthSafeMode()) {
      Serial.println("safe mode: animations are off");
    } else {
      leaveOverride();
      player.playDirect(id, millis());
      Serial.printf("animation: %s\n", animFor(id)->name);
    }
    return;
  }
  if (!*arg) {
    Serial.println("usage: m <name> | m list | m live");
  } else if (!strcmp(arg, "list")) {
    relayListMocks();
  } else {
    relayShowMock(arg);
  }
}

static void handleChar(char c) {
  switch (c) {
    case 'h': case '?': printHelp(); break;
    case 's': printStatus(); break;
    case 'S': healthPrintSummary(); break;
#ifdef BB_DEV_TOOLS
    // Dev-board-only fault injection for testing the watchdog and the crash fallback (not in mom builds).
    case 'P':
      Serial.println("dev: abort() -> panic reset (counts as a crash)");
      Serial.flush();
      abort();
      break;
    case 'K':
      Serial.println("dev: OE pin taken from LCD_CAM and held high (panel dark); the health check should restart it");
      displayInjectFault(1);
      break;
    case 'J':
      Serial.println("dev: FM6126A registers rewritten with output enable OFF; expect dark until the timer or i");
      displayInjectFault(2);
      break;
    case 'H':
      Serial.println("dev: hanging the loop task for 40 s (task watchdog should reset at 30 s)");
      Serial.flush();
      { const uint32_t t0 = millis(); while (millis() - t0 < 40000) { } }
      Serial.println("dev: hang ended WITHOUT a watchdog reset (unexpected)");
      break;
#endif
    case 'r':
      if (relayStatus().mock) Serial.println("a mock is showing: use \"m live\" to go back to real data");
      else {
        relayForcePoll();
        Serial.println("polling now");
      }
      break;
    case 'd':
      if (demoOn) stopDemo();
      else startDemo();
      break;
    case 'W': netEraseAndReboot(); break;
    case 't': cycleTest(); break;
    case 'w':
      if (override_ != Override::Calibration) {
        override_ = Override::Calibration;
        calLevel = CAL_START;
        Serial.println("Calibration: full white, max = BRIGHTNESS_CAP (raise only with a USB meter, < 2.5 A)");
      }
      showCalibration();
      break;
    case '+': case '=': calStep(CAL_STEP); break;
    case '-': case '_': calStep(-(int)CAL_STEP); break;
    case 'c':
      Serial.printf("BRIGHTNESS_CAP=%u (%d%%), day=%u night=%u, current=%u (%d%%)\n", BRIGHTNESS_CAP, pct(BRIGHTNESS_CAP),
                    (unsigned)BRIGHTNESS_DAY, (unsigned)BRIGHTNESS_NIGHT, currentBrightness(), pct(currentBrightness()));
      break;
    case 'x': leaveOverride(); break;
    case 'v': otaPrintInfo(); break;
    case 'i': forcePanelRestart(); break;
    case 'k': printPanelHealth(); break;
    case '\r': case '\n': case ' ': break;
    default: Serial.printf("unknown command '%c' (h for help)\n", c); break;
  }
}

// Single keys act immediately (the monitor sends each keystroke); 'm', 'a', 'u' and 'I' start a line that ends at Enter.
static void pollSerial() {
  static char line[48];
  static size_t len = 0;
  static bool lineMode = false;
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (!lineMode) {
      if (c == 'm' || c == 'a' || c == 'u' || c == 'I') {
        lineMode = true;
        len = 0;
        line[len++] = c;
        Serial.print(c);
      } else {
        handleChar(c);
      }
      continue;
    }
    if (c == '\n' || c == '\r') {
      Serial.println();
      line[len] = 0;
      lineMode = false;
      handleLine(line);
    } else if ((c == 8 || c == 127) && len > 1) {
      len--;
      Serial.print("\b \b");
    } else if (c >= 32 && len < sizeof line - 1) {
      line[len++] = c;
      Serial.print(c);
    }
  }
}

// ---------------------------------------------------------------- normal screens + animations
// Show `frame` on the panel only when it changed (the countdown/clock change every second).
static void presentIfChanged() {
  if (!haveShown || memcmp(frame.rgb, shown.rgb, sizeof frame.rgb) != 0) {
    displayPresent(frame);
    memcpy(shown.rgb, frame.rgb, sizeof frame.rgb);
    haveShown = true;
  }
  otaNoteScreenPresented();   // rollback gate: this image has drawn a real screen
}

// Draws the current animation position into `frame` (baked frame, or the dynamic live/final last frame).
static void drawAnimation(const AnimPos &pos, const BillsState &s, const SelectInput &in) {
  const Anim *a = animFor(pos.anim);
  if (pos.tail) {
    renderAnimTail(frame, a->tail, s, in);
  } else if (!animDecodeFrame(*a, pos.frame, frame)) {
    frame.clear();   // corrupt data: never crash, just blank
  }
}

static void runDemo(uint32_t now) {
  const DemoStep &step = demoStep(demoIdx);
  BillsState s;
  SelectInput in;
  demoPrepare(step, now - demoStepStart, s, in);
  bool done = false;
  if (step.anim == AnimId::None) {
    renderScreen(frame, chooseScreen(s, in), s, in);
    done = now - demoStepStart >= step.ms;
  } else {
    if (!demoAnimStarted) {
      player.playDirect(step.anim, now);
      demoAnimStarted = true;
    }
    player.update(now);
    const AnimPos pos = player.position(now);
    if (pos.active) drawAnimation(pos, s, in);
    else done = true;
  }
  presentIfChanged();
  if (done) {
    demoIdx = (demoIdx + 1) % demoStepCount();
    demoStepStart = now;
    demoAnimStarted = false;
    Serial.printf("demo: %s\n", demoStep(demoIdx).name);
  }
}

// Day/night brightness target (22:00-07:00 ET = night, except while a game is live), faded in over ~2 s.
static void applyAutoBrightness(uint32_t now, int64_t epoch, GameState state) {
  if (override_ != Override::None || manualBrightness) return;
  const uint8_t target = brightnessForEpoch(epoch, state);
  if (!faderStarted) {   // first pass: no fade
    fader.begin(target);
    faderStarted = true;
  }
  const uint8_t v = fader.update(target, now);
  if (v != currentBrightness()) setBrightnessCapped(v);
}

static void drawNormal() {
  const uint32_t now = millis();
  if (demoOn) {
    runDemo(now);
    return;
  }
  BillsState s;
  bool mock = false;
  relayGet(s, &mock);   // leaves s invalid (default) if nothing arrived yet
  if (prevMock && !mock) player.clearMock();
  prevMock = mock;

  // Safe mode (crash fallback): no animations. Events are marked handled without playing, so a stale one never
  // replays when safe mode ends.
  const bool safe = healthSafeMode();
  if (safe) {
    player.skip(s, mock);
  } else {
    // A new event id starts its animation (once); a newer one mid-animation queues. Mocks play but never persist.
    const EventDecision d = player.onState(s, now, mock);
    if (d != EventDecision::Ignored) {
      Serial.printf("event %s%s%s id=%s -> %s%s\n", s.eventType, s.eventKind[0] ? "/" : "", s.eventKind, s.eventId,
                    d == EventDecision::Started ? "playing" : "queued", mock ? " (mock, not saved)" : "");
    }
    player.update(now);
  }

  const RelayStatus st = relayStatus();
  if ((netConnected() && st.fails == 0) || st.mock) lastOnlineMs = now;

  SelectInput in;
  in.portalOpen = netPortalOpen();
  in.offlineLong = (now - lastOnlineMs) > OFFLINE_SCREEN_MS;
  in.safeMode = safe;
  // Live game with no good poll for 3 min: keep the screen, but no frozen clock (the down line replaces it).
  in.liveStale = !st.mock && st.lastGoodMs != 0 && (now - st.lastGoodMs) > LIVE_STALE_MS;
  in.downPhase = (now % (LIVE_CLOCK_MS + LIVE_DOWN_MS)) >= LIVE_CLOCK_MS;
  in.phaseMs = now;
  // Board clock (NTP, else relay ts). A mock shows its own frozen time so fixtures stay reproducible.
  in.now = (st.mock && s.ts) ? s.ts : (netClockPlausible() ? (int64_t)time(nullptr) : 0);

  // When did the final score first appear? (shown until 06:00 the next day, SPEC section 5)
  static GameState prevState = GameState::None;
  static int64_t postSince = 0;
  if (s.valid && s.state == GameState::Post) {
    if (prevState != GameState::Post) postSince = 0;
    if (postSince == 0) postSince = in.now;   // first sight of the final (stays 0 until the clock is known)
  } else {
    postSince = 0;
  }
  prevState = s.valid ? s.state : GameState::None;
  in.postSince = postSince;

  applyAutoBrightness(now, in.now, s.valid ? s.state : GameState::None);

  const AnimPos pos = player.position(now);
  if (pos.active) {
    drawAnimation(pos, s, in);
  } else {
    renderScreen(frame, chooseScreen(s, in), s, in);
  }
  presentIfChanged();
}

// ---------------------------------------------------------------- Arduino
void setup() {
  Serial.begin(115200);
  healthBegin();   // classify this boot's reset reason and update the crash record (RTC memory) right away
  wdtBegin();      // 30 s task watchdog; this (loop) task is subscribed, relay/OTA tasks subscribe themselves
  delay(1500);  // give the USB-CDC host a moment to attach so the banner is seen
  printBanner();
  healthLogBoot();

  if (!displayBegin()) {
    Serial.println("ERROR: display init failed (DMA buffer allocation?)");
    while (true) delay(1000);
  }
  screenSplash(frame);
  displayPresent(frame);

  player.begin();   // loads the last played event id from NVS
  Serial.printf("last played event id: \"%s\"\n", player.lastPlayedId());
  netBegin();
  relayBegin();
  otaBegin();   // rollback gate + nightly update task
  lastOnlineMs = millis();
  lastPanelRestartMs = millis();
  lastHealthRestartMs = millis() - PANEL_HEALTH_MIN_GAP_MS;   // a broken panel may be restarted at once
  printPanelHealth();   // also proves the health check reads "ok" on a good panel
  if (BB_DEMO && !healthSafeMode()) startDemo();
}

void loop() {
  wdtFeed();
  wdtSupervise();   // aborts if the relay/OTA task has been stuck in a network call too long
  healthLoop(millis());
  pollSerial();
  netLoop();
  int otaPct = 0;
  const bool otaBusy = otaUpdating(&otaPct);
  if (otaBusy) {   // download in progress (own task): show the UPDATING screen
    screenUpdating(frame, otaPct);
    presentIfChanged();
  } else if (override_ == Override::None) {
    drawNormal();
  }
  panelSelfHeal(otaBusy || otaUpdating(nullptr));
  delay(player.active() ? 5 : 20);
}
