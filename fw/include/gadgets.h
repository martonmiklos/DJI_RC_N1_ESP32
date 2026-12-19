// BLE central for toy gadgets (Normal mode): Shell/Bburago & Brandbase RC cars, LEGO hubs
#pragma once
#include "types.h"

void gadgetsStart(bool bindMode);      // init BLE + background task
void gadgetsStop();                    // stop motors, disconnect, deinit BLE
bool gadgetsRunning();
void gadgetsSetControls(const Controls& c);
bool gadgetsConnected();
bool gadgetsBindMode();
void gadgetsCancelBind();
// Returns true once after a successful binding (MAC already saved)
bool gadgetsTakeBindEvent();
// Returns +1 on connect, -1 on disconnect, 0 if nothing changed since last call
int  gadgetsTakeConnEvent();
