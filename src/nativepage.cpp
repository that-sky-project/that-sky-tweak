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
  alignas(32) unsigned char storage[0x12d0]{};
  unsigned char *builder = storage;
  Frame() = default;
  // Borrow the native menu's builder without allocating/submitting a new view.
  explicit Frame(void *external) : builder(static_cast<unsigned char *>(external)) {}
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
  void *nodeWithBase(uintptr_t factory, const char *name, void *base, Styles &styles,
                     const char *part = nullptr) {
    alignas(16) unsigned char init[0x50]{};
    id(name);
    if (part) game<void *(void *, const char *)>(0x18ce00)(init, part);
    return game<CreateNode>(factory)(builder, init, base, &styles);
  }
  void *node(uintptr_t factory, const char *name, uintptr_t prototype, uintptr_t style = 0) {
    Styles styles(style);
    void *base = prototype ? game<void *()>(prototype)() : nullptr;
    return nodeWithBase(factory, name, base, styles);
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
  bool buttonRow(const char *rootId, const char *label, uintptr_t icon = 0, float width = 0,
                 bool enabled = true) {
    int baseNodes = read<int>(builder, 0x12b8);
    int baseDepth = read<int>(builder, 0x12bc);
    id(rootId);
    Scope sc{};
    game<Scope *(Scope *, void *)>(0x18d420)(&sc, builder);
    const Text caption(label);
    alignas(16) unsigned char style[0x18]{};
    if (icon) game<void(void *, void *)>(0x1575b10)(reinterpret_cast<void *>(g_base + icon), style);
    using Fn_ButtonRow = void *(__fastcall)(Scope *, const Text *, void *, float,
                                            void *, void *, void *, void *);
    void *row = game<Fn_ButtonRow>(0x7b30b0)(&sc, &caption, style, 1.0f, nullptr, nullptr, nullptr, nullptr);
    bool clicked = false;
    if (row) {
      if (width > 0) {
        Points w{width}, h{46};
        game<Property>(0x18dd40)(row, &w);
        game<Property>(0x18e020)(row, &h);
      }
      Points mt{width > 0 ? 4.0f : 8.0f, 1}, mb{0.0f, 1};
      game<Property>(0x2a5bc0)(row, &mt); // MarginTop
      game<Property>(0x2a5900)(row, &mb); // MarginBottom
      if (!enabled) {
        const uint8_t disabled = 0;
        const float opacity = 0.48f;
        game<Property>(0x5f3da0)(row, &disabled);
        game<Property>(0x306120)(row, &opacity);
      }
      clicked = enabled && game<bool(void *, int)>(0x753cb0)(builder, 0);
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

bool BeginStack(void *builder, const char *id, float width, bool horizontal, int crossAlign) {
  Frame f(builder);
  auto *node = static_cast<unsigned char *>(f.node(horizontal ? 0x195850 : 0x1a5660, id, 0));
  if (!node) return false;
  // Set LayoutDir on a fresh unstyled node, not on the parent menu.
  if (horizontal && !read<void *>(node,0x28)) {
    node[0x108] = 1;
    node[0x34] |= 4;
  }
  Points w{width};
  game<Property>(0x18dd40)(node, &w);
  const uint8_t align = crossAlign ? 1 : 0;
  game<Property>(0x2f7970)(node, &align);
  return true;
}
bool BeginPanel(void *builder, const char *id, float right, float top, float width,
                float heightPercent) {
  Frame f(builder);
  // EmoteMenu (519cc7): use its common side-sheet prototype. It defines
  // BackgroundColor and BackgroundAlpha separately; override geometry only.
  auto *node = static_cast<unsigned char *>(f.node(0x2dc590, id, 0x2f6300));
  if (!node) return false;
  // PosType=1 selects absolute screen-anchored layout; Right/Top are points.
  reinterpret_cast<void *(__fastcall *)(void *)>(g_base + 0x2f5d90)(node);
  const Points r{right}, t{top}, w{width}, h{heightPercent, 8};
  game<Property>(0x300840)(node, &r);
  game<Property>(0x300b10)(node, &t);
  game<Property>(0x18dd40)(node, &w);
  game<Property>(0x18e020)(node, &h);
  const Points margin[4]{};
  game<Property>(0x2f6900)(node, margin);
  return true;
}
bool BeginAbsStack(void *builder, const char *id, float right, float top, float width,
                   bool horizontal, int crossAlign) {
  Frame f(builder);
  auto *node = static_cast<unsigned char *>(f.node(horizontal ? 0x195850 : 0x1a5660, id, 0));
  if (!node) return false;
  if (horizontal && !read<void *>(node,0x28)) {
    node[0x108] = 1;
    node[0x34] |= 4;
  }
  reinterpret_cast<void *(__fastcall *)(void *)>(g_base + 0x2f5d90)(node);
  const Points r{right}, t{top}, w{width};
  game<Property>(0x300840)(node, &r);
  game<Property>(0x300b10)(node, &t);
  game<Property>(0x18dd40)(node, &w);
  const uint8_t align = crossAlign ? 1 : 0;
  game<Property>(0x2f7970)(node, &align);
  return true;
}
bool BeginScroll(void *builder, const char *id, float height) {
  Frame f(builder);
  auto *node = f.node(0x2df8b0, id, 0x7a33a0);
  if (!node) return false;
  uint8_t justify = 1, crossAlign = 1, clip = 1;
  game<Property>(0x2f77b0)(node, &justify);
  game<Property>(0x2f7970)(node, &crossAlign);
  const Points bar{12.0f, 1};
  game<Property>(0x2cdfa0)(node, &bar);
  const uint64_t constraints[2] = {0x100000000ULL, 0};
  game<Property>(0x2cdaa0)(node, constraints);
  const Points w{100.0f, 8}, h{height, 1};
  game<Property>(0x18dd40)(node, &w);
  game<Property>(0x18e020)(node, &h);
  game<Property>(0x2faa70)(node, &clip);
  const Points pl{4.0f, 1}, pr{4.0f, 1}, pt{2.0f, 1}, pb{4.0f, 1};
  game<Property>(0x47c2c0)(node, &pl);
  game<Property>(0x364560)(node, &pr);
  game<Property>(0x364840)(node, &pt);
  game<Property>(0x47b070)(node, &pb);
  return true;
}
void EndStack(void *builder, const char *id) { Frame(builder).endContainer(id); }
bool Button(void *builder, const char *id, const char *label, uintptr_t icon, float width, bool enabled) {
  Frame f(builder);
  Scope outer{};
  f.scope(outer,id);
  const bool pressed = f.buttonRow("StarControl", label, icon, width, enabled);
  game<void(void *)>(0x190950)(&outer);
  return pressed;
}
namespace {
struct alignas(16) Color { float r, g, b, a; };
void absoluteBox(void *node, float right, float top, float width, float height) {
  game<void *(void *)>(0x2f5d90)(node);
  const Points r{right}, t{top}, w{width}, h{height};
  game<Property>(0x300840)(node, &r);
  game<Property>(0x300b10)(node, &t);
  game<Property>(0x18dd40)(node, &w);
  game<Property>(0x18e020)(node, &h);
}
void starIcon(Frame &f, uintptr_t icon, float right, float top, float size) {
  // FillGraphic is a 96-byte value. Use the game's initializer for UVs,
  // sampling and tint, then populate its 24-byte texture descriptor.
  alignas(16) unsigned char graphic[0x60]{};
  game<void *(void *)>(0x2f51f0)(graphic);
  game<void *(void *, void *)>(0x1575b10)(reinterpret_cast<void *>(g_base + icon), graphic + 8);
  if (auto *node = f.node(0x195850, "StarGlyph", 0)) {
    absoluteBox(node, right, top, size, size);
    game<Property>(0x18f2f0)(node, graphic);
    f.endContainer("StarGlyphEnd");
  }
}
} // namespace

bool FriendButton(void *builder, const char *id, const char *label, uintptr_t icon,
                  float width, bool selected) {
  // Use the native button + Bg parts directly. BuildSettingRow forces a
  // 100pt minimum width, Grow=1 and a centered icon/text group.
  Frame f(builder);
  Scope outer{};
  f.scope(outer, id);
  const bool tab = !label;
  constexpr float height = FriendRowPitch - 4;
  bool clicked = false;
  if (auto *button = f.node(0x1db930, "StarButton", 0x79f4d0)) {
    const Points w{width}, h{height}, mt{tab ? 0.f : 4.f}, zero{0};
    // Keep the outer hit box at the same height as its fixed-size surface.
    // Grow alone only fixes sparse lists; Shrink compresses crowded lists.
    const float fixed = 0;
    game<Property>(0x4f31c0)(button, &fixed); // Grow
    game<Property>(0x2fc060)(button, &fixed); // Shrink
    game<Property>(0x18dd40)(button, &w);
    game<Property>(0x18e020)(button, &h);
    game<Property>(0x2a5bc0)(button, &mt);
    game<Property>(0x2a5900)(button, &zero);
    clicked = game<bool(void *, void *)>(0x753cb0)(builder, nullptr);
    Styles styles;
    void *base = tab ? nullptr : game<void *(bool)>(0x79f650)(true);
    // The settings button's Bg animation assumes a skinned capsule. On a
    // flat tab it can turn the entire button white when the pointer leaves.
    if (auto *bg = f.nodeWithBase(0x195850, "StarSurface", base, styles, tab ? nullptr : "Bg")) {
      const Points padding[4]{};
      game<Property>(0x18ea30)(bg, padding);
      game<Property>(0x18dd40)(bg, &w);
      game<Property>(0x18e020)(bg, &h);
      if (tab) {
        const Color tint{1, 1, 0.95f, selected ? 0.13f : 0.f};
        game<Property>(0x18f860)(bg, &tint);
        if (selected) {
          if (auto *bar = f.node(0x195850, "StarUnderline", 0)) {
            absoluteBox(bar, 0, height - 2, width, 2);
            const Color line{1, 0.96f, 0.8f, 1};
            game<Property>(0x18f860)(bar, &line);
            f.endContainer("StarUnderlineEnd");
          }
        }
        starIcon(f, icon, (width - 28) / 2, (height - 28) / 2, 28);
      } else {
        // Same Outline widget as the settings button: force it for the
        // displayed friend; otherwise retain the game's hover/focus feedback.
        Scope outline{};
        f.scope(outline, "StarFocus");
        const Color ivory{1, 0.97f, 0.84f, 1};
        const uint32_t radius[3]{}; // absent: use capsule radius
        game<void(Scope *, bool, const Color *, int, const uint32_t *)>(0x7aad80)(
            &outline, selected, &ivory, 0, radius);
        if(icon)starIcon(f, icon, width - 40, (height - 26) / 2, 26);
        if (auto *name = f.node(0x2f02a0, "StarName", 0x304e60)) {
          const Text text(label);
          const uint8_t left = 0;
          const Points font{16};
          absoluteBox(name, 14, 11, width - 64, 24);
          game<Property>(0x1d9860)(name, &text);
          game<Property>(0x1d9b90)(name, &font);
          game<Property>(0x2fc300)(name, &left);
          game<Property>(0x1d9a10)(name, &ivory);
        }
      }
      f.endContainer("StarSurfaceEnd");
    }
    f.endContainer("StarButtonEnd");
  }
  game<void(void *)>(0x190950)(&outer);
  return clicked;
}
RowPress FriendRow(void *builder,const char *id,const char *name,float width,bool selected,
                   int index,uint8_t flags){
  Frame f(builder);
  Scope row{};
  f.scope(row,id);
  RowPress press=RowPress::None;
  if(auto *cell=f.node(0x1a5660,"FriendCell",0)){
    const Points w{width},h{FriendRowPitch};
    const float fixed=0;
    game<Property>(0x18dd40)(cell,&w);
    game<Property>(0x18e020)(cell,&h);
    game<Property>(0x4f31c0)(cell,&fixed);
    game<Property>(0x2fa220)(cell,&fixed);
    // Two siblings rather than a button inside a button. The star must not
    // consume a click on the nickname or inherit the nickname's action.
    const bool namePressed=FriendButton(builder,"FriendLabel",name,0,width,selected);
    Scope star{};
    f.scope(star,"FriendConstellationStar");
    // Star widget from UiConstellationMenu (5801a6), without edit/drag mode.
    using Star=void *(Scope *,bool,bool,int,Points,uint8_t,bool,bool);
    auto *glyph=game<Star>(0x57ea50)(&star,false,false,index,Points{36},flags,false,true);
    if(glyph){
      absoluteBox(glyph,width-45,9,36,36);
      if(!namePressed && game<bool(void *,void *)>(0x753cb0)(builder,nullptr))press=RowPress::Star;
    }
    if(namePressed)press=RowPress::Name;
    f.endContainer("FriendCellEnd");
  }
  game<void(void *)>(0x190950)(&row);
  return press;
}
bool EmoteTab(void *builder, const char *id, uintptr_t icon, float width, bool selected) {
  // Same widget and selected-state binding as EmoteMenu's tab callback
  // (52d7a0). Let Tgui own the highlight, icon tint and focus animation.
  Frame f(builder);
  alignas(16) unsigned char texture[24]{};
  game<void *(void *,void *)>(0x1575b10)(reinterpret_cast<void *>(g_base+icon),texture);
  Scope slot{};
  f.scope(slot,id);
  using Tab = void *(Scope *,bool,const void *,const void *,void *,bool,float,bool);
  auto *node=game<Tab>(0x469110)(&slot,selected,texture,texture,nullptr,false,0.f,false);
  if (!node) return false;
  const Points w{width}, h{width}, margins[4]{};
  game<Property>(0x18dd40)(node,&w);
  game<Property>(0x18e020)(node,&h);
  game<Property>(0x2dd470)(node,margins);
  return game<bool(void *,void *)>(0x753cb0)(builder,nullptr);
}
void TabStrip(void *builder, float width) {
  Frame f(builder);
  if (auto *rule=f.node(0x195850,"StarTabRule",0)) {
    absoluteBox(rule,0,49,width,1);
    const Color line{1,1,1,0.18f};
    game<Property>(0x18f860)(rule,&line);
    f.endContainer("StarTabRuleEnd");
  }
  // EmoteMenu's paired previous/next hints (46afed). The widget looks up
  // bindings 4/3, draws their keycaps and consumes the scope. Leave X clear.
  if(auto *strip=f.node(0x195850,"StarTabHints",0)){
    absoluteBox(strip,44,4,width-44,46);
    Scope hints{};
    f.scope(hints,"StarPageKeys");
    struct OptionalSize { Points value; uint8_t present; };
    const OptionalSize slot{{44},1};
    game<void *(Scope *,Points,int,const OptionalSize *)>(0x4695c0)(&hints,Points{46},0,&slot);
    f.endContainer("StarTabHintsEnd");
  }
}

bool PermanentButton(void *builder, float shiftLeft) {
  Frame f(builder);
  // Move the viewport wrapper so the native button, keycap and hit box
  // stay together. Keep the original viewport height and bottom margin.
  auto *viewport=f.node(0x195850,"StarSwitchViewport",0);
  if(!viewport)return false;
  game<void *(void *)>(0x2f5d90)(viewport);
  game<void *(void *)>(0x18ee90)(viewport);
  const Points vw{100,4},vh{100,5},right{shiftLeft};
  game<Property>(0x300840)(viewport,&right);
  game<Property>(0x18dd40)(viewport,&vw);
  game<Property>(0x18e020)(viewport,&vh);
  bool clicked=false;
  if(auto *center=f.node(0x195850,"StarSwitchCenter",0)){
    const Points full{100,8};
    game<Property>(0x18dd40)(center,&full);
    game<Property>(0x18e020)(center,&full);
    game<void *(void *)>(0x18ee90)(center);
    alignas(16) unsigned char texture[24]{};
    game<void *(void *,void *)>(0x1575b10)(reinterpret_cast<void *>(g_base+0x2696288),texture);
    Scope slot{};
    f.scope(slot,"StarPermanentDown");
    using Arrow=void *(Scope *,bool,const void *,float,uint8_t,int);
    if(auto *arrow=game<Arrow>(0x585e20)(&slot,false,texture,1.4f,3,0xd)){
      const uint8_t trigger=6;
      const Points bottom{10};
      game<Property>(0x300de0)(arrow,&trigger);
      game<Property>(0x364df0)(arrow,&bottom);
      clicked=game<bool(void *,void *)>(0x753cb0)(builder,nullptr);
    }
    f.endContainer("StarSwitchCenterEnd");
  }
  f.endContainer("StarSwitchViewportEnd");
  return clicked;
}

static bool FriendActionButton(void *builder,const char *id,const char *label,uintptr_t icon,bool enabled) {
  // f918b0 builds this same view from one native action row, then invokes
  // f93b40 (行/图标/文字样式). We pass the prompt only; no cost amount or
  // native action callback. Keep the native outer scope balance.
  struct alignas(16) ActionIcon {
    unsigned char texture[0x18]{};
    float scale=1.15f;
    float rotation=0.f;
  } graphic;
  struct alignas(16) ActionView {
    const Text *caption;       // +0x00
    const ActionIcon *icon;    // +0x08
    uint8_t enabled;           // +0x10
    uint8_t badge;             // +0x11
    uint8_t variant;           // +0x12
    uint8_t showLabel;         // +0x13
    uint8_t padding[0x3c];     // +0x14..+0x4f
    void *extra;               // +0x50
  };
  static_assert(offsetof(ActionView,extra)==0x50 && offsetof(ActionIcon,scale)==0x18);
  Frame f(builder);
  Scope slot{};
  f.scope(slot,id);
  const Text caption(label);
  game<void *(void *,void *)>(0x1575b10)(reinterpret_cast<void *>(g_base+icon),graphic.texture);
  const ActionView view{&caption,&graphic,uint8_t(enabled),0,0,0,{},nullptr};
  game<void *(void *,const ActionView *)>(0xf93b40)(builder,&view);
  const bool clicked=enabled && game<bool(void *,void *)>(0x753cb0)(builder,nullptr);
  game<void(void *)>(0x190950)(&slot);
  return clicked;
}

namespace {
struct ExtraAction {
  void *builder;
  const char *label;
  uintptr_t icon;
  bool enabled, clicked=false;
};
thread_local ExtraAction *firstAction=nullptr;
}

void BeforeFriendAction(void *builder){
  auto *action=firstAction;
  if(!action || action->builder!=builder)return;
  firstAction=nullptr;
  action->clicked=FriendActionButton(builder,"StarQuickAction",action->label,action->icon,action->enabled);
}

bool FriendActions(void *builder,void *content,const char *id,float right,float width,
                   const char *label,uintptr_t icon,bool enabled) {
  ExtraAction action{builder,label,icon,enabled};
  // The callback is borrowed from this frame's layout arguments. It produces
  // the native name/pencil, contextual buttons, management menu and date.
  // Keep its hit targets scoped to this friend across rapid switches.
  Frame f(builder);
  Scope outer{};
  f.scope(outer,id);
  if(BeginAbsStack(builder,"StarFriendTools",right,18,width)){
    if(BeginScroll(builder,"StarFriendToolsScroll",582)){
      if(auto *column=f.node(0x1a5660,"StarFriendToolsContent",0)){
        const Points full{100,8};
        const float noShrink=0;
        game<Property>(0x18dd40)(column,&full);
        game<Property>(0x2fa220)(column,&noShrink);
        // The original builds the name first, then calls the row dispatcher
        // for Join. Insert once, inside that same native column and scroll.
        auto *previous=firstAction;
        firstAction=&action;
        game<void(void *,void *)>(0x5c5720)(content,builder);
        firstAction=previous;
        f.endContainer("StarFriendToolsContentEnd");
      }
      f.endContainer("StarFriendToolsScrollEnd");
    }
    f.endContainer("StarFriendToolsEnd");
  }
  game<void(void *)>(0x190950)(&outer);
  return action.clicked;
}

bool SearchField(void *builder,const char *hint,uintptr_t icon,float width,std::string &query){
  Frame f(builder);
  Scope field{};
  f.scope(field,"StarNativeSearch");
  const Text prompt(hint);
  // TextEdit positions the complete pen badge in its native icon slot.
  alignas(16) unsigned char texture[24]{};
  game<void *(void *,void *)>(0x1575b10)(reinterpret_cast<void *>(g_base+icon),texture);
  // Native TextEdit owns focus, caret, composition and its backing string.
  // Just like the nickname field, the widget consumes its input scope.
  using Edit = void *(Scope *,uint32_t,uint32_t,void *,const Text *,const Text *,bool,bool,const void *);
  void *box=game<Edit>(0x7b3160)(&field,256,64,nullptr,&prompt,&prompt,false,false,texture);
  if(!box)return false;
  const Points w{width},h{46},mt{4},mb{0};
  game<Property>(0x18dd40)(box,&w);
  game<Property>(0x18e020)(box,&h);
  game<Property>(0x2a5bc0)(box,&mt);
  game<Property>(0x2a5900)(box,&mb);
  const bool editing=!game<bool(void *,void *)>(0x755cf0)(builder,nullptr);
  const auto *value=game<const char *(void *,void *)>(0x755a80)(builder,nullptr);
  if(value){
    const auto len=read<size_t>(value,0x10), cap=read<size_t>(value,0x18);
    if(len<=cap && len<=256){
      const char *data=cap<16?value:read<const char *>(value,0);
      if(data && (!len || MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,data,int(len),nullptr,0)))
        query.assign(data,len);
    }
  }
  return editing;
}
void Caption(void *builder, const char *id, const char *label) {
  Frame f(builder);
  if (auto node=f.node(0x2f02a0,id,0x304e60)) {
    const Text text(label);
    game<Property>(0x1d9860)(node,&text);
  }
}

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
    const bool stars = f.toggle("ToolkitBetterFriendConstellation",
                                english ? "Better Friend Constellation" : "更好的好友星盘",
                                g_opts.betterFriendConstellation);
    if (stars != g_opts.betterFriendConstellation) {
      g_opts.betterFriendConstellation = stars;
      SaveOptions();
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
