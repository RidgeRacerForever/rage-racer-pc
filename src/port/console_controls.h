#ifndef RAGE_CONSOLE_CONTROLS_H
#define RAGE_CONSOLE_CONTROLS_H
#include "console_ui.h"

/* Coordinates are logical menu pixels. The caller owns focus and value. */
typedef enum { CONSOLE_SEGMENTS_COMPACT, CONSOLE_SEGMENTS_STACKED, CONSOLE_SEGMENTS_INLINE } ConsoleSegmentStyle;
typedef struct {
    ConsoleRect row;
    const char *const *labels;
    int count;
    ConsoleSegmentStyle style;
} ConsoleSegments;

ConsoleRect ConsoleValueBox(ConsoleRect row);
int ConsoleSegmentsFit(ConsoleSegments group);
int ConsoleSegmentsHit(ConsoleSegments group,float x,float y);
void ConsoleDrawSegments(ConsoleCanvas *canvas,ConsoleSegments group,const char *label,int value,int focused);
void ConsoleSegmentTab(ConsoleCanvas *canvas,ConsoleRect cell,const char *label,int active);

typedef enum { CONSOLE_TIRE_SETUP, CONSOLE_TIRE_DRAWER, CONSOLE_TIRE_ONLINE } ConsoleTireStyle;
ConsoleRect ConsoleTireRail(ConsoleRect row,ConsoleTireStyle style);
void ConsoleDrawTires(ConsoleCanvas *canvas,ConsoleRect row,ConsoleTireStyle style,const char *label,
                      const char *value,int position,int steps,int focused,int enabled);
int ConsoleSliderIndex(ConsoleRect rail,float x,int steps);
#endif
