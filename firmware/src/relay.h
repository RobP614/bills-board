#pragma once
// Background poller for the relay's /bills endpoint (own FreeRTOS task, so the display loop never
// blocks on TLS). The latest good BillsState is kept; errors never clear it.
#include <stdint.h>

#include "model/bills_state.h"

struct RelayStatus {
  bool everOk = false;
  bool lastOk = false;
  int lastHttp = 0;            // HTTP status, or a negative HTTPClient error
  int fails = 0;               // consecutive failures
  uint32_t polls = 0;
  uint32_t failsTotal = 0;     // failed polls since boot (soak stats)
  uint32_t longestPollMs = 0;  // longest single poll (fetch + parse, incl. a clock-bootstrap retry)
  uint32_t lastGoodMs = 0;     // millis() of the last good poll (0 = never)
  uint32_t nextPollInMs = 0;
  bool mock = false;           // a ?mock= fixture is being shown
};

void relayBegin();
// Copy of the latest good state; false if none yet. `mock` (optional) says, atomically with the copy,
// whether that state came from a ?mock= fixture.
bool relayGet(BillsState &out, bool *mock = nullptr);
RelayStatus relayStatus();
void relayForcePoll();                   // poll as soon as possible (serial 'r')
void relayShowMock(const char *name);    // fetch ?mock=<name> once and hold it ("live" = back to real data)
void relayListMocks();                   // print ?mock=list to Serial
