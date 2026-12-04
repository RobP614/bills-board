#pragma once
// WiFi (WiFiManager captive portal), NTP time and the BOOT-button reset. Main-loop task only,
// except the const getters, which are safe from any task.
#include <stddef.h>
#include <stdint.h>

void netBegin();                 // call once from setup()
void netLoop();                  // call every loop(): portal, button, clock

bool netPortalOpen();            // captive portal AP "BILLS-BOARD" is up (wifi_setup screen)
bool netConnected();             // STA is associated and has an IP
uint32_t netConnectedForMs();    // 0 if not connected
bool netHasSavedCredentials();
bool netNtpSynced();             // true once SNTP set the clock at least once
bool netClockPlausible();        // clock is not at 1970 (NTP or relay time)
void netSetClockFromRelay(int64_t ts);   // only used when NTP has not synced (SPEC section 7)
void netEraseAndReboot();        // erase saved WiFi, reboot into the portal (BOOT 5 s / serial 'W')
void netDescribe(char *out, size_t size);   // one-line WiFi/RSSI/time summary for serial 's'
