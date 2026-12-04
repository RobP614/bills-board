#pragma once
// OTA updates with rollback (SPEC section 7). Runs in its own FreeRTOS task, so the display loop never
// blocks. Decision logic is portable and tested: model/ota_policy.*, model/semver.*.
#include <stdint.h>

void otaBegin();   // call once from setup(), after NVS (Arduino core) and before the main loop

// Rollback gate inputs (any task): the new image is marked valid once it has drawn a screen AND had one
// good /bills; if that has not happened 20 minutes after boot the image is rolled back.
void otaNoteScreenPresented();
void otaNoteGoodPoll();

// True while a download/flash is running; `pct` is 0..100. The main loop then shows the UPDATING screen.
bool otaUpdating(int *pct);

// True while the running image is pending verify (the poller then caps its retry interval at 60 s).
bool otaPendingVerify();

void otaRequestCheck(bool force);   // serial "u" (respects the game guards) / "u!" (forces)
void otaPrintInfo();                // serial "v": version, channel, partition, OTA state, schedule
