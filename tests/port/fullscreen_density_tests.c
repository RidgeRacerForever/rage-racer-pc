#include <SDL3/SDL.h>
#include <stdio.h>

static int modeCalls, fullscreenCalls;
static bool failMode, failFullscreen, lastEnabled, exclusiveRequested;
static SDL_Window *expectedWindow;

static bool TestMode(SDL_Window *window, const SDL_DisplayMode *mode) {
    ++modeCalls;
    exclusiveRequested = mode != NULL;
    return window == expectedWindow && !failMode;
}
static bool TestFullscreen(SDL_Window *window, bool enabled) {
    ++fullscreenCalls;
    lastEnabled = enabled;
    return window == expectedWindow && !failFullscreen;
}
#define SDL_SetWindowFullscreenMode TestMode
#define SDL_SetWindowFullscreen TestFullscreen
#include "../../external/psyz/psyz/src/platform/sdl3_fullscreen.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)

int main(void) {
    int windowToken;
    expectedWindow = (SDL_Window *)&windowToken;
    /* Repeated entries, including a settings confirmation rollback, must
     * always use the desktop mode rather than request a low-density mode. */
    for (int i = 0; i < 3; ++i) {
        CHECK(SetDesktopFullscreen(expectedWindow, true));
        CHECK(modeCalls == i + 1 && !exclusiveRequested && lastEnabled);
        CHECK(SetDesktopFullscreen(expectedWindow, false));
        CHECK(modeCalls == i + 1 && !lastEnabled);
    }
    CHECK(fullscreenCalls == 6);
    failMode = true;
    CHECK(!SetDesktopFullscreen(expectedWindow, true));
    CHECK(fullscreenCalls == 6);
    failMode = false;
    failFullscreen = true;
    CHECK(!SetDesktopFullscreen(expectedWindow, true));
    CHECK(!SetDesktopFullscreen(expectedWindow, false));
    return 0;
}
