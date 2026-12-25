// sky-toolkit: hooks on Sky's native settings menu classes.
//
// Findings for Sky PC 0.35.6.433304:
//   DisplaySettingsMenu  : Menu (object vtable 0x141f151b0)
//     [5] 0x1409d9ca0  per-frame update/build of the "DisplaySettings" view
//     [7] 0x1409dc060  resets the visible byte [this+0x31]
//     [10] 0x140f9bff0 visibility check
//     0x1409dc070 sets byte [this+0x31] = dl
//   ControlSettingsMenu / AudioSettingsMenu / GraphicsSettingsMenu /
//   PlayStationSettingsMenu : ButtonEvent, the buttons of the system menu
//   ("画质 / 音频 / 操作 ..."). Their [8] handler builds the settings page:
//     Control   [8] 0x1409bec30, open counter RVA 0x25f05a8
//     Audio     [8] 0x1409c6a60, open counter RVA 0x25f0bc4
//     Graphics  [8] 0x1409cb3a0, open counter RVA 0x25f0c00
//     PlayStation [8] 0x1409d7e90
#include <stdio.h>
#include <stdarg.h>
#include "toolkit.h"
#include "carry_step.h"
#include "nativepage.h"
#include "htmodloader/htmod.h"
#include "htmodloader/htmodloader.h"

volatile bool g_displaySettingsOpen = false;
volatile LONG g_lastSettingsTick = 0;

static volatile LONG g_lastBuilderTick = 0;
volatile LONG g_lastGfxPageTick = 0;
static volatile int g_lastBuilderKind = -1;

#define RVA_CONTROL_SETTINGS_OPEN_COUNT 0x25f05a8
#define RVA_AUDIO_SETTINGS_OPEN_COUNT 0x25f0bc4
#define RVA_GRAPHICS_SETTINGS_OPEN_COUNT 0x25f0c00

static const HTAsmSig sig_DisplaySettingsUpdate = {
  "55 41 57 41 56 41 55 41 54 56 57 53 B8 C8 1F 00 00 E8 ? ? ? ? 48 29 C4 48 8D AC 24 80 00 00 00",
  HT_SCAN_DIRECT,
  0
};
static const HTAsmSig sig_DisplaySettingsClose = {
  "55 48 89 E5 80 79 31 01 75 04 C6 41 31 00 5D C3",
  HT_SCAN_DIRECT,
  0
};
static const HTAsmSig sig_DisplaySettingsSetVisible = {
  "55 48 89 E5 88 51 31 5D C3",
  HT_SCAN_DIRECT,
  0
};
static const HTAsmSig sig_ControlSettingsPage = {
  "55 41 57 41 56 41 55 41 54 56 57 53 B8 E8 28 00 00 E8 ? ? ? ? 48 29",
  HT_SCAN_DIRECT,
  0
};
static const HTAsmSig sig_AudioSettingsPage = {
  "55 41 57 41 56 41 55 41 54 56 57 53 B8 98 3F 00 00 E8 ? ? ? ? 48 29",
  HT_SCAN_DIRECT,
  0
};
static const HTAsmSig sig_GraphicsSettingsPage = {
  "55 41 57 41 56 41 55 41 54 56 57 53 B8 F8 2F 00 00 E8 ? ? ? ? 48 29",
  HT_SCAN_DIRECT,
  0
};
static const HTAsmSig sig_PlayStationSettingsPage = {
  "55 41 57 41 56 41 55 41 54 56 57 53 B8 B8 1A 00 00 E8 ? ? ? ? 48 29",
  HT_SCAN_DIRECT,
  0
};
static const HTAsmSig sig_GraphicsSettingsClose = {
  "55 56 48 83 EC 28 48 8D 6C 24 20 48 89 D6 FF 0D ? ? ? ? 74 0D E8 ? ? ? ? 48 89 C1 E8 ? ? ? ? "
  "48 8B 4E 58 BA 67 00 00 00",
  HT_SCAN_DIRECT,
  0
};

static HTAsmFunction g_fnDisplayUpdate = { "DisplaySettingsMenu::Update", nullptr, nullptr, nullptr };
static HTAsmFunction g_fnDisplayClose = { "DisplaySettingsMenu::OnClose", nullptr, nullptr, nullptr };
static HTAsmFunction g_fnDisplaySetVisible = { "DisplaySettingsMenu::SetVisible", nullptr, nullptr, nullptr };
static HTAsmFunction g_fnControlPage = { "ControlSettingsMenu::BuildPage", nullptr, nullptr, nullptr };
static HTAsmFunction g_fnAudioPage = { "AudioSettingsMenu::BuildPage", nullptr, nullptr, nullptr };
static HTAsmFunction g_fnGraphicsPage = { "GraphicsSettingsMenu::BuildPage", nullptr, nullptr, nullptr };
static HTAsmFunction g_fnPlayStationPage = { "PlayStationSettingsMenu::BuildPage", nullptr, nullptr, nullptr };
static HTAsmFunction g_fnGraphicsClose = { "GraphicsSettingsMenu::OnClose", nullptr, nullptr, nullptr };
static bool g_hookDisplayUpdate = false, g_hookDisplayClose = false, g_hookDisplaySet = false;
static bool g_hookControl = false, g_hookAudio = false, g_hookGraphics = false, g_hookPS = false;
static bool g_hookGraphicsClose = false;
static bool g_hookTimelineUpdate = false;
static bool g_hookSnapToCam = false;
static bool g_hookCarryUpdate = false;

// SnapToCam event runtime (level camera sequences such as the login fly-in):
//   update tick 0x140ad2e50 (vtable 0x141f2b510 slot +0x40), object layout:
//     +0x58 onFinishedEvents clump, +0x60 handle, +0x70 fadeInDuration,
//     +0x78 duration, +0xbc elapsed time, +0xc0/+0xe0 camera node handles,
//     +0xa9 wait flag, +0xb8 wait countdown.
// Pushing elapsed time to fadeInDuration+duration makes the tick take its
// finish path (fires onFinishedEvents and tears down the camera).
typedef void (__fastcall *PFN_SnapToCamUpdate)(void *self, void *ctx);
static HTAsmFunction g_fnSnapToCamUpdate = { "SnapToCam::Update", nullptr, nullptr, nullptr };
#define RVA_SNAPTOcam_UPDATE 0xad2e50

static void __fastcall Hook_SnapToCamUpdate(void *self, void *ctx) {
  if (g_base && g_opts.autoSkipPlus && self) {
    unsigned char *p = (unsigned char *)self;
    float fadeIn = *(float *)(p + 0x70);
    float dur = *(float *)(p + 0x78);
    float target = fadeIn + dur;
    if (!(target > 0.0f)) target = 0.001f;
    *(float *)(p + 0xbc) = target;
    static volatile LONG lastLog = 0;
    LONG now = GetTickCount();
    if (now - lastLog > 500) {
      lastLog = now;
      ToolkitLog("SnapToCam: skip fadeIn=%.2f dur=%.2f wait=%d/%d", fadeIn, dur, (int)p[0xa9], (int)p[0xb8]);
    }
  }
  ((PFN_SnapToCamUpdate)g_fnSnapToCamUpdate.origin)(self, ctx);
}

// Screen-fade events: every black/white screen fade (level-change fade, timeline
// begin/end fade, etc.) is created through Sky.exe+0x1285030(ctx, typeObj, 0, -1)
// where typeObj is the fade event type object stored at [Sky.exe+0x26bbb68]. The
// returned event object holds:
//   +0x28 std::string fade texture/name ("Black"/"White", cap at +0x40)
//   +0x4c..+0x60 colour / extra params
//   +0x64 fade kind byte
//   +0x68 fadeInDuration, +0x6c fadeHoldDuration, +0x70 fadeOutDuration (floats)
//   +0x74 target alpha (1.0 = fully opaque)
// Zeroing the target alpha hides the fade while keeping the game-flow timing
// (loading waits etc.) intact.
#define RVA_EVENT_CREATE 0x1285030
#define RVA_FADE_EVENT_TYPE_GLOBAL 0x26bbb68
typedef void *(__fastcall *PFN_EventCreate)(void *ctx, void *typeObj, uintptr_t a3, uintptr_t a4);
static HTAsmFunction g_fnEventCreate = { "EventCreate", nullptr, nullptr, nullptr };
static bool g_hookEventCreate = false;

static void * __fastcall Hook_EventCreate(void *ctx, void *typeObj, uintptr_t a3, uintptr_t a4) {
  void *ev = ((PFN_EventCreate)g_fnEventCreate.origin)(ctx, typeObj, a3, a4);
  if (ev && g_base && typeObj && g_opts.disableLevelFade) {
    void *fadeType = *(void **)(g_base + RVA_FADE_EVENT_TYPE_GLOBAL);
    if (fadeType && typeObj == fadeType) {
      unsigned char *p = (unsigned char *)ev;
      float *alpha = (float *)(p + 0x74);
      if (*alpha > 0.0f) *alpha = 0.0f;
      static volatile LONG lastLog = 0;
      LONG now = GetTickCount();
      if (now - lastLog > 300) {
        lastLog = now;
        char name[32];
        name[0] = 0;
        unsigned long long cap = *(unsigned long long *)(p + 0x40);
        const char *src = cap >= 0x10 ? *(const char **)(p + 0x28) : (const char *)(p + 0x28);
        if (src && !IsBadReadPtr(src, 1)) {
          int n = 0;
          while (n < 31 && !IsBadReadPtr(src + n, 1) && src[n]) {
            char c = src[n];
            name[n] = (c >= 32 && c < 127) ? c : '?';
            n++;
          }
          name[n] = 0;
        }
        ToolkitLog("Fade event hidden: name=%s kind=0x%x in=%.2f hold=%.2f out=%.2f", name,
                   (unsigned)*(unsigned char *)(p + 0x64), *(float *)(p + 0x68),
                   *(float *)(p + 0x6c), *(float *)(p + 0x70));
      }
    }
  }
  return ev;
}

// Dispatch-time fade neutralizer: all fade-event senders write their fields
// (including +0x74 alpha = 1.0) after the event is created and just before
// calling 0x1412814e0(event). Hooking there catches the final values.
#define RVA_EVENT_DISPATCH 0x12814e0
typedef void (__fastcall *PFN_EventDispatch)(void *ev);
static HTAsmFunction g_fnEventDispatch = { "EventDispatch", nullptr, nullptr, nullptr };
static bool g_hookEventDispatch = false;

static void __fastcall Hook_EventDispatch(void *ev) {
  if (ev && g_base && g_opts.disableLevelFade) {
    void *fadeType = *(void **)(g_base + RVA_FADE_EVENT_TYPE_GLOBAL);
    if (fadeType) {
      unsigned int wantId = *(unsigned int *)((unsigned char *)fadeType + 0x38);
      if (*(unsigned int *)((unsigned char *)ev + 8) == wantId) {
        unsigned char *p = (unsigned char *)ev;
        float *alpha = (float *)(p + 0x74);
        float before = *alpha;
        if (before != 0.0f) *alpha = 0.0f;
        static volatile LONG lastLog = 0;
        LONG now = GetTickCount();
        if (now - lastLog > 300) {
          lastLog = now;
          ToolkitLog("Fade dispatch: kind=0x%x in=%.2f hold=%.2f out=%.2f alphaBefore=%.2f",
                     (unsigned)*(unsigned char *)(p + 0x64), *(float *)(p + 0x68),
                     *(float *)(p + 0x6c), *(float *)(p + 0x70), before);
        }
      }
    }
  }
  ((PFN_EventDispatch)g_fnEventDispatch.origin)(ev);
}

// Fade-event tick (Sky.exe+0x119ef60, rcx = fade event object, rdx = game ctx):
// advances the fade timeline and draws the fullscreen overlay using
// alpha = curve(elapsed) * [this+0x74] (stored into the render params at
// +0x8c). Forcing +0x74 to 0 here guarantees the overlay stays invisible for
// the whole fade regardless of what wrote the field before.
typedef void (__fastcall *PFN_FadeTick)(void *self, void *ctx);
static HTAsmFunction g_fnFadeTick = { "FadeEvent::Update", nullptr, nullptr, nullptr };
#define RVA_FADE_TICK 0x119ef60
static bool g_hookFadeTick = false;

static void __fastcall Hook_FadeTick(void *self, void *ctx) {
  if (self && g_base && g_opts.disableLevelFade) {
    unsigned char *p = (unsigned char *)self;
    float *alpha = (float *)(p + 0x74);
    if (*alpha != 0.0f) *alpha = 0.0f;
    static volatile LONG lastLog = 0;
    LONG now = GetTickCount();
    if (now - lastLog > 300) {
      lastLog = now;
      char name[32];
      name[0] = 0;
      unsigned long long cap = *(unsigned long long *)(p + 0x40);
      const char *src = cap >= 0x10 ? *(const char **)(p + 0x28) : (const char *)(p + 0x28);
      if (src && !IsBadReadPtr(src, 1)) {
        int n = 0;
        while (n < 31 && !IsBadReadPtr(src + n, 1) && src[n]) {
          char c = src[n];
          name[n] = (c >= 32 && c < 127) ? c : '?';
          n++;
        }
        name[n] = 0;
      }
      ToolkitLog("Fade tick neutralized: name=%s kind=0x%x in=%.2f hold=%.2f out=%.2f",
                 name, (unsigned)*(unsigned char *)(p + 0x64), *(float *)(p + 0x68),
                 *(float *)(p + 0x6c), *(float *)(p + 0x70));
    }
  }
  ((PFN_FadeTick)g_fnFadeTick.origin)(self, ctx);
}

// Timeline (camera / cutscene timeline) system, Sky PC 0.35.6.433304:
//   TimelineBarn::Update        0x14073bde0 (this = barn, slots at this+0x20)
//   slot stride 0x2140, 512 slots:
//     +0x2134 flags (bit0 active, bit1 playing, bit2 finished, bit3 ended, bit0x20 resumed)
//     +0x8d3 loop, +0x8d4 skippable, +0x8d5 replayableAfterResumed
//     +0x8b0 duration, +0x2120 current time, +0x838 onSkip, +0x840 onFinish
//     +0x10 timeline name string (ptr at +0x10? see ReadSlotName), +0x28 node count
//   Skip executor 0x14073fcc0(barn, ctx): resumes (skips) every playing slot.
static HTAsmFunction g_fnTimelineUpdate = { "TimelineBarn::Update", nullptr, nullptr, nullptr };
typedef void (__fastcall *PFN_TimelineUpdate)(void *barn, void *unused);
typedef void (__fastcall *PFN_TimelineSkipExec)(void *barn, void *ctx);
#define RVA_TIMELINE_UPDATE 0x73bde0
#define RVA_TIMELINE_SKIP_EXEC 0x73fcc0

static void ReadSlotName(unsigned char *slot, char *out, int outsz) {
  out[0] = 0;
  unsigned long long cap = *(unsigned long long *)(slot + 0x20);
  const char *src = cap >= 0x10 ? *(const char **)(slot + 8) : (const char *)(slot + 8);
  if (!src || IsBadReadPtr(src, 1)) return;
  int n = 0;
  while (n < outsz - 1 && n < 60) {
    char c;
    if (IsBadReadPtr(src + n, 1)) break;
    c = src[n];
    if (!c) break;
    out[n] = (c >= 32 && c < 127) ? c : '?';
    n++;
  }
  out[n] = 0;
}

static void __fastcall Hook_TimelineUpdate(void *self, void *unused) {
  ((PFN_TimelineUpdate)g_fnTimelineUpdate.origin)(self, unused);
  if (!g_base || !g_opts.autoSkipPlus || !self) return;
  unsigned char *barn = (unsigned char *)self;
  void *ctx = *(void **)(barn + 0x10);
  if (!ctx) return;

  static volatile LONG lastLog = 0;
  LONG now = GetTickCount();
  int active = 0, playing = 0;
  for (int i = 0; i < 512; i++) {
    unsigned char *slot = barn + 0x20 + (size_t)i * 0x2140;
    unsigned char flags = slot[0x2134];
    if (!(flags & 1)) continue;
    active++;
    if (flags & 2) playing++;
  }

  // Force the engine's own skip executor on every frame: this skips all
  // playing timelines regardless of the "skip button allowed" gate.
  if (playing > 0 && (now - lastLog) > 250) {
    lastLog = now;
    ToolkitLog("Timeline: active=%d playing=%d (forcing skip exec)", active, playing);
    int logged = 0;
    for (int i = 0; i < 512 && logged < 6; i++) {
      unsigned char *slot = barn + 0x20 + (size_t)i * 0x2140;
      unsigned char flags = slot[0x2134];
      if (!(flags & 2)) continue;
      logged++;
      char name[64];
      ReadSlotName(slot, name, sizeof(name));
      ToolkitLog("  slot[%d] flags=%02x loop=%d skip=%d replay=%d dur=%.2f t=%.2f name=%s",
                 i, flags, slot[0x8d3], slot[0x8d4], slot[0x8d5],
                 *(float *)(slot + 0x8b0), *(float *)(slot + 0x2120), name);
    }
  }
  ((PFN_TimelineSkipExec)(g_base + RVA_TIMELINE_SKIP_EXEC))(self, ctx);
}

// World interaction "hint" buttons (the round buttons that appear on objects in
// the world, with the F key prompt underneath):
//   HintButton::Build 0x14043c160(builder, texParams, keyTextStruct, inListFlag,
//                                 s1, s2, hintFlag, isSelected, scale,
//                                 bindingStruct, showKeyFlag, bindingId)
// builds the root "D85FDB50E836AE" element with two children:
//   - "HintButtonFull"    : the large round icon button
//   - "HintButtonMinimal" : compact form (small diamond dots + key Text)
// isSelected (stack arg 8) sets the root widget state (selected ? 1 : 0); the
// key label ("Text" element + GameButtonBinding) is only created when the hint
// is selected, showKeyFlag != 0 and keyTextStruct->size (+0x20) != 0.
// When "always show all buttons" is on, non-selected hints are built in the
// selected state (big icon) with the key label suppressed; only the hint that
// F actually triggers keeps the vanilla key prompt.
#define RVA_HINT_BUTTON_BUILD 0x43c160
typedef void *(__fastcall *PFN_HintButtonBuild)(void *rcx, void *rdx, void *r8, uintptr_t r9,
    uintptr_t a5, uintptr_t a6, uintptr_t a7, uintptr_t a8, uintptr_t a9, uintptr_t a10,
    uintptr_t a11, uintptr_t a12);
static HTAsmFunction g_fnHintButtonBuild = { "HintButton::Build", nullptr, nullptr, nullptr };
static bool g_hookHintButtonBuild = false;
static unsigned char g_emptyKeyText[0x100];

static void * __fastcall Hook_HintButtonBuild(void *rcx, void *rdx, void *r8, uintptr_t r9,
    uintptr_t a5, uintptr_t a6, uintptr_t a7, uintptr_t a8, uintptr_t a9, uintptr_t a10,
    uintptr_t a11, uintptr_t a12) {
  if (g_base) {
    const int selected = (int)(a8 & 0xff);
    static volatile LONG lastLog = 0;
    LONG now = GetTickCount();
    if (now - lastLog > 200) {
      lastLog = now;
      unsigned long long keySize = 0;
      if (r8 && !IsBadReadPtr(r8, 0x28)) keySize = *(unsigned long long *)((unsigned char *)r8 + 0x20);
      ToolkitLog("HintButton: selected=%d a5=%d a7=%d showKey=%d binding=0x%x keySize=%llu opt=%d",
                 selected, (int)(a5 & 0xff), (int)(a7 & 0xff), (int)(a11 & 0xff),
                 (unsigned)(a12 & 0xffffffff), keySize, (int)g_opts.alwaysShowAllButtons);
    }
    if (g_opts.alwaysShowAllButtons && selected == 0) {
      a8 = 1;                // build in the selected (full, big icon) state
      a11 = 0;               // do not bind a game button on the Minimal child
      r8 = g_emptyKeyText;   // empty key text struct -> no key label Text element
      a12 = 0;               // kGameButtonId_None: the Full "Button" element then
                             // builds no key glyph (vanilla uses 0x1f = interact)
    }
  }
  return ((PFN_HintButtonBuild)g_fnHintButtonBuild.origin)(rcx, rdx, r8, r9, a5, a6, a7, a8, a9, a10, a11, a12);
}

// Sky PC 0.35.6.433304: the local carrier and rider set DisableStep in
// separate branches of the relationship update. Keep native input handling.
static constexpr uintptr_t kCarryUpdateRva = 0x17e64d0;
static constexpr uintptr_t kCarrierBranchRva = 0x17e65fe;
static const HTAsmSig sig_CarrierBranch = {
  "4C 8B B6 A0 02 00 00 48 85 FF 0F 95 C1 4D 85 F6 0F 94 C2 08 CA 75 30 "
  "48 8B 48 20 83 B9 68 34 00 00 07 75 07 31 D2 E8 ? ? ? ? "
  "48 8B 86 60 01 00 00 48 85 C0 0F 84 BB 00 00 00 C6 80 E1 16 00 00 01",
  HT_SCAN_DIRECT, 0
};
static HTAsmFunction g_fnCarryUpdate = { "CarryUpdate", nullptr, nullptr, nullptr };
using PFN_CarryUpdate = void (__fastcall *)(unsigned char *, void *, unsigned char);

static void __fastcall Hook_CarryUpdate(unsigned char *rel, void *ctx, unsigned char local) {
  auto original = (PFN_CarryUpdate)g_fnCarryUpdate.origin;
  if (!local || !g_opts.allowCarryLegStretch || !rel) {
    original(rel, ctx, local);
    return;
  }

  const auto before = CarryStep::snapshot(rel);
  original(rel, ctx, local);
  if (before.canRestore && g_opts.allowCarryLegStretch && CarryStep::restore(rel, before)) {
    static LONG logged = 0;
    if (InterlockedCompareExchange(&logged, 1, 0) == 0)
      ToolkitLog("CarryStep: restored native step for local carrier (first hit)");
  }
}

void ToolkitLog(const char *fmt, ...) {
  char path[MAX_PATH];
  HTGetGameExeFolder(path, sizeof(path));
  char file[MAX_PATH + 64];
  snprintf(file, sizeof(file), "%s\\htmodloader\\sky-toolkit.log", path);
  FILE *f = fopen(file, "ab");
  if (!f) return;
  SYSTEMTIME st;
  GetLocalTime(&st);
  fprintf(f, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
  va_list ap;
  va_start(ap, fmt);
  vfprintf(f, fmt, ap);
  va_end(ap);
  fprintf(f, "\n");
  fclose(f);
}

typedef void (__fastcall *PFN_Two)(void *self, void *ctx);
typedef void (__fastcall *PFN_SetVisible)(void *self, char visible);

// The DisplaySettings view update runs every frame while the menu object is
// alive, so it cannot be used as a visibility signal; only log the first hit.
static void __fastcall Hook_DisplayUpdate(void *self, void *ctx) {
  static bool logged = false;
  if (!logged) {
    logged = true;
    ToolkitLog("DisplaySettingsMenu::Update first call this=%p ctx=%p", self, ctx);
  }
  ((PFN_Two)g_fnDisplayUpdate.origin)(self, ctx);
}

static void __fastcall Hook_DisplayClose(void *self, void *ctx) {
  ((PFN_Two)g_fnDisplayClose.origin)(self, ctx);
  g_displaySettingsOpen = false;
  ToolkitLog("DisplaySettingsMenu::OnClose this=%p", self);
}

static void __fastcall Hook_DisplaySetVisible(void *self, char visible) {
  ((PFN_SetVisible)g_fnDisplaySetVisible.origin)(self, visible);
  g_displaySettingsOpen = (visible != 0);
  g_lastSettingsTick = GetTickCount();
  ToolkitLog("DisplaySettingsMenu::SetVisible(%d) this=%p", (int)visible, self);
}

static void OnBuilder(int kind) {
  g_lastBuilderTick = GetTickCount();
  if (g_lastBuilderKind != kind) {
    g_lastBuilderKind = kind;
    ToolkitLog("settings page builder %d called", kind);
  }
}

static void __fastcall Hook_ControlPage(void *self, void *ctx) {
  OnBuilder(0);
  ((PFN_Two)g_fnControlPage.origin)(self, ctx);
}
static void __fastcall Hook_AudioPage(void *self, void *ctx) {
  OnBuilder(1);
  ((PFN_Two)g_fnAudioPage.origin)(self, ctx);
}
static void __fastcall Hook_GraphicsPage(void *self, void *ctx) {
  static bool firstFrame = true;
  LONG now = GetTickCount();
  if (g_nativeModMode && (now - g_lastGfxPageTick) > 800) {
    // The page was closed without a BuildPage/OnClose notification; stop
    // intercepting GraphicsSettingsMenu so the real page works normally.
    g_nativeModMode = false;
    firstFrame = true;
  }
  OnBuilder(2);
  g_lastGfxPageTick = now;
  if (g_nativeModMode) {
    native::Result result = native::BuildPage(self, firstFrame);
    firstFrame = false;
    if (result == native::Result::Failed) {
      firstFrame = true;
      g_nativeModMode = false;
      ToolkitLog("SkyToolkitSettings: build failed, falling back to native GraphicsSettings");
      ((PFN_Two)g_fnGraphicsPage.origin)(self, ctx);
    }
    return;
  }
  firstFrame = true;
  ((PFN_Two)g_fnGraphicsPage.origin)(self, ctx);
}

static void __fastcall Hook_GraphicsClose(void *self, void *ctx) {
  ((PFN_Two)g_fnGraphicsClose.origin)(self, ctx);
  if (g_nativeModMode) ToolkitLog("GraphicsSettingsMenu::OnClose: leaving native mod page");
  g_nativeModMode = false;
  g_nativeModSubPage = 0;
  g_openModSettingsRequest = false;
}
static void __fastcall Hook_PlayStationPage(void *self, void *ctx) {
  OnBuilder(3);
  ((PFN_Two)g_fnPlayStationPage.origin)(self, ctx);
}

static int ReadCounter(uintptr_t rva) {
  if (!g_base) return 0;
  return *(volatile int *)(g_base + rva);
}

bool GameSettingsPageVisible() {
  if (g_displaySettingsOpen) return true;
  LONG now = GetTickCount();
  if (g_lastBuilderTick && (now - g_lastBuilderTick) < 400) return true;
  if (ReadCounter(RVA_CONTROL_SETTINGS_OPEN_COUNT) > 0) return true;
  if (ReadCounter(RVA_AUDIO_SETTINGS_OPEN_COUNT) > 0) return true;
  if (ReadCounter(RVA_GRAPHICS_SETTINGS_OPEN_COUNT) > 0) return true;
  return false;
}

static bool HookOne(const HTAsmSig *sig, HTAsmFunction *fn, void *detour, const char *name, bool *ok) {
  *ok = false;
  if (!HTSigScanFunc(sig, fn) || !fn->fn) {
    ToolkitLog("signature not found: %s", name);
    return false;
  }
  fn->detour = detour;
  if (HTAsmHookCreate(g_hModule, fn) != HT_SUCCESS) {
    ToolkitLog("HTAsmHookCreate failed: %s (fn=%p)", name, fn->fn);
    return false;
  }
  if (HTAsmHookEnable(g_hModule, fn->fn) != HT_SUCCESS) {
    ToolkitLog("HTAsmHookEnable failed: %s", name);
    return false;
  }
  *ok = true;
  ToolkitLog("hooked %s at %p", name, fn->fn);
  return true;
}

bool InstallGameHooks() {
  ToolkitLog("=== sky-toolkit hooks installing, base=%p ===", (void *)g_base);
  HookOne(&sig_DisplaySettingsUpdate, &g_fnDisplayUpdate, (void *)Hook_DisplayUpdate, "DisplaySettingsMenu::Update", &g_hookDisplayUpdate);
  HookOne(&sig_DisplaySettingsClose, &g_fnDisplayClose, (void *)Hook_DisplayClose, "DisplaySettingsMenu::OnClose", &g_hookDisplayClose);
  HookOne(&sig_DisplaySettingsSetVisible, &g_fnDisplaySetVisible, (void *)Hook_DisplaySetVisible, "DisplaySettingsMenu::SetVisible", &g_hookDisplaySet);
  HookOne(&sig_ControlSettingsPage, &g_fnControlPage, (void *)Hook_ControlPage, "ControlSettingsMenu::BuildPage", &g_hookControl);
  HookOne(&sig_AudioSettingsPage, &g_fnAudioPage, (void *)Hook_AudioPage, "AudioSettingsMenu::BuildPage", &g_hookAudio);
  HookOne(&sig_GraphicsSettingsPage, &g_fnGraphicsPage, (void *)Hook_GraphicsPage, "GraphicsSettingsMenu::BuildPage", &g_hookGraphics);
  HookOne(&sig_PlayStationSettingsPage, &g_fnPlayStationPage, (void *)Hook_PlayStationPage, "PlayStationSettingsMenu::BuildPage", &g_hookPS);
  HookOne(&sig_GraphicsSettingsClose, &g_fnGraphicsClose, (void *)Hook_GraphicsClose, "GraphicsSettingsMenu::OnClose", &g_hookGraphicsClose);
  InstallUtilMenuHook();
  if (g_base) {
    void *origin = nullptr;
    if (HTAsmHookCreateRaw(g_hModule, (void *)(g_base + RVA_TIMELINE_UPDATE), (void *)Hook_TimelineUpdate, &origin) == HT_SUCCESS) {
      g_fnTimelineUpdate.origin = origin;
      g_fnTimelineUpdate.fn = (void *)(g_base + RVA_TIMELINE_UPDATE);
      g_fnTimelineUpdate.detour = (void *)Hook_TimelineUpdate;
      if (HTAsmHookEnable(g_hModule, g_fnTimelineUpdate.fn) == HT_SUCCESS) {
        g_hookTimelineUpdate = true;
        ToolkitLog("hooked TimelineBarn::Update at %p", g_fnTimelineUpdate.fn);
      }
    }
    origin = nullptr;
    if (HTAsmHookCreateRaw(g_hModule, (void *)(g_base + RVA_SNAPTOcam_UPDATE), (void *)Hook_SnapToCamUpdate, &origin) == HT_SUCCESS) {
      g_fnSnapToCamUpdate.origin = origin;
      g_fnSnapToCamUpdate.fn = (void *)(g_base + RVA_SNAPTOcam_UPDATE);
      g_fnSnapToCamUpdate.detour = (void *)Hook_SnapToCamUpdate;
      if (HTAsmHookEnable(g_hModule, g_fnSnapToCamUpdate.fn) == HT_SUCCESS) {
        g_hookSnapToCam = true;
        ToolkitLog("hooked SnapToCam::Update at %p", g_fnSnapToCamUpdate.fn);
      }
    }
    origin = nullptr;
    if (HTAsmHookCreateRaw(g_hModule, (void *)(g_base + RVA_EVENT_CREATE), (void *)Hook_EventCreate, &origin) == HT_SUCCESS) {
      g_fnEventCreate.origin = origin;
      g_fnEventCreate.fn = (void *)(g_base + RVA_EVENT_CREATE);
      g_fnEventCreate.detour = (void *)Hook_EventCreate;
      if (HTAsmHookEnable(g_hModule, g_fnEventCreate.fn) == HT_SUCCESS) {
        g_hookEventCreate = true;
        ToolkitLog("hooked EventCreate at %p", g_fnEventCreate.fn);
      }
    }
    origin = nullptr;
    if (HTAsmHookCreateRaw(g_hModule, (void *)(g_base + RVA_EVENT_DISPATCH), (void *)Hook_EventDispatch, &origin) == HT_SUCCESS) {
      g_fnEventDispatch.origin = origin;
      g_fnEventDispatch.fn = (void *)(g_base + RVA_EVENT_DISPATCH);
      g_fnEventDispatch.detour = (void *)Hook_EventDispatch;
      if (HTAsmHookEnable(g_hModule, g_fnEventDispatch.fn) == HT_SUCCESS) {
        g_hookEventDispatch = true;
        ToolkitLog("hooked EventDispatch at %p", g_fnEventDispatch.fn);
      }
    }
    origin = nullptr;
    if (HTAsmHookCreateRaw(g_hModule, (void *)(g_base + RVA_FADE_TICK), (void *)Hook_FadeTick, &origin) == HT_SUCCESS) {
      g_fnFadeTick.origin = origin;
      g_fnFadeTick.fn = (void *)(g_base + RVA_FADE_TICK);
      g_fnFadeTick.detour = (void *)Hook_FadeTick;
      if (HTAsmHookEnable(g_hModule, g_fnFadeTick.fn) == HT_SUCCESS) {
        g_hookFadeTick = true;
        ToolkitLog("hooked FadeEvent::Update at %p", g_fnFadeTick.fn);
      }
    }
    origin = nullptr;
    if (HTAsmHookCreateRaw(g_hModule, (void *)(g_base + RVA_HINT_BUTTON_BUILD), (void *)Hook_HintButtonBuild, &origin) == HT_SUCCESS) {
      g_fnHintButtonBuild.origin = origin;
      g_fnHintButtonBuild.fn = (void *)(g_base + RVA_HINT_BUTTON_BUILD);
      g_fnHintButtonBuild.detour = (void *)Hook_HintButtonBuild;
      if (HTAsmHookEnable(g_hModule, g_fnHintButtonBuild.fn) == HT_SUCCESS) {
        g_hookHintButtonBuild = true;
        ToolkitLog("hooked HintButton::Build at %p", g_fnHintButtonBuild.fn);
      }
    }
    // Do not use these object offsets on a different build.
    static constexpr unsigned char carryHeader[] = {
      0x55, 0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xec, 0xf8, 0x01, 0x00, 0x00
    };
    auto target = reinterpret_cast<void *>(g_base + kCarryUpdateRva);
    if (HTSigScan(&sig_CarrierBranch) != reinterpret_cast<void *>(g_base + kCarrierBranchRva) ||
        std::memcmp(target, carryHeader, sizeof(carryHeader)) != 0) {
      ToolkitLog("CarryStep: unsupported relationship update; hook skipped");
    } else {
      g_fnCarryUpdate.fn = target;
      g_fnCarryUpdate.detour = (void *)Hook_CarryUpdate;
      if (HTAsmHookCreate(g_hModule, &g_fnCarryUpdate) != HT_SUCCESS || !g_fnCarryUpdate.origin) {
        ToolkitLog("CarryStep: hook creation failed");
      } else if (HTAsmHookEnable(g_hModule, target) != HT_SUCCESS) {
        ToolkitLog("CarryStep: hook enable failed");
      } else {
        g_hookCarryUpdate = true;
        ToolkitLog("CarryStep: hooked CarryUpdate, enabled=%d", (int)g_opts.allowCarryLegStretch);
      }
    }
  }
  return g_hookControl || g_hookAudio || g_hookGraphics;
}

void RemoveGameHooks() {
  if (g_hookDisplayUpdate && g_fnDisplayUpdate.fn) HTAsmHookDisable(g_hModule, g_fnDisplayUpdate.fn);
  if (g_hookDisplayClose && g_fnDisplayClose.fn) HTAsmHookDisable(g_hModule, g_fnDisplayClose.fn);
  if (g_hookDisplaySet && g_fnDisplaySetVisible.fn) HTAsmHookDisable(g_hModule, g_fnDisplaySetVisible.fn);
  if (g_hookControl && g_fnControlPage.fn) HTAsmHookDisable(g_hModule, g_fnControlPage.fn);
  if (g_hookAudio && g_fnAudioPage.fn) HTAsmHookDisable(g_hModule, g_fnAudioPage.fn);
  if (g_hookGraphics && g_fnGraphicsPage.fn) HTAsmHookDisable(g_hModule, g_fnGraphicsPage.fn);
  if (g_hookPS && g_fnPlayStationPage.fn) HTAsmHookDisable(g_hModule, g_fnPlayStationPage.fn);
  if (g_hookGraphicsClose && g_fnGraphicsClose.fn) HTAsmHookDisable(g_hModule, g_fnGraphicsClose.fn);
  g_hookDisplayUpdate = g_hookDisplayClose = g_hookDisplaySet = false;
  g_hookControl = g_hookAudio = g_hookGraphics = g_hookPS = g_hookGraphicsClose = false;
  if (g_hookTimelineUpdate && g_fnTimelineUpdate.fn) HTAsmHookDisable(g_hModule, g_fnTimelineUpdate.fn);
  g_hookTimelineUpdate = false;
  if (g_hookSnapToCam && g_fnSnapToCamUpdate.fn) HTAsmHookDisable(g_hModule, g_fnSnapToCamUpdate.fn);
  g_hookSnapToCam = false;
  if (g_hookEventCreate && g_fnEventCreate.fn) HTAsmHookDisable(g_hModule, g_fnEventCreate.fn);
  g_hookEventCreate = false;
  if (g_hookEventDispatch && g_fnEventDispatch.fn) HTAsmHookDisable(g_hModule, g_fnEventDispatch.fn);
  g_hookEventDispatch = false;
  if (g_hookFadeTick && g_fnFadeTick.fn) HTAsmHookDisable(g_hModule, g_fnFadeTick.fn);
  g_hookFadeTick = false;
  if (g_hookHintButtonBuild && g_fnHintButtonBuild.fn) HTAsmHookDisable(g_hModule, g_fnHintButtonBuild.fn);
  g_hookHintButtonBuild = false;
  if (g_hookCarryUpdate && g_fnCarryUpdate.fn) HTAsmHookDisable(g_hModule, g_fnCarryUpdate.fn);
  g_hookCarryUpdate = false;
  RemoveUtilMenuHook();
}
