// Bills Board firmware -- Phase 3: WiFi (captive portal), NTP, relay polling, live/final/halftime/
// idle screens. Drawing is portable (src/render): screens draw into a Frame, display.cpp shows it.
#include <Arduino.h>
#include <string.h>
#include <time.h>

#include "colors.h"
#include "config.h"
#include "display.h"
#include "model/bills_state.h"
#include "net.h"
#include "pins.h"
#include "relay.h"
#include "render/frame.h"
#include "render/screens.h"

static Frame frame;
static Frame shown;            // what is on the panel now (present only on change)
static bool haveShown = false;

// Serial-driven overrides for hardware checks.
enum class Override : uint8_t { None, Calibration, TestOrientation, TestBars };
static Override override_ = Override::None;
static uint8_t calLevel = CAL_START;
static uint32_t lastOnlineMs = 0;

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
  Serial.println("  r          poll the relay now");
  Serial.println("  m <name>   show a relay mock fixture (m list = names, m live = back to real data)");
  Serial.println("  W          erase saved WiFi and reboot into the setup portal (same as BOOT held 5 s)");
  Serial.println("  t          hardware test screens: orientation -> color bars -> off");
  Serial.println("  w          calibration: full-screen white, up to BRIGHTNESS_CAP");
  Serial.println("  + / -      brightness up / down (step 8, max = cap)");
  Serial.println("  c          show the current cap");
  Serial.println("  x          exit calibration / test screen");
}

static void printBanner() {
  Serial.println();
  Serial.println("=== Bills Board ===");
  Serial.printf("firmware %s, channel %s\n", FW_VERSION, BB_CHANNEL);
  Serial.printf("flash %u MB, PSRAM %u MB, free heap %u\n", (unsigned)(ESP.getFlashChipSize() / (1024 * 1024)),
                (unsigned)(ESP.getPsramSize() / (1024 * 1024)), (unsigned)ESP.getFreeHeap());
  Serial.printf("panel %dx%d, ROTATE_180=%d, BRIGHTNESS_CAP=%u (%d%%)\n", PANEL_W, PANEL_H, (int)ROTATE_180,
                (unsigned)BRIGHTNESS_CAP, pct(BRIGHTNESS_CAP));
  Serial.printf("relay %s\n", RELAY_URL);
  printHelp();
}

static void printStatus() {
  BillsState s;
  const bool have = relayGet(s);
  const RelayStatus st = relayStatus();
  char net[200];
  netDescribe(net, sizeof net);
  Serial.printf("state=%s q=%s %d-%d poll=%ds stale=%d\n", have ? gameStateName(s.state) : "(none yet)",
                have ? s.q : "", have ? s.bufScore : 0, have ? s.oppScore : 0, have ? s.poll : 0,
                have ? (int)s.stale : 0);
  Serial.printf("%s\n", net);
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
    Serial.printf("calibration off; brightness restored to cap %u\n", BRIGHTNESS_CAP);
  }
  override_ = Override::None;
  haveShown = false;   // redraw the normal screen
}

static void cycleTest() {
  if (override_ == Override::Calibration) {
    setBrightnessCapped(BRIGHTNESS_CAP);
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
    Serial.printf("screen brightness=%u (%d%%), cap %u\n", currentBrightness(), pct(currentBrightness()),
                  BRIGHTNESS_CAP);
    return;
  }
  int v = (int)calLevel + delta;
  if (v < CAL_MIN) v = CAL_MIN;
  if (v > CAL_MAX) v = CAL_MAX;
  calLevel = (uint8_t)v;
  showCalibration();
}

static void handleLine(char *line) {   // "m <name>"
  char *arg = line + 1;
  while (*arg == ' ') arg++;
  char *end = arg + strlen(arg);
  while (end > arg && (end[-1] == ' ' || end[-1] == '\r')) *--end = 0;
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
    case 'r':
      if (relayStatus().mock) Serial.println("a mock is showing: use \"m live\" to go back to real data");
      else {
        relayForcePoll();
        Serial.println("polling now");
      }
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
      Serial.printf("BRIGHTNESS_CAP=%u (%d%%), current=%u (%d%%)\n", BRIGHTNESS_CAP, pct(BRIGHTNESS_CAP),
                    currentBrightness(), pct(currentBrightness()));
      break;
    case 'x': leaveOverride(); break;
    case '\r': case '\n': case ' ': break;
    default: Serial.printf("unknown command '%c' (h for help)\n", c); break;
  }
}

// Single keys act immediately (the monitor sends each keystroke); 'm' starts a line that ends at Enter.
static void pollSerial() {
  static char line[48];
  static size_t len = 0;
  static bool lineMode = false;
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (!lineMode) {
      if (c == 'm') {
        lineMode = true;
        len = 0;
        line[len++] = 'm';
        Serial.print("m");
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

// ---------------------------------------------------------------- normal screens
static void drawNormal() {
  const uint32_t now = millis();
  BillsState s;
  relayGet(s);   // leaves s invalid (default) if nothing arrived yet

  const RelayStatus st = relayStatus();
  if ((netConnected() && st.fails == 0) || st.mock) lastOnlineMs = now;

  SelectInput in;
  in.portalOpen = netPortalOpen();
  in.offlineLong = (now - lastOnlineMs) > OFFLINE_SCREEN_MS;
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

  const ScreenKind kind = chooseScreen(s, in);
  renderScreen(frame, kind, s, in);

  // The countdown/clock change every second; everything else only when the data does.
  if (!haveShown || memcmp(frame.rgb, shown.rgb, sizeof frame.rgb) != 0) {
    displayPresent(frame);
    memcpy(shown.rgb, frame.rgb, sizeof frame.rgb);
    haveShown = true;
  }
}

// ---------------------------------------------------------------- Arduino
void setup() {
  Serial.begin(115200);
  delay(1500);  // give the USB-CDC host a moment to attach so the banner is seen
  printBanner();

  if (!displayBegin()) {
    Serial.println("ERROR: display init failed (DMA buffer allocation?)");
    while (true) delay(1000);
  }
  screenSplash(frame);
  displayPresent(frame);

  netBegin();
  relayBegin();
  lastOnlineMs = millis();
}

void loop() {
  pollSerial();
  netLoop();
  if (override_ == Override::None) drawNormal();
  delay(20);
}
