#include "bills_state.h"

#include <ArduinoJson.h>
#include <stdlib.h>
#include <string.h>

#include "../render/frame.h"

static void copyStr(char *dst, size_t size, const char *src) {
  if (!src) src = "";
  size_t n = strlen(src);
  if (n >= size) n = size - 1;
  memcpy(dst, src, n);
  dst[n] = 0;
}

static uint32_t parseHex(const char *s, uint32_t def) {
  if (!s) return def;
  if (*s == '#') s++;
  if (strlen(s) != 6) return def;
  char *end = nullptr;
  unsigned long v = strtoul(s, &end, 16);
  if (!end || *end) return def;
  return (uint32_t)v;
}

static int clampTo(int v) { return v < 0 ? 0 : (v > 3 ? 3 : v); }

bool parseBills(const char *json, size_t len, BillsState &out) {
  JsonDocument doc;
  if (!json || deserializeJson(doc, json, len)) return false;
  JsonObjectConst root = doc.as<JsonObjectConst>();
  if (root.isNull()) return false;

  BillsState s;
  const char *st = root["state"] | "";
  if (!strcmp(st, "in")) s.state = GameState::In;
  else if (!strcmp(st, "pre")) s.state = GameState::Pre;
  else if (!strcmp(st, "post")) s.state = GameState::Post;
  else if (!strcmp(st, "none")) s.state = GameState::None;
  else return false;

  s.bufScore = root["buf"]["score"] | 0;
  s.bufTo = clampTo(root["buf"]["to"] | 0);
  copyStr(s.bufRec, sizeof s.bufRec, root["buf"]["rec"] | "");

  copyStr(s.oppAbbr, sizeof s.oppAbbr, root["opp"]["abbr"] | "");
  copyStr(s.oppName, sizeof s.oppName, root["opp"]["name"] | "");
  s.oppScore = root["opp"]["score"] | 0;
  s.oppTo = clampTo(root["opp"]["to"] | 0);
  s.oppBg = parseHex(root["opp"]["bg"] | (const char *)nullptr, s.oppBg);
  s.oppFg = parseHex(root["opp"]["fg"] | (const char *)nullptr, s.oppFg);

  s.home = root["home"] | false;
  copyStr(s.q, sizeof s.q, root["q"] | "");
  copyStr(s.clock, sizeof s.clock, root["clock"] | "");
  const char *p = root["poss"] | "";
  s.poss = !strcmp(p, "BUF") ? Poss::Buf : (!strcmp(p, "OPP") ? Poss::Opp : Poss::None);
  copyStr(s.dd, sizeof s.dd, root["dd"] | "");
  copyStr(s.spot, sizeof s.spot, root["spot"] | "");
  s.redzone = root["redzone"] | false;
  s.brk = parseBrk(root["brk"] | (const char *)nullptr);

  copyStr(s.eventId, sizeof s.eventId, root["event"]["id"] | "");
  copyStr(s.eventType, sizeof s.eventType, root["event"]["type"] | "");
  copyStr(s.eventKind, sizeof s.eventKind, root["event"]["kind"] | "");

  copyStr(s.nextDay, sizeof s.nextDay, root["next"]["day"] | "");
  copyStr(s.nextTime, sizeof s.nextTime, root["next"]["time"] | "");
  copyStr(s.nextOpp, sizeof s.nextOpp, root["next"]["opp"] | "");
  copyStr(s.nextTv, sizeof s.nextTv, root["next"]["tv"] | "");
  s.nextKickoff = root["next"]["kickoff"] | (int64_t)0;

  s.poll = clampPollSeconds(root["poll"] | s.poll);
  s.ts = root["ts"] | (int64_t)0;
  s.stale = root["stale"] | false;
  s.valid = true;
  out = s;
  return true;
}

const char *quarterText(const char *q) {
  if (!q) return "";
  if (!strcmp(q, "Q1")) return "1ST";
  if (!strcmp(q, "Q2")) return "2ND";
  if (!strcmp(q, "Q3")) return "3RD";
  if (!strcmp(q, "Q4")) return "4TH";
  if (q[0] == 'O' && q[1] == 'T') return "OT";
  return q;
}

void downLineText(const char *dd, char *out, size_t outSize, int maxWidth) {
  if (outSize == 0) return;
  char buf[48];
  size_t n = 0;
  const char *p = dd ? dd : "";
  while (*p && n < sizeof buf - 5) {
    if (!strncmp(p, " & ", 3)) {
      memcpy(buf + n, " AND ", 5);
      n += 5;
      p += 3;
    } else {
      buf[n++] = *p++;
    }
  }
  buf[n] = 0;
  if (textWidth(buf, FONT_B8) > maxWidth) {
    char *a = strstr(buf, " AND ");
    if (a) memmove(a + 1, a + 5, strlen(a + 5) + 1);   // " AND " -> " "
  }
  copyStr(out, outSize, buf);
}

Brk parseBrk(const char *v) {
  if (!v) return Brk::None;
  if (!strcmp(v, "tv")) return Brk::Tv;
  if (!strcmp(v, "to_buf")) return Brk::ToBuf;
  if (!strcmp(v, "to_opp")) return Brk::ToOpp;
  if (!strcmp(v, "2min")) return Brk::TwoMin;
  if (!strcmp(v, "end1")) return Brk::End1;
  if (!strcmp(v, "end3")) return Brk::End3;
  if (!strcmp(v, "end4")) return Brk::End4;
  return Brk::None;
}

const char *breakLabel(Brk b) {
  switch (b) {
    case Brk::Tv: return "TV BREAK";
    case Brk::ToBuf:
    case Brk::ToOpp: return "TIMEOUT";
    case Brk::TwoMin: return "2 MIN WARN";
    case Brk::End1: return "END 1ST";
    case Brk::End3: return "END 3RD";
    case Brk::End4: return "END 4TH";
    default: return "";
  }
}

int clampPollSeconds(int poll) { return poll < 3 ? 3 : (poll > 21600 ? 21600 : poll); }   // 3 s = live poll

const char *gameStateName(GameState s) {
  switch (s) {
    case GameState::Pre: return "pre";
    case GameState::In: return "in";
    case GameState::Post: return "post";
    default: return "none";
  }
}
