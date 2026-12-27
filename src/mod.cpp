// sky-toolkit: entry point (HTModLoader mod).
// Mod settings live in the native Tgui page opened from the system menu; the
// old F7/imGui popup has been removed.
#include "toolkit.h"
#include "friend_stars.h"
#include "htmodloader/htmod.h"
#include "htmodloader/htmodloader.h"

HMODULE g_hModule = nullptr;
uintptr_t g_base = 0;

__declspec(dllexport) HTStatus HTMLAPI HTModOnInit(void *reserved) {
  (void)reserved;
  HTGameStatus st = {};
  HTGetGameStatus(&st);
  g_base = (uintptr_t)st.baseAddr;

  LoadOptions();
  InstallGameHooks();
  stars::install();
  return HT_SUCCESS;
}

__declspec(dllexport) HTStatus HTMLAPI HTModOnEnable(void *reserved) {
  (void)reserved;
  return HT_SUCCESS;
}

__declspec(dllexport) HTStatus HTMLAPI HTModOnDeinit(void *reserved) {
  (void)reserved;
  stars::remove();
  RemoveGameHooks();
  return HT_SUCCESS;
}

__declspec(dllexport) void HTMLAPI HTModRenderGui(float timeElapsed, void *reserved) {
  (void)timeElapsed;
  (void)reserved;
  // "Auto Skip Cutscenes Plus": drive the engine's own kAutoSkipAllTimelines
  // tweak flag (a static bool at RVA 0x25b3ba8) so every timeline/camera
  // cutscene is skipped, not only those that expose a Skip button.
  if (g_base) {
    volatile unsigned char *flag = (volatile unsigned char *)(g_base + 0x25b3ba8);
    unsigned char want = g_opts.autoSkipPlus ? 1 : 0;
    if (*flag != want) *flag = want;
    static LONG lastLog = 0;
    static unsigned char lastSeen = 0xFF;
    LONG now = GetTickCount();
    if (lastSeen != want || (now - lastLog) > 10000) {
      lastSeen = want;
      lastLog = now;
      ToolkitLog("AutoSkip: opt=%d flag=%d", (int)g_opts.autoSkipPlus, (int)*flag);
    }
  }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID reserved) {
  (void)reserved;
  if (reason == DLL_PROCESS_ATTACH) g_hModule = hModule;
  return TRUE;
}
