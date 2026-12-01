#ifndef RAGE_DRIVING_MODEL_H
#define RAGE_DRIVING_MODEL_H
#include "game/car.h"

typedef enum { DRIVING_RAGE_RACER, DRIVING_R4_DRIFT, DRIVING_R4_GRIP } DrivingModel;
DrivingModel PortDrivingPreference(void);
void PortSetDrivingPreference(DrivingModel model);
void PortStartPlayerHandling(PlayerCarRuntime *car);
int PortUsesR4Handling(void);
void PortStepR4Handling(PlayerCarRuntime *car);
#endif
