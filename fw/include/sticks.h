// Stick sampling, calibration and normalisation
#pragma once
#include "types.h"

void  sticksUpdate();                 // sample + normalise, call every loop
uint16_t stickRaw(int axis);
float stickValue(int axis);           // -1..+1, calibrated

// Calibration session
void calStart();
void calTrack();                      // call every loop while calibrating
enum class CalResult { Ok, NotMoved, NotCentered };
CalResult calFinish(int* failedAxis); // takes the current position as centre, stores on success
