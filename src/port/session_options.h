#ifndef RAGE_SESSION_OPTIONS_H
#define RAGE_SESSION_OPTIONS_H

/* Live copies of the settings the Esc panel can change. Graphics stay on
 * RagePortConfig. These take effect immediately. Analog, the wheel, steering
 * feel, the HUD, the chase camera and Fast menus are remembered by the host preferences.
 * Random time of day lasts until quit. Music and
 * effects are the save-game volumes. Force feedback is the remembered player
 * choice the pause menu already uses. */

typedef struct PortSessionOptions {
    int padPreset,negconPreset,steerRange,steerDeadZone;
    int fullscreen;
    int randomTimeOfDay;
    int fastMenus;
    int drivingModel;
    int reducedMotion;
    int highContrast;
    int interfaceScale; /* Menu viewport percentage. Zero uses 100%. */
    int analog;
    int wheel;
    float steeringLinearity;
    int forceFeedback;
    int forceFeedbackGain;
    int masterPercent;
    int music;
    int effects;
    int hudEdges;
    int showLapTimes;
    int showTimeLimit;
    float chaseDistance;
    float chaseHeight;
    float chaseLookahead;
} PortSessionOptions;

void PortSessionOptionsRead(PortSessionOptions *options);
void PortSessionOptionsApply(const PortSessionOptions *options);

#endif
