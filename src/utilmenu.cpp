// sky-toolkit: adds a native "模组设置" (Mod Settings) button to the system
// menu (UtilMenu), right after the "退出" (Quit) button.
//
// Reverse engineering notes for Sky PC 0.35.6.433304:
//   UtilMenu : Menu, object vtable 0x141f14300
//     [5] 0x1409dc250  wrapper: allocates a vector of button items (0x16c0 bytes
//                      = 14 * 0x1a0), calls 0x1409dc300 to fill it (13 buttons:
//                      home/shop/friends/codes/account/inbox/news, graphics/
//                      audio/control/social/support/quit) and 0x1409e2150 to
//                      build the "UtilMenu" view from the items.
//   Item layout (0x1a0 bytes):
//     +0x000 vtable 0x141ec29a0
//     +0x010 TgcString label (localization key, e.g. "system_button_quit")
//     +0x0c0 icon/style resource handle
//     +0x118 click callback functor { vtable, a, b } (inline storage)
//     +0x150 pointer to the active functor (inline storage at +0x118)
//     +0x198 / +0x19a flags
//   Functor vtable: [0]/[1] copy ctor, [2] invoke, [4] deleting dtor.
//
// We hook the view builder 0x1409e2150 (unique signature), append a clone of
// the quit item with our own label and callback before the view is built, so
// the grid layout treats it as a regular button.
#include <stdio.h>
#include <string.h>
#include "toolkit.h"
#include "nativepage.h"
#include "htmodloader/htmod.h"
#include "htmodloader/htmodloader.h"

volatile bool g_openModSettingsRequest = false;
volatile bool g_nativeModMode = false;
volatile int g_nativeModSubPage = 0;

// UtilMenu buttons (order matches the 13 items built by 0x1409dc300).
struct UtilButtonInfo {
  const char *key;
  const char *zh;
  const char *en;
};
static const UtilButtonInfo g_utilButtons[] = {
  { "system_button_home",      "传送门",     "Portals" },
  { "system_button_shop",      "商店",       "Shop" },
  { "system_button_friends",   "朋友",       "Friends" },
  { "system_button_codes",     "Sky 代码",   "Sky Codes" },
  { "system_button_account",   "账号",       "Account" },
  { "system_button_inbox",     "信箱",       "Inbox" },
  { "system_button_starboard", "新闻",       "News" },
  { "system_button_graphics",  "画质",       "Graphics" },
  { "system_button_audio",     "音频",       "Audio" },
  { "system_button_control",   "操作",       "Control" },
  { "system_button_social",    "社交媒体",   "Social" },
  { "system_button_support",   "客服",       "Support" },
  { "system_button_quit",      "退出",       "Quit" },
};
int NativeHiddenButtonCount() { return (int)(sizeof(g_utilButtons) / sizeof(g_utilButtons[0])); }
const char *NativeHiddenButtonLabel(int index) {
  if (index < 0 || index >= NativeHiddenButtonCount()) return "";
  return g_opts.language == 1 ? g_utilButtons[index].en : g_utilButtons[index].zh;
}

#define RVA_TGCSTRING_ASSIGN 0x1da100

static const HTAsmSig sig_UtilMenuView = {
  "55 41 57 41 56 41 55 41 54 56 57 53 B8 78 18 00 00 E8 ? ? ? ? 48 29 C4 48 8D AC 24 80 00 00 00 "
  "C5 F8 29 BD E0 17 00 00 C5 F8 29 B5 D0 17 00 00 4C 89 85 C8 17 00 00",
  HT_SCAN_DIRECT,
  0
};

static HTAsmFunction g_fnUtilMenuView = { "UtilMenu::BuildView", nullptr, nullptr, nullptr };
static bool g_hookUtilMenu = false;

typedef void (__fastcall *PFN_UtilMenuView)(void *self, void *ctx, void *vec);
typedef void (__fastcall *PFN_TgcAssign)(void *dst, const void *src);

// ---- our click callback functor -------------------------------------------
extern void *g_functorVtable[12];
static void *__fastcall Functor_CopyCtor(void *src, void *dst) {
  *(void **)dst = (void *)&g_functorVtable;
  memcpy((char *)dst + 8, (char *)src + 8, 16);
  return dst;
}
struct FunctorObj { void *vtable; void *a; void *b; };
static FunctorObj g_gfxFunctor = { nullptr, nullptr, nullptr };
static volatile bool g_gfxFunctorValid = false;

static void __fastcall Functor_Invoke(void *self) {
  FunctorObj *f = (FunctorObj *)self;
  if (f && f->a == (void *)1) {
    g_nativeModSubPage = 1;
    ToolkitLog("ModSettings: open hide-buttons sub-page");
    return;
  }
  if (f && f->a == (void *)2) {
    g_nativeModSubPage = 0;
    ToolkitLog("ModSettings: back to main page");
    return;
  }
  if (g_gfxFunctorValid && g_gfxFunctor.vtable) {
    // Let the game's settings state machine enter the GraphicsSettingsMenu;
    // Hook_GraphicsPage replaces only its view construction with our page.
    typedef void (__fastcall *PFN_Invoke)(void *);
    PFN_Invoke inv = (PFN_Invoke)(((void **)g_gfxFunctor.vtable)[2]);
    g_nativeModMode = true;
    g_nativeModSubPage = 0;
    g_lastGfxPageTick = GetTickCount();
    inv(&g_gfxFunctor);
  } else {
    ToolkitLog("UtilMenu: graphics callback unavailable; mod page not opened");
  }
}
static void __fastcall Functor_Noop(void *self) { (void)self; }
static void *__fastcall Functor_Data(void *self) { return (char *)self + 8; }
static void *__fastcall Functor_CopyCtor2(void *src, void *dst) { return Functor_CopyCtor(src, dst); }

void *g_functorVtable[12] = {
  (void *)Functor_CopyCtor, (void *)Functor_CopyCtor, (void *)Functor_Invoke,
  (void *)Functor_Noop, (void *)Functor_Noop, (void *)Functor_Data,
  (void *)Functor_CopyCtor2, (void *)Functor_CopyCtor2, (void *)Functor_Invoke,
  (void *)Functor_Noop, (void *)Functor_Noop, (void *)Functor_Data,
};

// ---- label -----------------------------------------------------------------
// TgcString (0xb0 bytes): 0x10-byte header, then four sub-strings of 0x28 bytes
// each: 16-byte inline data buffer at +0x00, size at +0x10, capacity at +0x18,
// heap flag at +0x20 (relative to the sub-string). Absolute offsets:
//   sub1: data 0x10, size 0x20, cap 0x28, flag 0x30
//   sub2: data 0x38, size 0x48, cap 0x50, flag 0x58
//   sub3: data 0x60, size 0x70, cap 0x78, flag 0x80
//   sub4: data 0x88, size 0x98, cap 0xa0, flag 0xa8
static void SetItemLabel(char *item, const char *utf8) {
  PFN_TgcAssign assign = (PFN_TgcAssign)(g_base + RVA_TGCSTRING_ASSIGN);
  // The clone shares the quit label's heap buffer; wipe the whole TgcString
  // area first so the assignment allocates a private buffer.
  memset(item + 0x10, 0, 0xb0);
  unsigned char tmp[0xb0];
  memset(tmp, 0, sizeof(tmp));
  *(const char **)(tmp + 0x10) = utf8;
  *(uint64_t *)(tmp + 0x20) = strlen(utf8);
  *(uint64_t *)(tmp + 0x28) = 0x1f;
  tmp[0x30] = 1;
  assign(item + 0x10, tmp);
}

static bool ItemLabelIs(char *item, const char *key) {
  uint64_t size = *(uint64_t *)(item + 0x30);
  uint64_t cap = *(uint64_t *)(item + 0x38);
  const char *data = cap >= 0x10 ? *(const char **)(item + 0x20) : item + 0x20;
  return size == strlen(key) && memcmp(data, key, size) == 0;
}

static void CaptureGraphicsFunctor(char *begin, char *end) {
  const size_t itemSize = 0x1a0;
  for (char *it = begin; it + itemSize <= end; it += itemSize) {
    if (ItemLabelIs(it, "system_button_graphics")) {
      void *f = *(void **)(it + 0x150);
      if (f) {
        memcpy(&g_gfxFunctor, f, sizeof(FunctorObj));
        if (!g_gfxFunctorValid) ToolkitLog("UtilMenu: graphics functor captured vt=%p a=%p b=%p", g_gfxFunctor.vtable, g_gfxFunctor.a, g_gfxFunctor.b);
        g_gfxFunctorValid = true;
      }
      return;
    }
  }
}

static unsigned char g_itemTemplate[0x1a0];
static volatile bool g_itemTemplateValid = false;
static volatile bool g_loggedHidden = false;

static int UtilIndexForItem(const char *item) {
  for (int i = 0; i < NativeHiddenButtonCount(); i++) {
    if (ItemLabelIs((char *)item, g_utilButtons[i].key)) return i;
  }
  return -1;
}

// Replaces the cloned icon/texture-params block at item+0xc0 with the
// "UiMenuSequencerPatternMode" image resource (base+0x269a788). 0x141575b10
// fills the 24-byte texture params from an Image resource object; the game then
// sets +0xd8 = 1.0f and zeroes the remaining fields (+0xdc..+0xff).
static void ApplyModIcon(unsigned char *item) {
  if (!g_base) return;
  typedef void (__fastcall *PFN_FillIconParams)(void *resource, void *out);
  ((PFN_FillIconParams)(g_base + 0x1575b10))((void *)(g_base + 0x269a788), item + 0xc0);
  *(float *)(item + 0xd8) = 1.0f;
  memset(item + 0xdc, 0, 0x24);
}

// Captures a pristine quit item (used as visual template for mod sub-page
// buttons) before any item is reordered.
static void CaptureItemTemplate(char *vec) {
  if (g_itemTemplateValid) return;
  char *begin = *(char **)(vec);
  char *end = *(char **)(vec + 8);
  const size_t itemSize = 0x1a0;
  if (!begin || !end) return;
  char *templ = nullptr;
  for (char *it = begin; it + itemSize <= end; it += itemSize) {
    if (ItemLabelIs(it, "system_button_quit")) { templ = it; break; }
  }
  if (!templ) templ = end - itemSize;
  if (templ < begin) return;
  memcpy(g_itemTemplate, templ, itemSize);
  ApplyModIcon(g_itemTemplate);
  g_itemTemplateValid = true;
  ToolkitLog("UtilMenu: item template captured");
}

// Fills a 0x1a0-byte UtilMenu item slot with our "mod settings" button item
// (cloned from the quit item's visual style, with our own label and callback).
static void FillModItem(char *item) {
  static const char kLabel[] = "sky_toolkit_mod_settings"; // localized by Hook_LocalizeKey
  // Replace the click callback with our own static functor object. The item
  // stores a pointer to the functor at +0x150; the destructor calls its vtable
  // slot 4 (deleting dtor, dl=1) which is a no-op for our vtable.
  static struct { void *vtable; void *a; void *b; } s_modFunctor = { nullptr, nullptr, nullptr };
  s_modFunctor.vtable = (void *)g_functorVtable;
  memcpy(item, g_itemTemplate, 0x1a0);
  SetItemLabel(item, kLabel);
  *(void **)(item + 0x150) = &s_modFunctor;
  *(void **)(item + 0x120) = nullptr;
  *(void **)(item + 0x128) = nullptr;
  *(void **)(item + 0x190) = nullptr;
}

bool BuildNativeSubPageButton(void *builder, const char *elementId, const char *label, int action) {
  if (!builder || !label || !g_itemTemplateValid) return false;
  using PFN_PushPath = void (__fastcall *)(void *scope, void *builder);
  using PFN_BeginButton = void (__fastcall *)(void *a, void *scope, void *item);
  static FunctorObj openFunctor = { nullptr, nullptr, nullptr };
  static FunctorObj backFunctor = { nullptr, nullptr, nullptr };
  openFunctor.vtable = (void *)g_functorVtable;
  openFunctor.a = (void *)1;
  openFunctor.b = nullptr;
  backFunctor.vtable = (void *)g_functorVtable;
  backFunctor.a = (void *)2;
  backFunctor.b = nullptr;

  unsigned char item[0x1a0];
  memcpy(item, g_itemTemplate, sizeof(item));
  memset(item + 0x10, 0, 0xb0);
  *(const char **)(item + 0x20) = label;
  *(uint64_t *)(item + 0x30) = strlen(label);
  *(uint64_t *)(item + 0x38) = 0x1f;
  item[0x40] = 1;
  *(void **)(item + 0x150) = (action == 1) ? (void *)&openFunctor : (void *)&backFunctor;
  *(void **)(item + 0x190) = nullptr;
  item[0x110] = 1;
  *(const char **)((char *)builder + 0x11f8) = elementId;
  ((unsigned char *)builder)[0x1290] = 1;
  unsigned char scope[0x20] = {};
  ((PFN_PushPath)(g_base + 0x18d420))(scope, builder);
  // BeginButton's own trailing 0x190950 pop consumes this scope entry (its
  // internal push is consumed by 0x437dd0), so do not pop again here.
  ((PFN_BeginButton)(g_base + 0x9e3250))(scope, scope, item);
  return true;
}

static void InjectModButton(char *vec) {
  char *begin = *(char **)(vec);
  char *end = *(char **)(vec + 8);
  char *cap = *(char **)(vec + 0x10);
  const size_t itemSize = 0x1a0;
  if (!begin || !end || !cap) return;
  if ((size_t)(end - begin) < itemSize) return;
  if (end + itemSize > cap) {
    ToolkitLog("UtilMenu: no room in item vector (end=%p cap=%p)", end, cap);
    return;
  }
  if (!g_itemTemplateValid) return;

  char *item = end;
  FillModItem(item);
  *(void **)(vec + 8) = end + itemSize;
  ToolkitLog("UtilMenu: mod button injected, count=%d", (int)((end + itemSize - begin) / itemSize));
}

// ---- localization hook -----------------------------------------------------
// The text renderer resolves "Text" keys through the localization resource
// vtable method 0x141b92a90 -> 0x141bcd490 (self, key, outBuf, size). Unknown
// keys are copied as-is; we provide a proper localized label for our key.
static const HTAsmSig sig_LocalizeKey = {
  "55 48 89 E5 48 81 C1 48 04 00 00 45 89 C9 5D E9 ? ? ? ?",
  HT_SCAN_DIRECT,
  0
};
static HTAsmFunction g_fnLocalizeKey = { "Localization::Get", nullptr, nullptr, nullptr };
static bool g_hookLocalize = false;
typedef char (__fastcall *PFN_LocalizeKey)(void *self, const char *key, char *out, unsigned size);

static char __fastcall Hook_LocalizeKey(void *self, const char *key, char *out, unsigned size) {
  static int probeCount = 0;
  if (key && probeCount < 40 && (strncmp(key, "sky_toolkit", 11) == 0 || strncmp(key, "system_button", 13) == 0 || strncmp(key, "graphics_setting", 16) == 0)) {
    probeCount++;
    ToolkitLog("LocalizeKey probe[%d]: key=%s size=%u", probeCount, key, size);
  }
  if (key && strcmp(key, "sky_toolkit_mod_settings") == 0) {
    const char *text = (g_opts.language == 0) ? "Tweak设置" : "Tweak Settings";
    if (out && size) {
      size_t n = strlen(text);
      if (n > size - 1) n = size - 1;
      memcpy(out, text, n);
      out[n] = 0;
    }
    return 1;
  }
  return ((PFN_LocalizeKey)g_fnLocalizeKey.origin)(self, key, out, size);
}

// ---- Tgui text override ----------------------------------------------------
// 0x1401d9860(elem, TgcString* key) sets the "Text" property of the element.
// The independent mod view supplies its own title text; these substitutions
// remain for the system-menu entry and the legacy ImGui fallback path.
static const HTAsmSig sig_SetText = {
  "55 41 56 56 57 53 48 83 EC 30 48 8D 6C 24 30 48 89 D7 48 89 CE 48 8B 41 28 48 85 C0 0F 84 ? ? ? ? "
  "48 8B 58 28 48 85 DB 74 2F 48 8B 03 48 89 D9 FF 50 10 81 38 34 4B 36 81 74 14",
  HT_SCAN_DIRECT,
  0
};
static HTAsmFunction g_fnSetText = { "Tgui::SetText", nullptr, nullptr, nullptr };
static bool g_hookSetText = false;
typedef void *(__fastcall *PFN_SetText)(void *elem, const void *tgcstr);

static const char *TgcData(const void *t) {
  if (!t) return nullptr;
  uint64_t cap = *(const uint64_t *)((const char *)t + 0x28);
  return cap >= 0x10 ? *(const char *const *)((const char *)t + 0x10) : (const char *)t + 0x10;
}
static uint64_t TgcSize(const void *t) {
  return t ? *(const uint64_t *)((const char *)t + 0x20) : 0;
}

// A TgcString literal: 0x10 header + 4 entries of 0x28 bytes.
static void MakeTgcLiteral(unsigned char *buf, const char *text) {
  memset(buf, 0, 0xb0);
  *(const char **)(buf + 0x10) = text;
  *(uint64_t *)(buf + 0x20) = strlen(text);
  *(uint64_t *)(buf + 0x28) = 0x1f;
  buf[0x30] = 1;
}

// Build a distinct Tgui view using the same text-node factory used by the
// native GraphicsSettings page. The graphics menu object remains the host for
// navigation/Esc handling, but the submitted view is named SkyToolkitSettings
// and does not reuse or mutate the GraphicsSettings view.
void BuildNativeModSettingsPage(void *self, void *ctx) {
  (void)self;
  (void)ctx;
  if (!g_base) return;

  using PFN_NoArgs = void *(__fastcall *)();
  using PFN_AllocSetup = void *(__fastcall *)(uint32_t, uint32_t, void *);
  using PFN_StringView = void *(__fastcall *)(void *, void *, uint32_t);
  using PFN_BeginView = void *(__fastcall *)(void *, void *, const char *);
  using PFN_MakeTextPrototype = void *(__fastcall *)();
  using PFN_MakeTextNode = void *(__fastcall *)(void *, void *, void *, void *);
  using PFN_SetPointerProperty = bool (__fastcall *)(void *, void *, const char *, void *);
  using PFN_SubmitView = void *(__fastcall *)(void *, void *);
  using PFN_EndView = void (__fastcall *)(void *);
  using PFN_DestroyContext = void (__fastcall *)(void *);

  struct alignas(32) BuildStorage {
    unsigned char allocatorContext[0x20];
    unsigned char nameView[0x20];
    unsigned char viewBuilder[0x1340];
    unsigned char elementInit[0x80];
    unsigned char childRefs[0x48];
    unsigned char titleText[0xb0];
  } storage{};

  auto fnAllocId = (PFN_NoArgs)(g_base + 0x0f3270);
  auto fnAllocSetup = (PFN_AllocSetup)(g_base + 0x0b8990);
  auto fnStringView = (PFN_StringView)(g_base + 0x18cd20);
  auto fnBeginView = (PFN_BeginView)(g_base + 0x751ef0);
  auto fnMakeTextPrototype = (PFN_MakeTextPrototype)(g_base + 0x304e60);
  auto fnMakeTextNode = (PFN_MakeTextNode)(g_base + 0x2f02a0);
  auto fnSetPointerProperty = (PFN_SetPointerProperty)(g_base + 0x760040);
  auto fnSetText = (PFN_SetText)(g_base + 0x1d9860);
  auto fnGetTguiBarn = (PFN_NoArgs)(g_base + 0x74ae80);
  auto fnSubmitView = (PFN_SubmitView)(g_base + 0x75be60);
  auto fnEndView = (PFN_EndView)(g_base + 0x7525b0);
  auto fnDestroyContext = (PFN_DestroyContext)(g_base + 0x044a10);

  // Match the native view builders' stack allocator setup and string-view
  // construction. BeginView initializes the builder's internal node stack.
  *(uint32_t *)(storage.allocatorContext + 0x10) = 0x400000;
  storage.allocatorContext[0x14] = 1;
  *(uint32_t *)(storage.allocatorContext + 0x18) = (uint32_t)(uintptr_t)fnAllocId();
  void *arena = fnAllocSetup(0x400000, 1, storage.allocatorContext);
  if (!arena) {
    ToolkitLog("native Tgui page: allocator setup returned null");
    return;
  }
  fnStringView(storage.nameView, arena, 0x400000);
  fnBeginView(storage.viewBuilder, storage.nameView, "SkyToolkitSettings");

  // Tie the view root to the GraphicsSettingsMenu host. Without UserContext,
  // TguiBarn keeps the independently submitted view alive after Esc closes the
  // host menu, which leaves its text orphaned on screen.
  void *rootHandle = *(void **)(storage.viewBuilder + 0x12b0);
  void *ownerContext = self;
  void *rootProperties = rootHandle ? *(void **)((char *)rootHandle + 0x28) : nullptr;
  bool bound = false;
  if (rootHandle && rootProperties) {
    bound = fnSetPointerProperty(rootProperties,
        (char *)rootHandle + 0x450, "UserContext", &ownerContext);
    if (bound) *(uint8_t *)((char *)rootHandle + 0x3c) |= 0x20;
  } else if (rootHandle) {
    *(void **)((char *)rootHandle + 0x450) = self;
    *(uint8_t *)((char *)rootHandle + 0x3c) |= 0x20;
    bound = true;
  }
  static bool loggedBinding = false;
  if (!loggedBinding) {
    loggedBinding = true;
    ToolkitLog("native Tgui page: root UserContext bound=%d host=%p root=%p props=%p",
               (int)bound, self, rootHandle, rootProperties);
  }

  // 0x140304e60 creates the native text prototype; 0x1402f02a0 instantiates a
  // text node under the current view. Both arguments after the prototype are
  // zero-initialized exactly like the title-node call site in GraphicsSettings.
  void *textPrototype = fnMakeTextPrototype();
  void *titleNode = textPrototype
      ? fnMakeTextNode(storage.viewBuilder, storage.elementInit,
                       textPrototype, storage.childRefs)
      : nullptr;
  if (titleNode) {
    static const char *kTitleZh = "Tweak设置";
    static const char *kTitleEn = "Tweak Settings";
    MakeTgcLiteral(storage.titleText, g_opts.language == 0 ? kTitleZh : kTitleEn);
    fnSetText(titleNode, storage.titleText);
  } else {
    ToolkitLog("native Tgui page: text node factory returned null");
  }

  void *barn = fnGetTguiBarn();
  if (barn) fnSubmitView(barn, storage.viewBuilder);
  fnEndView(storage.viewBuilder);
  fnDestroyContext(storage.allocatorContext);
}

struct TextSub {
  const char *key;      // original localization key set by the game
  const char *zh;
  const char *en;
  unsigned char zhTgc[0xb0];
  unsigned char enTgc[0xb0];
  bool init;
};

static TextSub g_textSubs[] = {
  { "sky_toolkit_mod_settings",           "Tweak设置",              "Tweak Settings",                  {}, {}, false },
  { "graphics_setting_title",             "Tweak设置",              "Tweak Settings",                  {}, {}, false },
  { "graphics_setting_motionbluramount",  "动态模糊",               "Motion Blur",                     {}, {}, false },
  { "graphics_setting_darkmode",          "仅使用黑色全屏渐变",     "Fade To Black Only",              {}, {}, false },
  { "graphics_setting_autoskipcutscenes", "跳过可跳过的过场动画",   "Skip Skippable Cutscenes",        {}, {}, false },
};

static void *__fastcall Hook_SetText(void *elem, const void *tgcstr) {
  if (tgcstr) {
    const char *key = TgcData(tgcstr);
    uint64_t len = TgcSize(tgcstr);
    if (key && len > 0 && len < 64) {
      for (TextSub &sub : g_textSubs) {
        size_t kl = strlen(sub.key);
        if (len != kl || memcmp(key, sub.key, kl) != 0) continue;
        // The system-menu button label must always be translated; the Graphics
        // page rows only while the page was opened from our mod button.
        bool isButtonLabel = (strcmp(sub.key, "sky_toolkit_mod_settings") == 0);
        if (!isButtonLabel && !g_nativeModMode) break;
        if (isButtonLabel) {
          static int n = 0;
          if (n < 3) { n++; ToolkitLog("SetText: replacing button label key on elem=%p", elem); }
        }
        if (!sub.init) {
          sub.init = true;
          MakeTgcLiteral(sub.zhTgc, sub.zh);
          MakeTgcLiteral(sub.enTgc, sub.en);
        }
        return ((PFN_SetText)g_fnSetText.origin)(elem, g_opts.language == 0 ? sub.zhTgc : sub.enTgc);
      }
    }
  }
  return ((PFN_SetText)g_fnSetText.origin)(elem, tgcstr);
}

static bool InstallSetTextHook() {
  if (!HTSigScanFunc(&sig_SetText, &g_fnSetText) || !g_fnSetText.fn) {
    ToolkitLog("signature not found: Tgui::SetText");
    return false;
  }
  g_fnSetText.detour = (void *)Hook_SetText;
  if (HTAsmHookCreate(g_hModule, &g_fnSetText) != HT_SUCCESS ||
      HTAsmHookEnable(g_hModule, g_fnSetText.fn) != HT_SUCCESS) {
    ToolkitLog("failed to hook Tgui::SetText");
    return false;
  }
  g_hookSetText = true;
  ToolkitLog("hooked Tgui::SetText at %p", g_fnSetText.fn);
  return true;
}

// ---- setting row probe -----------------------------------------------------
// 0x1407b15a0(builder, &labelTgcString, flags, variantD, variantA, variantB, variantC)
// creates one setting row (toggle/slider) on the native settings pages.
static const HTAsmSig sig_SetRow = {
  "55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC B8 00 00 00 48 8D AC 24 80 00 00 00 45 89 C6 49 89 D4 48 89 CE "
  "48 8B 9D A0 00 00 00 4C 8B BD A8 00 00 00",
  HT_SCAN_DIRECT,
  0
};
static HTAsmFunction g_fnSetRow = { "Tgui::BuildSettingRow", nullptr, nullptr, nullptr };
static bool g_hookSetRow = false;
typedef void *(__fastcall *PFN_SetRow)(void *a, void *b, int c, void *d, void *e, void *f, void *g);

static void LogVariant(const char *tag, void *v) {
  if (!v) { ToolkitLog("  %s=null", tag); return; }
  uint64_t *q = (uint64_t *)v;
  ToolkitLog("  %s=%p  [0]=%p [8]=%p [0x10]=%p [0x18]=%p [0x20]=%p", tag, v,
    (void *)q[0], (void *)q[1], (void *)q[2], (void *)q[3], (void *)q[4]);
  void *desc = (void *)q[0];
  if (desc >= (void *)0x10000) {
    uint64_t *d = (uint64_t *)desc;
    char line[512];
    int n = snprintf(line, sizeof(line), "     proto=%p:", desc);
    for (int i = 0; i < 24 && n < (int)sizeof(line) - 24; i++)
      n += snprintf(line + n, sizeof(line) - n, " %llx", (unsigned long long)d[i]);
    ToolkitLog("%s", line);
  }
}

static void *__fastcall Hook_SetRow(void *a, void *b, int c, void *d, void *e, void *f, void *g) {
  return ((PFN_SetRow)g_fnSetRow.origin)(a, b, c, d, e, f, g);
}

static bool InstallSetRowHook() {
  if (!HTSigScanFunc(&sig_SetRow, &g_fnSetRow) || !g_fnSetRow.fn) {
    ToolkitLog("signature not found: Tgui::BuildSettingRow");
    return false;
  }
  g_fnSetRow.detour = (void *)Hook_SetRow;
  if (HTAsmHookCreate(g_hModule, &g_fnSetRow) != HT_SUCCESS ||
      HTAsmHookEnable(g_hModule, g_fnSetRow.fn) != HT_SUCCESS) {
    ToolkitLog("failed to hook Tgui::BuildSettingRow");
    return false;
  }
  g_hookSetRow = true;
  ToolkitLog("hooked Tgui::BuildSettingRow at %p", g_fnSetRow.fn);
  return true;
}

static bool InstallLocalizeHook() {
  if (!HTSigScanFunc(&sig_LocalizeKey, &g_fnLocalizeKey) || !g_fnLocalizeKey.fn) {
    ToolkitLog("signature not found: Localization::Get");
    return false;
  }
  g_fnLocalizeKey.detour = (void *)Hook_LocalizeKey;
  if (HTAsmHookCreate(g_hModule, &g_fnLocalizeKey) != HT_SUCCESS ||
      HTAsmHookEnable(g_hModule, g_fnLocalizeKey.fn) != HT_SUCCESS) {
    ToolkitLog("failed to hook Localization::Get");
    return false;
  }
  g_hookLocalize = true;
  ToolkitLog("hooked Localization::Get at %p", g_fnLocalizeKey.fn);
  return true;
}

static volatile int g_traceDtor = 0;
static HTAsmFunction g_fnItemDtor = { "UtilItem::Dtor", nullptr, nullptr, nullptr };
static bool g_hookItemDtor = false;
typedef void (__fastcall *PFN_ItemDtor)(void *item, int flags);
static void __fastcall Hook_ItemDtor(void *item, int flags) {
  if (g_traceDtor > 0) {
    int n = --g_traceDtor;
    char *it = (char *)item;
    ToolkitLog("Dtor[%d] item=%p vt=%p f150=%p flags=%d", n, item, *(void **)it, *(void **)(it + 0x150), flags);
  }
  ((PFN_ItemDtor)g_fnItemDtor.origin)(item, flags);
}
static void InstallItemDtorHook() {
  if (!g_base) return;
  void *addr = (void *)(g_base + 0x2d05e0);
  static const unsigned char expect[12] = {0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x6c,0x24,0x20};
  if (memcmp(addr, expect, sizeof(expect)) != 0) return;
  g_fnItemDtor.fn = addr;
  g_fnItemDtor.detour = (void *)Hook_ItemDtor;
  if (HTAsmHookCreate(g_hModule, &g_fnItemDtor) != HT_SUCCESS ||
      HTAsmHookEnable(g_hModule, g_fnItemDtor.fn) != HT_SUCCESS)
    return;
  g_hookItemDtor = true;
}
// Copies a UtilMenu item to another slot. Items embed a std::function-like
// holder whose +0x150 pointer refers to its own inline functor storage
// (item+0x118) when small-object optimization is used; such self-relative
// pointers must be relocated after the copy, otherwise the item destructor
// treats the inline storage as heap memory and frees an interior pointer.
static void CopyItemFixed(char *dst, const unsigned char *srcBytes, char *srcSlot) {
  memcpy(dst, srcBytes, 0x1a0);
  ptrdiff_t delta = dst - srcSlot;
  if (!delta) return;
  uintptr_t lo = (uintptr_t)srcSlot, hi = lo + 0x1a0;
  for (size_t off = 0; off + 8 <= 0x1a0; off += 8) {
    uintptr_t v = *(uintptr_t *)(dst + off);
    if (v >= lo && v < hi) *(uintptr_t *)(dst + off) = v + (uintptr_t)delta;
  }
}

static void __fastcall Hook_UtilMenuView(void *self, void *ctx, void *vec) {
  static bool logged = false;
  if (!logged) {
    logged = true;
    ToolkitLog("UtilMenu::BuildView first call self=%p ctx=%p vec=%p", self, ctx, vec);
  }
  char *begin = *(char **)(vec);
  char *end = *(char **)(vec + 8);
  char *cap = *(char **)(vec + 0x10);
  const size_t S = 0x1a0;
  const unsigned mask = g_opts.hiddenButtons;
  CaptureItemTemplate((char *)vec);
  if (begin && end && cap && mask) {
    ptrdiff_t bytes = end - begin;
    int n = (bytes > 0 && bytes % (ptrdiff_t)S == 0) ? (int)(bytes / S) : 0;
    if (n > 0 && n <= 13 && cap - begin >= (ptrdiff_t)((n + 1) * S)) {
      static unsigned char stage[14][0x1a0];
      int visible[13], hidden[13], V = 0, H = 0;
      for (int i = 0; i < n; i++) memcpy(stage[i], begin + (size_t)i * S, S);
      CaptureGraphicsFunctor((char *)stage, (char *)stage + (size_t)n * S);
      for (int i = 0; i < n; i++) {
        int idx = UtilIndexForItem((char *)stage[i]);
        if (idx >= 0 && (mask & (1u << idx))) hidden[H++] = i;
        else visible[V++] = i;
      }
      if (H > 0) {
        // Rearrange the vector as [visible..., mod button, hidden...]. The view
        // builder receives only [begin, visible+mod); the hidden items are then
        // left in range for the game's own item cleanup loop after the view is
        // built (same code path that frees every other item).
        for (int i = 0; i < V; i++)
          CopyItemFixed(begin + (size_t)i * S, stage[visible[i]], begin + (size_t)visible[i] * S);
        FillModItem(begin + (size_t)V * S);
        for (int i = 0; i < H; i++)
          CopyItemFixed(begin + (size_t)(V + 1 + i) * S, stage[hidden[i]], begin + (size_t)hidden[i] * S);
        struct Vec3 { char *b, *e, *c; } tmp = { begin, begin + (size_t)(V + 1) * S, cap };
        ToolkitLog("UtilMenu: rebuild view: visible=%d hidden=%d mask=0x%x", V, H, mask);
        ((PFN_UtilMenuView)g_fnUtilMenuView.origin)(self, ctx, &tmp);
        ToolkitLog("UtilMenu: rebuild origin returned");
        *(char **)(vec + 8) = begin + (size_t)(V + 1 + H) * S;
        g_traceDtor = 40;
        if (!g_loggedHidden) {
          g_loggedHidden = true;
          ToolkitLog("UtilMenu: hidden %d button(s)", H);
        }
        return;
      }
    }
  }
  ToolkitLog("UtilMenu: before inject");
  CaptureGraphicsFunctor(begin, end);
  InjectModButton((char *)vec);
  ToolkitLog("UtilMenu: after inject, calling origin");
  ((PFN_UtilMenuView)g_fnUtilMenuView.origin)(self, ctx, vec);
  ToolkitLog("UtilMenu: origin returned");
}

bool InstallUtilMenuHook() {
  g_hookUtilMenu = false;
  if (!HTSigScanFunc(&sig_UtilMenuView, &g_fnUtilMenuView) || !g_fnUtilMenuView.fn) {
    ToolkitLog("signature not found: UtilMenu::BuildView");
    return false;
  }
  g_fnUtilMenuView.detour = (void *)Hook_UtilMenuView;
  if (HTAsmHookCreate(g_hModule, &g_fnUtilMenuView) != HT_SUCCESS) {
    ToolkitLog("HTAsmHookCreate failed: UtilMenu::BuildView");
    return false;
  }
  if (HTAsmHookEnable(g_hModule, g_fnUtilMenuView.fn) != HT_SUCCESS) {
    ToolkitLog("HTAsmHookEnable failed: UtilMenu::BuildView");
    return false;
  }
  g_hookUtilMenu = true;
  ToolkitLog("hooked UtilMenu::BuildView at %p", g_fnUtilMenuView.fn);
  InstallLocalizeHook();
  InstallSetTextHook();
  InstallSetRowHook();
  InstallItemDtorHook();
  return true;
}

void RemoveUtilMenuHook() {
  if (g_hookUtilMenu && g_fnUtilMenuView.fn) HTAsmHookDisable(g_hModule, g_fnUtilMenuView.fn);
  if (g_hookLocalize && g_fnLocalizeKey.fn) HTAsmHookDisable(g_hModule, g_fnLocalizeKey.fn);
  if (g_hookSetText && g_fnSetText.fn) HTAsmHookDisable(g_hModule, g_fnSetText.fn);
  if (g_hookSetRow && g_fnSetRow.fn) HTAsmHookDisable(g_hModule, g_fnSetRow.fn);
  if (g_hookItemDtor && g_fnItemDtor.fn) HTAsmHookDisable(g_hModule, g_fnItemDtor.fn);
  g_hookSetText = false;
  g_hookSetRow = false;
  g_hookUtilMenu = false;
  g_hookLocalize = false;
  g_hookItemDtor = false;
}
