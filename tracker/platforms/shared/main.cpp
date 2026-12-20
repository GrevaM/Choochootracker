#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "corelib_gfx.h"
#include "corelib_font.h"
#include "corelib_mainloop.h"
#include "app.h"
#include "common.h"
#ifdef ANDROID_BUILD
#include "../../src/screens/screens.h"
#endif
#include "startup_timing.h"
#if defined(ANDROID_BUILD) || defined(MACOS_BUILD) || defined(SNDSTATION_BUILD) || defined(PS4_BUILD)
#include "corelib_assets.h"
#endif
#ifdef PS4_BUILD
#include "../ps4/ps4_runtime.h"
#endif

int main(int argv, char** args) {
#if defined(MACOS_BUILD) || defined(SNDSTATION_BUILD) || defined(PS4_BUILD)
  if (assetsInit() != 0) return 1;
#endif
  { StartupTiming timing("settings"); settingsLoad(); }

  // Load custom font before gfxSetup so it uses the correct font
  if (appSettings.fontPath[0] != '\0') {
    Font* font = fontLoad(appSettings.fontPath);
    if (font) {
      fontSetCurrent(font);
    } else {
      appSettings.fontPath[0] = '\0';
      fontSetCurrent(NULL);
    }
  }

  { StartupTiming timing("SDL/window/renderer/font atlas");
    if (gfxSetup(&appSettings.screenWidth, &appSettings.screenHeight) != 0) return 1;
  }

#ifdef ANDROID_BUILD
  // Establish the app workspace before appContinueProject() reads the
  // autosave or bundled demo. The SDL loop also calls assetsInit(), which is
  // safe here and keeps the other platform startup paths unchanged.
  if (assetsInit() != 0) return 1;
  gfxTouchLayoutReloadSaved();
#endif

  appSetup();
#ifdef ANDROID_BUILD
  // Fast startup: continue the most recent project (or load the bundled demo
  // on first launch) without rendering the animated title/menu. If recovery
  // detects a damaged autosave, remain on the title recovery screen so the
  // user can choose OPEN or NEW without overwriting the damaged file.
  if (appContinueProject() == 0) screenSetup(&screenSong, 0);
#endif
  mainLoopRun(appDraw, appOnEvent);
#ifndef WEB_BUILD
  appCleanup();
  gfxCleanup();
  mainLoopQuit();
#ifdef PS4_BUILD
  // Leave through the system: returning from main would run the global
  // destructors and atexit handlers, and a raw _exit() is reported as a crash.
  ps4Exit();
#endif
#endif

  return 0;
}

extern "C" int SDL_main(int argv, char** args) {
  return main(argv, args);
}
