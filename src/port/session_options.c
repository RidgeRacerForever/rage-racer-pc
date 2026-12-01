#include "session_options.h"
#include "race_mods.h"
#include "rage/driving_model.h"
#include "menu_motion.h"
#include "console_ui.h"
#include "runtime_config.h"
#include <psyz/video.h>
#include <psyz/audio.h>

#include "analog_pad.h"
#include "force_feedback_device.h"
#include "game/audio.h"
#include "game/input_internal.h"
#include "game/menu.h"
#include "rage/chase_camera.h"
#include "rage/hud_config.h"

void PortSessionOptionsRead(PortSessionOptions *options) {
    if (options == NULL) return;
    options->padPreset=ClampControllerMappingIndex(g_PadMappingIndex);
    options->negconPreset=ClampControllerMappingIndex(g_NegconMappingIndex);
    options->steerRange=NegconCalibrationIndex(g_NegconMaxTwist);
    options->steerDeadZone=NegconCalibrationIndex(g_NegconSteerPlay);
    options->fullscreen = Psyz_VideoIsFullscreen();
    options->randomTimeOfDay = PortRandomTimeOfDayEnabled();
    options->drivingModel = PortDrivingPreference();
    options->fastMenus = PortFastMenusEnabled();
    options->reducedMotion = MenuMotionReduced(RuntimeConfigEnabled("ui.reduced_motion"));
    options->interfaceScale = ConsoleInterfaceScale();
    options->highContrast = ConsoleHighContrast();
    options->analog = PortAnalogEnabled();
    options->wheel = PortWheelEnabled();
    options->steeringLinearity = PortSteeringLinearity();
    options->forceFeedback = PortForceFeedbackEnabled();
    options->forceFeedbackGain = PortForceFeedbackGainPercent();
    options->masterPercent = Psyz_AudioOutputVolume();
    options->music = (int)ClampAudioSetting(g_BgmVolumeSetting);
    options->effects = (int)ClampAudioSetting(g_SfxVolumeSetting);
    options->hudEdges = HudAnchorEdges();
    options->showLapTimes = HudShowLapTimes();
    options->showTimeLimit = HudShowTimeLimit();
    options->chaseDistance = ChaseCameraDistanceScale();
    options->chaseHeight = ChaseCameraHeightScale();
    options->chaseLookahead = ChaseCameraLookahead();
}

void PortSessionOptionsApply(const PortSessionOptions *options) {
    int music;
    int effects;

    if (options == NULL) return;
    int pad=ClampControllerMappingIndex(options->padPreset),neg=ClampControllerMappingIndex(options->negconPreset);
    if(pad!=g_PadMappingIndex||neg!=g_NegconMappingIndex){g_PadMappingIndex=(s16)pad;g_NegconMappingIndex=(s16)neg;LoadPadButtonMapping(pad,neg);}
    g_NegconMaxTwist=ClampNegconCalibrationValue(options->steerRange);
    g_NegconSteerPlay=ClampNegconCalibrationValue(options->steerDeadZone);
    if (options->fullscreen != Psyz_VideoIsFullscreen())
        Psyz_VideoSetFullscreen(options->fullscreen);
    PortSetRandomTimeOfDayEnabled(options->randomTimeOfDay);
    PortSetDrivingPreference(options->drivingModel);
    PortSetFastMenusEnabled(options->fastMenus);
    MenuMotionSetReduced(options->reducedMotion);
    ConsoleSetHighContrast(options->highContrast);
    ConsoleSetInterfaceScale(options->interfaceScale);
    PortSetAnalogEnabled(options->analog);
    PortSetWheelEnabled(options->wheel);
    PortSetSteeringLinearity(options->steeringLinearity);
    PortSetForceFeedbackEnabled(options->forceFeedback);
    PortSetForceFeedbackGainPercent(options->forceFeedbackGain);
    Psyz_AudioSetOutputVolume(options->masterPercent);
    music = (int)ClampAudioSetting(options->music);
    effects = (int)ClampAudioSetting(options->effects);
    if (music != g_BgmVolumeSetting || effects != g_SfxVolumeSetting) {
        g_BgmVolumeSetting = music;
        g_SfxVolumeSetting = effects;
        ApplyAudioSettings();
    }
    HudSetAnchorEdges(options->hudEdges);
    HudSetShowLapTimes(options->showLapTimes);
    HudSetShowTimeLimit(options->showTimeLimit);
    ChaseCameraSetDistanceScale(options->chaseDistance);
    ChaseCameraSetHeightScale(options->chaseHeight);
    ChaseCameraSetLookahead(options->chaseLookahead);
}
