// Native Sky PC 0.35.6.433304 only. Called on UtilMenu's UI thread, never
// from the renderer. All pointers into the Tgui command arena are frame-local.
#include "toolkit.h"
#include "nativepage.h"
#include <cstddef>
#include <cstdio>
#include <windows.h>

namespace native {
namespace {
template<class Signature> auto game(uintptr_t rva) {
  return reinterpret_cast<Signature *>(g_base + rva);
}

template<class T> T read(const void *object, size_t offset) {
  T value;
  std::memcpy(&value, static_cast<const unsigned char *>(object) + offset, sizeof value);
  return value;
}

struct Arena {
  void *owner = nullptr;
  void *memory = nullptr;
  uint32_t bytes = 0x400000;
  uint32_t flags = 1;
  uint32_t thread = 0;
};
static_assert(offsetof(Arena, memory) == 8 && offsetof(Arena, thread) == 0x18);

struct Styles {
  void *items[8]{};
  uint32_t count = 0;
  explicit Styles(uintptr_t factory = 0) {
    if (factory) {
      items[0] = game<void *()>(factory)();
      count = items[0] ? 1 : 0;
    }
  }
};
static_assert(sizeof(Styles) == 0x48);
struct Points { float value; uint32_t unit = 1; };
struct Scope { void *builder; unsigned char data[16]; };
using CreateNode = void *(void *, void *, void *, Styles *);
using Property = void *(void *, const void *);

struct Frame {
  alignas(16) Arena arena{};
  alignas(16) unsigned char commands[0x20]{};
  alignas(32) unsigned char builder[0x12d0]{};
  char pfx[8]{};

  bool begin(void *menu, const char *viewName, const char *prefix) {
    std::strncpy(pfx, prefix, sizeof(pfx) - 1);
    pfx[sizeof(pfx) - 1] = 0;
    arena.thread = game<uint32_t()>(0x0f3270)();
    arena.memory = game<void *(uint32_t, uint32_t, Arena *)>(0x0b8990)(arena.bytes, 1, &arena);
    if (!arena.memory) return false;
    game<void *(void *, void *, uint32_t)>(0x18cd20)(commands, arena.memory, arena.bytes);
    game<void *(void *, void *, const char *, ...)>(0x751ef0)(builder, commands, viewName);
    auto *root = read<unsigned char *>(builder, 0x12b0);
    // Only set properties on the fresh, unstyled root (no transition object).
    if (!root || read<void *>(root, 0x28) || !balanced()) return false;
    std::memcpy(root + 0x450, &menu, sizeof menu); // UserContext
    const int zOrder = 10;
    std::memcpy(root + 0x458, &zOrder, sizeof zOrder);
    root[0x448] = 2; // DisplayGroups
    root[0x460] = 1; // HideOtherUi
    root[0x4a9] = 0; // ShowCursor (same setting as UtilMenu)
    root[0x510] = 1; // UseAdaptivePointScale
    root[0x3c] |= 0x70;
    root[0x3d] |= 0x89;
    return true;
  }
  ~Frame() {
    if (!arena.memory) return;
    game<void(void *)>(0x7525b0)(builder); // destroy commands before releasing their storage
    game<void(Arena *)>(0x044a10)(&arena);
  }
  bool balanced() const {
    return read<int>(builder, 0x12b8) == 1 && read<int>(builder, 0x12bc) == 0;
  }
  void id(const char *name) {
    std::memcpy(builder + 0x11f8, &name, sizeof name);
    builder[0x1290] = 1;
  }
  // Tgui's compound widgets consume the scope, including its pop (0x190950).
  void scope(Scope &out, const char *name) {
    id(name);
    game<Scope *(Scope *, void *)>(0x18d420)(&out, builder);
  }
  void endContainer(const char *name) {
    id(name);
    game<void(void *)>(0x18db50)(builder);
  }
  void *node(uintptr_t factory, const char *name, uintptr_t prototype, uintptr_t style = 0) {
    alignas(16) unsigned char init[0x50]{};
    Styles styles(style);
    id(name);
    void *base = prototype ? game<void *()>(prototype)() : nullptr;
    return game<CreateNode>(factory)(builder, init, base, &styles);
  }
  bool closeButton(const char *name) {
    // Native settings close widget: the first argument captures a bool by reference.
    uint8_t clicked = 0;
    uint8_t *target = &clicked;
    Scope button{};
    scope(button, name);
    constexpr uint64_t right15 = 0x141700000ULL, top10 = 0x141200000ULL;
    game<void(uint8_t **, Scope *, uint64_t, uint64_t)>(0x9d29e0)(&target, &button, right15, top10);
    return clicked != 0;
  }
  bool toggle(const char *name, const char *label, bool current) {
    Styles text(0x79f0e0), track(0x79e410), slider(0x79e350), row(0x79e7f0);
    const Text caption(label);
    Scope widget{};
    scope(widget, name);
    // Bit 8 supplies an explicit current value; the low bit is the checked state.
    // The engine handles clicks and returns a typed result. Do not write through it.
    using Row = void *(Scope *, const Text *, int, Styles *, Styles *, Styles *, Styles *);
    const void *result = game<Row>(0x7b15a0)(&widget, &caption, 0x100 | int(current),
                                           &row, &slider, &track, &text);
    if (!result || read<int>(result, 8) != 2) return current;
    return read<uint8_t>(result, 12) != 0;
  }
  // Native "navigation button row" (same widget as Graphics > experimental
  // features entry): label + chevron/background, clickable area. Returns true
  // when the row was clicked this frame.
  bool buttonRow(const char *rootId, const char *label) {
    int baseNodes = read<int>(builder, 0x12b8);
    int baseDepth = read<int>(builder, 0x12bc);
    id(rootId);
    Scope sc{};
    game<Scope *(Scope *, void *)>(0x18d420)(&sc, builder);
    const Text caption(label);
    unsigned char style[0x18]{};
    using Fn_ButtonRow = void *(__fastcall)(Scope *, const Text *, void *, float,
                                            void *, void *, void *, void *);
    void *row = game<Fn_ButtonRow>(0x7b30b0)(&sc, &caption, style, 1.0f, nullptr, nullptr, nullptr, nullptr);
    bool clicked = false;
    if (row) {
      Points mt{8.0f, 1}, mb{0.0f, 1};
      game<Property>(0x2a5bc0)(row, &mt); // MarginTop
      game<Property>(0x2a5900)(row, &mb); // MarginBottom
      clicked = game<bool(void *, int)>(0x753cb0)(builder, 0) != 0;
    }
    // The row widget leaves three container nodes on the node stack and one
    // path entry; restore the builder to its previous state.
    while (read<int>(builder, 0x12b8) > baseNodes) game<void(void *)>(0x18db50)(builder);
    while (read<int>(builder, 0x12bc) > baseDepth) {
      unsigned char sc2[0x20] = {};
      void *bptr = builder;
      std::memcpy(sc2, &bptr, sizeof bptr);
      game<void(void *)>(0x190950)(sc2);
    }
    return clicked;
  }
  // Scrollable vertical list container (same construction as the Graphics
  // page's scrollable content and the experimental-features panel).
  void *scrollBegin(const char *name, float height) {
    void *node = this->node(0x2df8b0, name, 0x7a33a0);
    if (!node) return nullptr;
    uint8_t justify = 1, crossAlign = 1, clip = 1;
    game<Property>(0x2f77b0)(node, &justify);    // JustifyItems
    game<Property>(0x2f7970)(node, &crossAlign); // CrossAlignItems
    Points bar{12.0f, 1};
    game<Property>(0x2cdfa0)(node, &bar);        // VerticalScrollbarRight
    uint64_t constraints[2] = {0x100000000ULL, 0};
    game<Property>(0x2cdaa0)(node, constraints); // ScrollConstraints
    Points w{100.0f, 8};                         // percent
    game<Property>(0x18dd40)(node, &w);          // Width
    Points h{height, 1};                         // points
    game<Property>(0x18e020)(node, &h);          // Height
    game<Property>(0x2faa70)(node, &clip);       // ClipChildren
    Points pl{12.0f, 1}, pr{16.0f, 1}, pt{4.0f, 1}, pb{16.0f, 1};
    game<Property>(0x47c2c0)(node, &pl);         // PaddingLeft
    game<Property>(0x364560)(node, &pr);         // PaddingRight
    game<Property>(0x364840)(node, &pt);         // PaddingTop
    game<Property>(0x47b070)(node, &pb);         // PaddingBottom
    return node;
  }
};

// Edge-triggered keyboard fallback if native navigation focus is unavailable.
// Don't interpret a held key on entry or an Esc in another app as a new press.
bool escapePressed(bool firstFrame) {
  static bool held = false;
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  const bool down = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
  const bool pressed = !firstFrame && !held && down && pid == GetCurrentProcessId();
  held = down;
  return pressed;
}
} // namespace

Result BuildPage(void *menu, bool firstFrame) {
  const int page = g_nativeModSubPage;
  Frame f{};
  // Each page is its own Tgui view (separate view name), so the engine treats
  // the sub-page as a new page rather than relaying out the main menu view.
  if (!f.begin(menu, page == 1 ? "SkyToolkitHideButtons" : "SkyToolkitSettings",
               page == 1 ? "HB" : "SF")) return Result::Failed;
  char nBackdrop[32], nPanel[32], nColumn[32], nTitle[32], nClose[32], nScroll[32], nScrollEnd[32];
  snprintf(nBackdrop, sizeof(nBackdrop), "%sBackdrop", f.pfx);
  snprintf(nPanel, sizeof(nPanel), "%sPanel", f.pfx);
  snprintf(nColumn, sizeof(nColumn), "%sColumn", f.pfx);
  snprintf(nTitle, sizeof(nTitle), "%sTitle", f.pfx);
  snprintf(nClose, sizeof(nClose), "%sClose", f.pfx);
  snprintf(nScroll, sizeof(nScroll), "%sScroll", f.pfx);
  snprintf(nScrollEnd, sizeof(nScrollEnd), "%sScrollEnd", f.pfx);
  // Same modal backdrop and panel as PlayStationSettings. Backdrop is a leaf;
  // only the panel and content column push onto the builder's container stack.
  const void *background = f.node(0x2df730, nBackdrop, 0x7a2450);
  if (!background) return Result::Failed;
  const bool outside = read<int>(background, 8) == 1 && read<int>(background, 12) != 0;
  void *panel = f.node(0x9f17c0, nPanel, 0x7a6880, 0x799db0);
  if (!panel) return Result::Failed;
  const Points margins[4] = {{0,0},{0,0},{0,0},{0,0}};
  const Points padding{30}, width{450}, gap{15};
  game<Property>(0x2f6900)(panel, margins);
  game<Property>(0x563510)(panel, &padding);
  game<void *(void *)>(0x3255b0)(panel);
  const bool clicked = f.closeButton(nClose);

  void *column = f.node(0x1a5660, nColumn, 0);
  if (!column) return Result::Failed;
  const uint8_t justify = 5, crossAlign = 1;
  game<Property>(0x2f77b0)(column, &justify);
  game<Property>(0x2f7970)(column, &crossAlign);
  const Points zero[4]{};
  game<Property>(0x195bd0)(column, zero);
  game<Property>(0x18dd40)(column, &width);
  const bool english = g_opts.language == 1;
  void *title = f.node(0x2f02a0, nTitle, 0x304e60);
  if (!title) return Result::Failed;
  const Text caption(page == 1 ? (english ? "Hide Settings Buttons" : "精简设置页按钮")
                               : (english ? "Tweak Settings" : "Tweak设置"));
  game<Property>(0x1d9860)(title, &caption);
  game<Property>(0x26f620)(title, &gap);

  bool language = english;
  if (page == 1) {
    void *scroll = f.scrollBegin(nScroll, 430.0f);
    if (!scroll) return Result::Failed;
    const int count = NativeHiddenButtonCount();
    for (int i = 0; i < count; i++) {
      char elemId[32];
      snprintf(elemId, sizeof(elemId), "5A7C1E2D3B4F7%03X", 0x100 + i);
      const bool hidden = (g_opts.hiddenButtons & (1u << i)) != 0;
      const bool nowHidden = f.toggle(elemId, NativeHiddenButtonLabel(i), hidden);
      if (nowHidden != hidden) {
        if (nowHidden) g_opts.hiddenButtons |= (1u << i);
        else g_opts.hiddenButtons &= ~(1u << i);
        SaveOptions();
        ToolkitLog("SkyToolkitSettings: button[%d] hidden=%d mask=0x%x", i, nowHidden, g_opts.hiddenButtons);
      }
    }
    f.endContainer(nScrollEnd);
  } else {
    const bool autoSkip = f.toggle("ToolkitAutoSkipPlus",
                                   english ? "Auto Skip Cutscenes Plus" : "自动跳过动画 Plus",
                                   g_opts.autoSkipPlus);
    if (autoSkip != g_opts.autoSkipPlus) {
      g_opts.autoSkipPlus = autoSkip;
      SaveOptions();
      ToolkitLog("SkyToolkitSettings: autoSkipPlus=%d", autoSkip);
    }
    const bool noFade = f.toggle("ToolkitDisableLevelFade",
                                 english ? "Disable Level Fade" : "关闭换图黑屏/白屏动画",
                                 g_opts.disableLevelFade);
    if (noFade != g_opts.disableLevelFade) {
      g_opts.disableLevelFade = noFade;
      SaveOptions();
      ToolkitLog("SkyToolkitSettings: disableLevelFade=%d", noFade);
    }
    const bool allButtons = f.toggle("ToolkitAlwaysShowAllButtons",
                                     english ? "Always Show All Buttons" : "始终完整显示所有按钮",
                                     g_opts.alwaysShowAllButtons);
    if (allButtons != g_opts.alwaysShowAllButtons) {
      g_opts.alwaysShowAllButtons = allButtons;
      SaveOptions();
      ToolkitLog("SkyToolkitSettings: alwaysShowAllButtons=%d", allButtons);
    }
    const bool carryLeg = f.toggle("ToolkitAllowCarryLegStretch",
                                   english ? "Carry Step (Test Only: Twitching)" : "背背/公主抱时允许拉腿（仅测试，会抽搐）",
                                   g_opts.allowCarryLegStretch);
    if (carryLeg != g_opts.allowCarryLegStretch) {
      g_opts.allowCarryLegStretch = carryLeg;
      SaveOptions();
      ToolkitLog("SkyToolkitSettings: allowCarryLegStretch=%d", carryLeg);
    }
    language = f.toggle("ToolkitEnglish", english ? "Use English / 使用英文" : "使用英文 / English", english);
    const bool openClicked = f.buttonRow("5A7C1E2D3B4F69A1",
                                         english ? "Hide Settings Buttons" : "精简设置页按钮");
    if (openClicked) {
      g_nativeModSubPage = 1;
      ToolkitLog("ModSettings: open hide-buttons sub-page");
    }
  }
  f.endContainer("ToolkitColumnEnd");
  f.endContainer("ToolkitPanelEnd");
  if (!f.balanced()) return Result::Failed;

  // This also registers the view for navigation on the next frame.
  f.id("ToolkitBack");
  const bool back = game<bool(void *, uint8_t)>(0x7556f0)(f.builder, 1);
  const bool esc = escapePressed(firstFrame);
  const bool closeRequested = esc || back || clicked || outside;
  static bool closeSignaled = false;
  static bool suppressClose = false;
  if (page == 1) {
    // On the hide-buttons sub-page, Back/Esc/close returns to the mod main page.
    if (closeRequested && !suppressClose) {
      g_nativeModSubPage = 0;
      suppressClose = true;
      ToolkitLog("SkyToolkitSettings: sub-page back to main (nav=%d esc=%d close=%d outside=%d)", back, esc, clicked, outside);
    }
    if (!closeRequested) suppressClose = false;
  } else {
    if (closeRequested && !suppressClose && !closeSignaled) {
      closeSignaled = true;
      // Same "back/close" event native settings pages raise in their own
      // BuildPage when Back/Esc is pressed. The UI manager closes the page and
      // returns to the system menu; it does not open the GraphicsSettings view.
      game<void(void *)>(0x1283eb0)(menu);
    }
    if (!closeRequested) { closeSignaled = false; suppressClose = false; }
  }
  void *barn = game<void *()>(0x74ae80)();
  if (!barn) return Result::Failed;
  game<void(void *, void *)>(0x75be60)(barn, f.builder);
  if (firstFrame) ToolkitLog("SkyToolkitSettings: submitted page %d", page);
  if (page == 0 && closeRequested && !suppressClose) {
    ToolkitLog("SkyToolkitSettings: close requested (nav=%d esc=%d close=%d outside=%d)", back, esc, clicked, outside);
    return Result::Stay;
  }
  if (page == 0 && language != english) {
    g_opts.language = int(language);
    SaveOptions();
    ToolkitLog("SkyToolkitSettings: English=%d", language);
  }
  return Result::Stay;
}
} // namespace native
