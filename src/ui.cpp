// sky-toolkit: native-style ImGui overlay.
//  - a "Mod Settings" pill button drawn on top of the native settings page
//  - the mod settings page itself, styled after Sky's settings UI
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <unordered_map>
#include "imgui.h"
#include "toolkit.h"
#include "htmodloader/htmod.h"
#include "htmodloader/htmodloader.h"

ToolkitOptions g_opts = { true, true, 0.94f, 0, 0, false, false, false, false, false };

static bool g_modSettingsOpen = false;
static int g_activeTab = 0;
static bool g_showDebug = false;

// ---------------------------------------------------------------------------
// Palette (approximates Sky's settings UI: dark translucent panel, warm white
// text, warm gold accent).
// ---------------------------------------------------------------------------
static const ImU32 ColPanel      = IM_COL32(24, 28, 38, 242);
static const ImU32 ColPanel2     = IM_COL32(32, 37, 50, 245);
static const ImU32 ColRow        = IM_COL32(255, 255, 255, 12);
static const ImU32 ColRowHover   = IM_COL32(255, 255, 255, 22);
static const ImU32 ColText       = IM_COL32(245, 240, 228, 255);
static const ImU32 ColTextDim    = IM_COL32(245, 240, 228, 150);
static const ImU32 ColAccent     = IM_COL32(255, 219, 153, 255);
static const ImU32 ColAccentFill = IM_COL32(255, 219, 153, 46);
static const ImU32 ColBorder     = IM_COL32(245, 240, 228, 46);
static const ImU32 ColShadow     = IM_COL32(0, 0, 0, 110);
static const ImU32 ColTrack      = IM_COL32(255, 255, 255, 34);
static const ImU32 ColTrackOn    = IM_COL32(255, 219, 153, 210);

static bool IsZh() { return g_opts.language == 0; }
static const char *T(const char *zh, const char *en) { return IsZh() ? zh : en; }

static float UiScale() {
  ImGuiIO &io = ImGui::GetIO();
  float s = io.DisplaySize.y / 1080.0f;
  if (s < 0.75f) s = 0.75f;
  if (s > 2.5f) s = 2.5f;
  return s;
}

// ---------------------------------------------------------------------------
// Options persistence
// ---------------------------------------------------------------------------
void LoadOptions() {
  double opacity = g_opts.panelOpacity;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:opacity", HTOptionType_Double, &opacity, NULL) == HT_SUCCESS)
    g_opts.panelOpacity = (float)opacity;
  if (g_opts.panelOpacity < 0.5f) g_opts.panelOpacity = 0.5f;
  if (g_opts.panelOpacity > 1.0f) g_opts.panelOpacity = 1.0f;

  // The native system-menu button is always injected now; ignore any previously
  // saved "hidden" value so the user can never lock themselves out.
  g_opts.showSettingsButton = true;
  bool b = g_opts.enableHotkey;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:hotkey", HTOptionType_Bool, &b, NULL) == HT_SUCCESS)
    g_opts.enableHotkey = b;

  double lang = g_opts.language;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:language", HTOptionType_Double, &lang, NULL) == HT_SUCCESS)
    g_opts.language = (int)lang;
  if (g_opts.language != 0 && g_opts.language != 1) g_opts.language = 0;

  double hidden = (double)g_opts.hiddenButtons;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:hiddenButtons", HTOptionType_Double, &hidden, NULL) == HT_SUCCESS)
    g_opts.hiddenButtons = (unsigned int)hidden & 0x1fffu;

  bool autoSkip = g_opts.autoSkipPlus;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:autoSkipPlus", HTOptionType_Bool, &autoSkip, NULL) == HT_SUCCESS)
    g_opts.autoSkipPlus = autoSkip;

  bool noFade = g_opts.disableLevelFade;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:disableLevelFade", HTOptionType_Bool, &noFade, NULL) == HT_SUCCESS)
    g_opts.disableLevelFade = noFade;

  bool allButtons = g_opts.alwaysShowAllButtons;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:alwaysShowAllButtons", HTOptionType_Bool, &allButtons, NULL) == HT_SUCCESS)
    g_opts.alwaysShowAllButtons = allButtons;

  bool carryLeg = g_opts.allowCarryLegStretch;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:allowCarryLegStretch", HTOptionType_Bool, &carryLeg, NULL) == HT_SUCCESS)
    g_opts.allowCarryLegStretch = carryLeg;

  bool stars = false;
  if (HTOptionGetCustom(g_hModule, "sky-toolkit:betterFriendConstellation", HTOptionType_Bool, &stars, NULL) == HT_SUCCESS)
    g_opts.betterFriendConstellation = stars;
}

void SaveOptions() {
  double opacity = g_opts.panelOpacity;
  HTOptionSetCustom(g_hModule, "sky-toolkit:opacity", HTOptionType_Double, &opacity);
  HTOptionSetCustom(g_hModule, "sky-toolkit:showButton", HTOptionType_Bool, &g_opts.showSettingsButton);
  HTOptionSetCustom(g_hModule, "sky-toolkit:hotkey", HTOptionType_Bool, &g_opts.enableHotkey);
  double lang = g_opts.language;
  HTOptionSetCustom(g_hModule, "sky-toolkit:language", HTOptionType_Double, &lang);
  double hidden = (double)g_opts.hiddenButtons;
  HTOptionSetCustom(g_hModule, "sky-toolkit:hiddenButtons", HTOptionType_Double, &hidden);
  HTOptionSetCustom(g_hModule, "sky-toolkit:autoSkipPlus", HTOptionType_Bool, &g_opts.autoSkipPlus);
  HTOptionSetCustom(g_hModule, "sky-toolkit:disableLevelFade", HTOptionType_Bool, &g_opts.disableLevelFade);
  HTOptionSetCustom(g_hModule, "sky-toolkit:alwaysShowAllButtons", HTOptionType_Bool, &g_opts.alwaysShowAllButtons);
  HTOptionSetCustom(g_hModule, "sky-toolkit:allowCarryLegStretch", HTOptionType_Bool, &g_opts.allowCarryLegStretch);
  HTOptionSetCustom(g_hModule, "sky-toolkit:betterFriendConstellation", HTOptionType_Bool, &g_opts.betterFriendConstellation);
}

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------
static void DrawText(ImDrawList *dl, ImVec2 pos, ImU32 col, const char *text, float size = 0.0f) {
  ImFont *font = ImGui::GetFont();
  float fs = size > 0 ? size : ImGui::GetFontSize();
  dl->AddText(font, fs, pos, col, text);
}

static ImVec2 MeasureText(const char *text, float size = 0.0f) {
  ImFont *font = ImGui::GetFont();
  float fs = size > 0 ? size : ImGui::GetFontSize();
  return font->CalcTextSizeA(fs, FLT_MAX, 0.0f, text);
}

static void DrawGear(ImDrawList *dl, ImVec2 c, float r, ImU32 col) {
  dl->AddCircleFilled(c, r * 0.42f, col, 16);
  dl->AddCircle(c, r * 0.62f, col, 20, r * 0.20f);
  for (int i = 0; i < 8; i++) {
    float a = (float)i * (2.0f * 3.14159265f / 8.0f);
    ImVec2 p0(c.x + cosf(a) * r * 0.68f, c.y + sinf(a) * r * 0.68f);
    ImVec2 p1(c.x + cosf(a) * r * 1.0f, c.y + sinf(a) * r * 1.0f);
    dl->AddLine(p0, p1, col, r * 0.26f);
  }
}

static bool PillButton(const char *id, ImVec2 pos, ImVec2 size, const char *label, float scale, bool accent) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  ImGui::SetCursorScreenPos(pos);
  bool clicked = ImGui::InvisibleButton(id, size);
  bool hovered = ImGui::IsItemHovered();
  bool held = ImGui::IsItemActive();
  float rounding = size.y * 0.5f;
  ImU32 fill = accent ? (hovered ? IM_COL32(255, 228, 178, 255) : IM_COL32(255, 219, 153, 235))
                      : (hovered ? IM_COL32(58, 66, 86, 250) : IM_COL32(44, 50, 66, 245));
  if (held) fill = accent ? IM_COL32(240, 205, 140, 255) : IM_COL32(36, 41, 54, 250);
  ImU32 border = accent ? IM_COL32(255, 240, 205, 120) : (hovered ? IM_COL32(245, 240, 228, 90) : ColBorder);
  dl->AddRectFilled(ImVec2(pos.x, pos.y + 2 * scale), ImVec2(pos.x + size.x, pos.y + size.y + 2 * scale), ColShadow, rounding);
  dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), fill, rounding);
  dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), border, rounding, 0, 1.5f * scale);
  ImU32 tc = accent ? IM_COL32(28, 30, 38, 255) : ColText;
  ImVec2 ts = MeasureText(label);
  DrawText(dl, ImVec2(pos.x + (size.x - ts.x) * 0.5f, pos.y + (size.y - ts.y) * 0.5f), tc, label);
  return clicked;
}

static bool ToggleSwitch(const char *id, bool *v, float scale) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  ImVec2 sz(48 * scale, 26 * scale);
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton(id, sz);
  bool changed = false;
  if (ImGui::IsItemClicked()) { *v = !*v; changed = true; }
  bool hovered = ImGui::IsItemHovered();
  float r = sz.y * 0.5f;
  ImU32 bg = *v ? ColTrackOn : (hovered ? IM_COL32(255, 255, 255, 52) : ColTrack);
  dl->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), bg, r);
  float kx = *v ? (pos.x + sz.x - r) : (pos.x + r);
  dl->AddCircleFilled(ImVec2(kx, pos.y + r), r - 3 * scale, IM_COL32(250, 247, 240, 255), 24);
  return changed;
}

static bool SliderFloatRow(const char *id, float *v, float vmin, float vmax, float scale, float width) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImVec2 sz(width, 28 * scale);
  ImGui::InvisibleButton(id, sz);
  bool changed = false;
  if (ImGui::IsItemActive()) {
    float t = (ImGui::GetIO().MousePos.x - pos.x) / width;
    t = Clamp01(t);
    float nv = vmin + t * (vmax - vmin);
    if (nv != *v) { *v = nv; changed = true; }
  }
  float cy = pos.y + sz.y * 0.5f;
  float x0 = pos.x, x1 = pos.x + width;
  dl->AddRectFilled(ImVec2(x0, cy - 3 * scale), ImVec2(x1, cy + 3 * scale), ColTrack, 3 * scale);
  float t = (*v - vmin) / (vmax - vmin);
  t = Clamp01(t);
  float kx = x0 + t * width;
  dl->AddRectFilled(ImVec2(x0, cy - 3 * scale), ImVec2(kx, cy + 3 * scale), ColTrackOn, 3 * scale);
  bool hovered = ImGui::IsItemHovered() || ImGui::IsItemActive();
  dl->AddCircleFilled(ImVec2(kx, cy), (hovered ? 10 : 8.5f) * scale, IM_COL32(250, 247, 240, 255), 24);
  dl->AddCircle(ImVec2(kx, cy), (hovered ? 10 : 8.5f) * scale, IM_COL32(255, 219, 153, 200), 24, 1.5f * scale);
  return changed;
}

static void SectionHeader(const char *title, float scale) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  ImVec2 pos = ImGui::GetCursorScreenPos();
  DrawText(dl, pos, ColAccent, title, ImGui::GetFontSize() * 0.92f);
  ImGui::Dummy(ImVec2(10, 22 * scale));
}

static void RowBackground(float height, float scale, bool *outHovered) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImVec2 avail = ImGui::GetContentRegionAvail();
  ImVec2 sz(avail.x, height);
  ImGui::SetCursorScreenPos(pos);
  ImGui::InvisibleButton("##row", sz);
  bool hov = ImGui::IsItemHovered();
  if (outHovered) *outHovered = hov;
  dl->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), hov ? ColRowHover : ColRow, 10 * scale);
  ImGui::SetCursorScreenPos(ImVec2(pos.x + 16 * scale, pos.y + 12 * scale));
}

// ---------------------------------------------------------------------------
// The button drawn on the native settings page
// ---------------------------------------------------------------------------
void RenderModSettingsButton(float dt) {
  (void)dt;
  ImGuiIO &io = ImGui::GetIO();
  float s = UiScale();
  ImVec2 btnSize(236 * s, 52 * s);
  ImVec2 pos(44 * s, io.DisplaySize.y - 44 * s - btnSize.y);

  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(io.DisplaySize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
  if (ImGui::Begin("##sky_toolkit_button_layer", nullptr,
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
      ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(pos);
    bool clicked = ImGui::InvisibleButton("##sky_toolkit_open", btnSize);
    bool hovered = ImGui::IsItemHovered();
    float rounding = btnSize.y * 0.5f;
    dl->AddRectFilled(ImVec2(pos.x, pos.y + 3 * s), ImVec2(pos.x + btnSize.x, pos.y + btnSize.y + 3 * s), ColShadow, rounding);
    ImU32 fill = hovered ? IM_COL32(52, 60, 80, 250) : IM_COL32(30, 35, 48, 240);
    dl->AddRectFilled(pos, ImVec2(pos.x + btnSize.x, pos.y + btnSize.y), fill, rounding);
    dl->AddRect(pos, ImVec2(pos.x + btnSize.x, pos.y + btnSize.y),
      hovered ? IM_COL32(255, 219, 153, 200) : IM_COL32(245, 240, 228, 70), rounding, 0, 1.5f * s);
    DrawGear(dl, ImVec2(pos.x + 32 * s, pos.y + btnSize.y * 0.5f), 11 * s, ColAccent);
    const char *label = T("模组设置", "Mod Settings");
    ImVec2 ts = MeasureText(label);
    DrawText(dl, ImVec2(pos.x + 58 * s, pos.y + (btnSize.y - ts.y) * 0.5f), ColText, label);
    if (clicked) {
      g_modSettingsOpen = true;
      g_activeTab = 0;
    }
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------------------
// The mod settings page
// ---------------------------------------------------------------------------
static bool TabButton(const char *id, const char *label, bool selected, float scale, float width) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  ImVec2 pos = ImGui::GetCursorScreenPos();
  ImVec2 sz(width, 44 * scale);
  ImGui::InvisibleButton(id, sz);
  bool hovered = ImGui::IsItemHovered();
  bool clicked = ImGui::IsItemClicked();
  if (selected) {
    dl->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), ColAccentFill, 10 * scale);
    dl->AddRectFilled(ImVec2(pos.x, pos.y + 8 * scale), ImVec2(pos.x + 4 * scale, pos.y + sz.y - 8 * scale), ColAccent, 2 * scale);
  } else if (hovered) {
    dl->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), ColRowHover, 10 * scale);
  }
  ImVec2 ts = MeasureText(label);
  DrawText(dl, ImVec2(pos.x + 22 * scale, pos.y + (sz.y - ts.y) * 0.5f), selected ? ColAccent : (hovered ? ColText : ColTextDim), label);
  return clicked;
}

static void RenderTabGeneral(float scale, float contentW) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  SectionHeader(T("常规", "General"), scale);

  // Row 1: show button on native settings page
  {
    float h = 64 * scale;
    bool hov;
    RowBackground(h, scale, &hov);
    ImVec2 p = ImGui::GetCursorScreenPos();
    DrawText(dl, p, ColText, T("在系统菜单显示「模组设置」按钮", "Add a \"Mod Settings\" button to the system menu"));
    DrawText(dl, ImVec2(p.x, p.y + 22 * scale), ColTextDim, T("按钮位于「退出」之后，和原生按钮同样样式", "Placed after Quit, styled like the native buttons"), ImGui::GetFontSize() * 0.82f);
    ImGui::SetCursorScreenPos(ImVec2(p.x + contentW - 16 * scale - 48 * scale, p.y + 6 * scale));
    if (ToggleSwitch("##opt_showbtn", &g_opts.showSettingsButton, scale)) SaveOptions();
    ImGui::SetCursorScreenPos(ImVec2(p.x - 16 * scale, p.y + h - 12 * scale));
  }
  // Row 2: hotkey
  {
    float h = 64 * scale;
    bool hov;
    RowBackground(h, scale, &hov);
    ImVec2 p = ImGui::GetCursorScreenPos();
    DrawText(dl, p, ColText, T("启用 F7 快捷键", "Enable F7 hotkey"));
    DrawText(dl, ImVec2(p.x, p.y + 22 * scale), ColTextDim, T("随时打开或关闭模组设置页", "Open or close the mod settings page at any time"), ImGui::GetFontSize() * 0.82f);
    ImGui::SetCursorScreenPos(ImVec2(p.x + contentW - 16 * scale - 48 * scale, p.y + 6 * scale));
    if (ToggleSwitch("##opt_hotkey", &g_opts.enableHotkey, scale)) SaveOptions();
    ImGui::SetCursorScreenPos(ImVec2(p.x - 16 * scale, p.y + h - 12 * scale));
  }
  // Row 3: opacity slider
  {
    float h = 64 * scale;
    bool hov;
    RowBackground(h, scale, &hov);
    ImVec2 p = ImGui::GetCursorScreenPos();
    DrawText(dl, p, ColText, T("面板不透明度", "Panel opacity"));
    char buf[32];
    snprintf(buf, sizeof(buf), "%d%%", (int)(g_opts.panelOpacity * 100.0f + 0.5f));
    ImVec2 ts = MeasureText(buf);
    DrawText(dl, ImVec2(p.x + contentW - 16 * scale - ts.x, p.y), ColAccent, buf);
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 24 * scale));
    if (SliderFloatRow("##opt_opacity", &g_opts.panelOpacity, 0.5f, 1.0f, scale, contentW - 32 * scale)) SaveOptions();
    ImGui::SetCursorScreenPos(ImVec2(p.x - 16 * scale, p.y + h - 12 * scale));
  }
  // Row 4: language
  {
    float h = 64 * scale;
    bool hov;
    RowBackground(h, scale, &hov);
    ImVec2 p = ImGui::GetCursorScreenPos();
    DrawText(dl, p, ColText, T("语言 / Language", "Language / 语言"));
    ImGui::SetCursorScreenPos(ImVec2(p.x + contentW - 16 * scale - 170 * scale, p.y - 6 * scale));
    if (PillButton("##lang_zh", ImGui::GetCursorScreenPos(), ImVec2(80 * scale, 34 * scale), "中文", scale, g_opts.language == 0)) {
      g_opts.language = 0; SaveOptions();
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x + contentW - 16 * scale - 84 * scale, p.y - 6 * scale));
    if (PillButton("##lang_en", ImGui::GetCursorScreenPos(), ImVec2(80 * scale, 34 * scale), "English", scale, g_opts.language == 1)) {
      g_opts.language = 1; SaveOptions();
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x - 16 * scale, p.y + h - 12 * scale));
  }
}

static void RenderTabInterface(float scale, float contentW) {
  ImDrawList *dl = ImGui::GetWindowDrawList();
  SectionHeader(T("界面与状态", "Interface & Status"), scale);
  float h = 56 * scale;
  bool hov;
  RowBackground(h, scale, &hov);
  ImVec2 p = ImGui::GetCursorScreenPos();
  DrawText(dl, p, ColText, T("原生设置页状态", "Native settings page"));
  bool vis = GameSettingsPageVisible();
  DrawText(dl, ImVec2(p.x + contentW - 16 * scale - 70 * scale, p.y), vis ? IM_COL32(150, 230, 160, 255) : ColTextDim, vis ? T("已打开", "Open") : T("未打开", "Closed"));
  ImGui::SetCursorScreenPos(ImVec2(p.x - 16 * scale, p.y + h - 12 * scale));

  RowBackground(h, scale, &hov);
  p = ImGui::GetCursorScreenPos();
  DrawText(dl, p, ColText, T("系统菜单按钮", "System menu button"));
  DrawText(dl, ImVec2(p.x + contentW - 16 * scale - 70 * scale, p.y), g_opts.showSettingsButton ? ColAccent : ColTextDim, g_opts.showSettingsButton ? T("显示", "Shown") : T("隐藏", "Hidden"));
  ImGui::SetCursorScreenPos(ImVec2(p.x - 16 * scale, p.y + h - 12 * scale));

  RowBackground(h, scale, &hov);
  p = ImGui::GetCursorScreenPos();
  DrawText(dl, p, ColText, T("配色预览", "Palette preview"));
  ImU32 sw[5] = { ColPanel, ColPanel2, ColAccent, ColText, ColBorder };
  for (int i = 0; i < 5; i++) {
    ImVec2 sp(p.x + contentW - 16 * scale - (5 - i) * 30 * scale, p.y - 4 * scale);
    dl->AddRectFilled(sp, ImVec2(sp.x + 24 * scale, sp.y + 24 * scale), sw[i], 6 * scale);
    dl->AddRect(sp, ImVec2(sp.x + 24 * scale, sp.y + 24 * scale), ColBorder, 6 * scale);
  }
  ImGui::SetCursorScreenPos(ImVec2(p.x - 16 * scale, p.y + h - 12 * scale));
}

static void RenderTabAbout(float scale, float contentW) {
  (void)contentW;
  ImDrawList *dl = ImGui::GetWindowDrawList();
  SectionHeader(T("关于", "About"), scale);
  ImVec2 p = ImGui::GetCursorScreenPos();
  UINT32 ver = 0;
  char vname[16] = {0};
  HTGetLoaderVersion(&ver);
  HTGetLoaderVersionName(vname, sizeof(vname));
  DrawText(dl, p, ColText, "Sky Toolkit  v0.1.0");
  DrawText(dl, ImVec2(p.x, p.y + 26 * scale), ColTextDim, T("基于 HTModLoader 的工具类模组", "A tool mod built on HTModLoader"), ImGui::GetFontSize() * 0.85f);
  DrawText(dl, ImVec2(p.x, p.y + 56 * scale), ColTextDim, T("目标游戏版本: Sky PC 0.35.6.433304", "Target game build: Sky PC 0.35.6.433304"), ImGui::GetFontSize() * 0.85f);
  char buf[96];
  snprintf(buf, sizeof(buf), "HTModLoader %s (%u)", vname, ver);
  DrawText(dl, ImVec2(p.x, p.y + 78 * scale), ColTextDim, buf, ImGui::GetFontSize() * 0.85f);
  DrawText(dl, ImVec2(p.x, p.y + 108 * scale), ColTextDim, T("本模组仅用于学习与本机研究。", "For learning and local research only."), ImGui::GetFontSize() * 0.85f);
}

void RenderModSettingsPage(float dt) {
  (void)dt;
  ImGuiIO &io = ImGui::GetIO();
  float s = UiScale();

  ImVec2 winSize(780 * s, 560 * s);
  ImVec2 winPos((io.DisplaySize.x - winSize.x) * 0.5f, (io.DisplaySize.y - winSize.y) * 0.5f);

  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(io.DisplaySize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
  if (ImGui::Begin("##sky_toolkit_dim", nullptr,
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
      ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 96));
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);

  int alpha = (int)(g_opts.panelOpacity * 255.0f + 0.5f);
  ImU32 panelCol = IM_COL32(24, 28, 38, alpha);
  ImU32 headerCol = IM_COL32(30, 35, 48, alpha);

  ImGui::SetNextWindowPos(winPos);
  ImGui::SetNextWindowSize(winSize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18 * s);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
  if (ImGui::Begin("##sky_toolkit_settings", nullptr,
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_NoScrollWithMouse)) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    // Panel background, header strip, border.
    dl->AddRectFilled(ImVec2(winPos.x, winPos.y + 4 * s), ImVec2(winPos.x + winSize.x, winPos.y + winSize.y + 4 * s), ColShadow, 18 * s);
    dl->AddRectFilled(winPos, ImVec2(winPos.x + winSize.x, winPos.y + winSize.y), panelCol, 18 * s);
    dl->AddRectFilled(winPos, ImVec2(winPos.x + winSize.x, winPos.y + 86 * s), headerCol, 18 * s, ImDrawFlags_RoundCornersTop);
    dl->AddRect(winPos, ImVec2(winPos.x + winSize.x, winPos.y + winSize.y), ColBorder, 18 * s, 0, 1.5f * s);
    dl->AddLine(ImVec2(winPos.x, winPos.y + 86 * s), ImVec2(winPos.x + winSize.x, winPos.y + 86 * s), ColBorder, 1.0f * s);

    // Header title.
    DrawGear(dl, ImVec2(winPos.x + 40 * s, winPos.y + 43 * s), 13 * s, ColAccent);
    DrawText(dl, ImVec2(winPos.x + 68 * s, winPos.y + 20 * s), ColText, T("模组设置", "Mod Settings"), ImGui::GetFontSize() * 1.28f);
    DrawText(dl, ImVec2(winPos.x + 68 * s, winPos.y + 52 * s), ColTextDim, "Sky Toolkit", ImGui::GetFontSize() * 0.82f);

    // Close button (top right).
    ImVec2 closePos(winPos.x + winSize.x - 62 * s, winPos.y + 24 * s);
    ImGui::SetCursorScreenPos(closePos);
    if (ImGui::InvisibleButton("##close", ImVec2(38 * s, 38 * s))) {
      g_modSettingsOpen = false;
    }
    bool closeHov = ImGui::IsItemHovered();
    ImVec2 cc(closePos.x + 19 * s, closePos.y + 19 * s);
    dl->AddCircleFilled(cc, 18 * s, closeHov ? IM_COL32(255, 255, 255, 36) : IM_COL32(255, 255, 255, 14), 24);
    dl->AddLine(ImVec2(cc.x - 6 * s, cc.y - 6 * s), ImVec2(cc.x + 6 * s, cc.y + 6 * s), ColText, 2.0f * s);
    dl->AddLine(ImVec2(cc.x - 6 * s, cc.y + 6 * s), ImVec2(cc.x + 6 * s, cc.y - 6 * s), ColText, 2.0f * s);

    // Sidebar tabs.
    float sideW = 196 * s;
    float tabX = winPos.x + 20 * s;
    float tabY = winPos.y + 112 * s;
    const char *tabsZh[3] = { "通用", "界面", "关于" };
    const char *tabsEn[3] = { "General", "Interface", "About" };
    for (int i = 0; i < 3; i++) {
      ImGui::SetCursorScreenPos(ImVec2(tabX, tabY + i * 52 * s));
      char id[32];
      snprintf(id, sizeof(id), "##tab%d", i);
      if (TabButton(id, IsZh() ? tabsZh[i] : tabsEn[i], g_activeTab == i, s, sideW)) g_activeTab = i;
    }

    // Content area.
    float contentX = winPos.x + sideW + 44 * s;
    float contentY = winPos.y + 112 * s;
    float contentW = winSize.x - sideW - 44 * s - 28 * s;
    ImVec2 contentEnd(contentX + contentW, winPos.y + winSize.y - 84 * s);
    ImGui::PushClipRect(ImVec2(contentX, contentY), contentEnd, true);
    ImGui::SetCursorScreenPos(ImVec2(contentX, contentY));
    ImGui::BeginChild("##content", ImVec2(contentW, contentEnd.y - contentY), false,
      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    if (g_activeTab == 0) RenderTabGeneral(s, contentW);
    else if (g_activeTab == 1) RenderTabInterface(s, contentW);
    else RenderTabAbout(s, contentW);
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopClipRect();

    // Footer: back button.
    ImGui::SetCursorScreenPos(ImVec2(winPos.x + 28 * s, winPos.y + winSize.y - 64 * s));
    if (PillButton("##back", ImGui::GetCursorScreenPos(), ImVec2(150 * s, 42 * s), T("返回", "Back"), s, true)) {
      g_modSettingsOpen = false;
    }
    DrawText(dl, ImVec2(winPos.x + winSize.x - 240 * s, winPos.y + winSize.y - 46 * s), ColTextDim,
      T("Esc 返回游戏", "Esc to return"), ImGui::GetFontSize() * 0.8f);
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(3);

  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    g_modSettingsOpen = false;
  }
}

void ToggleModSettings() {
  g_modSettingsOpen = !g_modSettingsOpen;
  if (g_modSettingsOpen) g_activeTab = 0;
}

void RenderOverlay(float dt) {
  if (g_nativeModMode && (GetTickCount() - g_lastGfxPageTick) > 800) {
    g_nativeModMode = false;
  }
  static int lastVis = -1;
  int vis = GameSettingsPageVisible() ? 1 : 0;
  if (vis != lastVis) {
    lastVis = vis;
    ToolkitLog("settings page visible=%d", vis);
  }
  if (g_openModSettingsRequest) {
    g_openModSettingsRequest = false;
    g_modSettingsOpen = true;
    g_activeTab = 0;
  }
  if (g_modSettingsOpen) {
    RenderModSettingsPage(dt);
  }
}
