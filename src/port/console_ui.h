#ifndef RAGE_CONSOLE_UI_H
#define RAGE_CONSOLE_UI_H
#include "overlay_raster.h"
#include <stddef.h>
/* Shared, resolution-independent console chrome. Coordinates are 1280x720.
 * Pixel output is premultiplied RGBA, just like the presentation overlay. */
enum { CONSOLE_W=1280, CONSOLE_H=720 };
typedef struct ConsoleRect {float x,y,w,h;} ConsoleRect;
typedef struct ConsoleCanvas {OverlaySurface *surface; int density; int clip[4];} ConsoleCanvas;
void ConsoleSetHighContrast(int enabled);
int ConsoleHighContrast(void);
int ConsoleInterfaceScale(void);
void ConsoleSetInterfaceScale(int percent);
void ConsoleRecordRow(ConsoleCanvas *,int index,const char *driver,const char *time);
void ConsoleFormatCredits(char out[32],unsigned credits);
int ConsoleRasterDensity(int width,int height);
void ConsoleClip(ConsoleCanvas *c,ConsoleRect rect);
void ConsoleClearRect(ConsoleCanvas *c,ConsoleRect rect);
ConsoleRect ConsolePauseBounds(int rows);
ConsoleRect ConsolePauseRow(int rows,int index);
void ConsolePauseButton(ConsoleCanvas *canvas,int rows,int index,const char *label,int focused);
void ConsolePausePanel(ConsoleCanvas *canvas,int rows);
int ConsoleBeginPause(ConsoleCanvas *c,OverlaySurface *surface);
int ConsoleBegin(ConsoleCanvas *c,OverlaySurface *surface);
int ConsoleBeginShowroom(ConsoleCanvas *c,OverlaySurface *surface);
void ConsoleCarRatings(ConsoleCanvas *c,const int ratings[4]);
void ConsoleRectFill(ConsoleCanvas *c,ConsoleRect r,unsigned rgb,int alpha);
size_t ConsoleFitLine(const char *text,float size,float width);
enum { CONSOLE_TEXT_BODY, CONSOLE_TEXT_DISPLAY, CONSOLE_TEXT_BOLD, CONSOLE_TEXT_EYEBROW,
       CONSOLE_TEXT_MEDIUM, CONSOLE_TEXT_BOLD_ITALIC };
float ConsoleTextWidth(const char *text,float size,int display);
void ConsoleText(ConsoleCanvas *c,float x,float y,float size,float maxWidth,
                 const char *text,unsigned rgb,int display);
void ConsoleSolidButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int selected);
void ConsoleResultButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int primary,int focused);
void ConsoleDialogButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int primary,int focused);
void ConsolePrimaryButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int focused);
void ConsoleCarTile(ConsoleCanvas *,ConsoleRect,const char *maker,const char *model,int chosen);
void ConsoleButton(ConsoleCanvas *c,ConsoleRect r,const char *label,int selected,int title);
void ConsoleChevron(ConsoleCanvas *c,ConsoleRect rect,int direction,int state);
void ConsoleValueRow(ConsoleCanvas *c,ConsoleRect r,const char *label,int focused,int adjustable);
void ConsoleChoice(ConsoleCanvas *c,ConsoleRect rect,const char *label,const char *const *options,int count,int value,int focused);
int ConsoleChoiceHit(ConsoleRect rect,int count,float x,float y);
int ConsoleSelectorDirection(ConsoleRect rect,float x,float y);
void ConsoleDialogBackdrop(ConsoleCanvas *c,ConsoleRect box);
void ConsoleFocusRing(ConsoleCanvas *c,ConsoleRect r);
void ConsoleInput(ConsoleCanvas *c,ConsoleRect rect,const char *label,const char *value,const char *placeholder,int focused,int editing);
void ConsoleRoundSwatch(ConsoleCanvas *c,ConsoleRect rect,unsigned rgb,int selected);
void ConsoleSwatch(ConsoleCanvas *c,ConsoleRect rect,unsigned rgb,int current,int focused);
ConsoleRect ConsoleSliderRail(ConsoleRect row);
void ConsoleValue(ConsoleCanvas *c,ConsoleRect r,const char *label,const char *value,int selected,int adjustable,float fraction);
void ConsoleLine(ConsoleCanvas *,float,float,float,float,float,unsigned);
void ConsoleCourseMap(ConsoleCanvas *,int course,int raceClass);
void ConsoleStudioWindow(ConsoleCanvas *,ConsoleRect);
void ConsoleStudioWireframe(ConsoleCanvas *);
void ConsoleFrame(ConsoleCanvas *c,const char *title,const char *mode,const char *help);
void ConsoleArtwork(ConsoleCanvas *c,ConsoleRect r,int id,float opacity);
void ConsoleImage(ConsoleCanvas *c,ConsoleRect r,const unsigned char *rgba,int width,int height);
/* Newly authored procedural artwork. No disc textures or sprite coordinates. */
void ConsoleAward(ConsoleCanvas *c,ConsoleRect r,int place,float reveal);
void ConsoleEconomy(ConsoleCanvas *c,ConsoleRect r,int credits,int price,int available,float reveal);
void ConsoleCollection(ConsoleCanvas *c,ConsoleRect r,int owned,int total);
void ConsoleEngine(ConsoleCanvas *c,ConsoleRect r,int power,int powerRpm,int torqueWhole,int torqueFraction,int torqueRpm);
int ConsoleContains(ConsoleRect r,float x,float y);
#endif
