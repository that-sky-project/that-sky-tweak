// sky-toolkit: a tool mod for Sky: Children of the Light built on HTModLoader.
// Shared declarations.
#pragma once
#include <windows.h>
#include <stdint.h>

extern HMODULE g_hModule;
extern uintptr_t g_base;

// Native settings page state, maintained by hooks in hooks.cpp.
extern volatile bool g_displaySettingsOpen;
extern volatile LONG g_lastSettingsTick;

// Returns true while a native settings page (main page or a sub page) is visible.
bool GameSettingsPageVisible();

// Hooks on the native settings menu classes (Sky PC 0.35.6.433304).
bool InstallGameHooks();
void RemoveGameHooks();

// Native "模组设置" button in the system menu (UtilMenu).
extern volatile bool g_openModSettingsRequest;
extern volatile bool g_nativeModMode;
extern volatile LONG g_lastGfxPageTick;
// 0 = native mod settings main page, 1 = "精简设置页按钮" sub-page.
extern volatile int g_nativeModSubPage;
bool InstallUtilMenuHook();
void RemoveUtilMenuHook();
// Builds the independent native Tgui view while the native settings menu is open.
void BuildNativeModSettingsPage(void *self, void *ctx);

// UtilMenu hide-buttons feature (used by the native sub-page).
int NativeHiddenButtonCount();
const char *NativeHiddenButtonLabel(int index);
// Native sub-page entry row (cloned UtilMenu button item). action: 1 = open
// "精简设置页按钮", 2 = back to main mod page.
bool BuildNativeSubPageButton(void *builder, const char *elementId, const char *label, int action);

// ImGui overlay: the "Mod Settings" button on the native settings page and the
// mod settings page itself. Called from HTModRenderGui().
void RenderOverlay(float dt);
void ToggleModSettings();
void RenderModSettingsButton(float dt);
void RenderModSettingsPage(float dt);

// Persisted mod options.
struct ToolkitOptions {
  bool showSettingsButton;
  bool enableHotkey;
  float panelOpacity;
  int language; // 0 = 中文, 1 = English
  unsigned int hiddenButtons; // bitmask of UtilMenu buttons hidden in the system menu
  bool autoSkipPlus; // skip all cutscene/镜头 timelines (kAutoSkipAllTimelines tweak)
  bool disableLevelFade; // hide the black/white screen fade played when changing levels
  bool alwaysShowAllButtons; // show every simultaneous world interaction button as a full icon
  bool allowCarryLegStretch; // Native Step Mode for the local player carrying a friend.
  bool betterFriendConstellation; // Optional third view in the friend constellation.
};
extern ToolkitOptions g_opts;
void LoadOptions();
void SaveOptions();

// Logging to <game>/htmodloader/sky-toolkit.log.
void ToolkitLog(const char *fmt, ...);

// Small helpers.
inline float Clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
