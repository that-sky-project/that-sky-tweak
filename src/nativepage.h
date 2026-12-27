#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace native {
// Read-only arguments to Tgui. The engine copies each string before returning.
// Never pass these borrowed buffers to a game destructor.
struct Text {
  struct Part {
    union { char small[16]; const char *ptr; } data{};
    uint64_t size = 0, capacity = 15;
    uint8_t active = 0;
  };
  uint64_t header[2]{};
  Part parts[4]{};

  explicit Text(const char *s) {
    auto &p = parts[0];
    p.active = 1;
    p.size = std::strlen(s);
    if (p.size <= 15) std::memcpy(p.data.small, s, p.size + 1);
    else { p.data.ptr = s; p.capacity = p.size; }
  }
};
static_assert(sizeof(Text) == 0xb0);

enum class Result { Stay, Back, Failed };
Result BuildPage(void *menu, bool firstFrame);
// Borrowed controls for an existing native Tgui view. The caller owns the scope.
bool BeginStack(void *builder, const char *id, float width, bool horizontal, int crossAlign = 1);
// Absolutely positioned native panel: offsets from screen right/top, width in
// points, height as a percentage of the screen. Ends with EndStack.
bool BeginPanel(void *builder, const char *id, float right, float top, float width,
                float heightPercent);
bool BeginScroll(void *builder, const char *id, float height);
// Absolute screen-anchored VStack/HStack (Right/Top offsets in points, width
// in points). Ends with EndStack. Avoids wrapping inside the sidebar.
bool BeginAbsStack(void *builder, const char *id, float right, float top, float width,
                   bool horizontal = false, int crossAlign = 1);
void EndStack(void *builder, const char *id);
bool Button(void *builder, const char *id, const char *label, uintptr_t icon, float width,
            bool enabled = true);
// A null label requests a flat icon tab. A row includes its 4pt top gap.
constexpr float FriendRowPitch = 50.0f;
bool FriendButton(void *builder, const char *id, const char *label, uintptr_t icon,
                  float width, bool selected);
enum class RowPress { None, Name, Star };
RowPress FriendRow(void *builder,const char *id,const char *name,float width,bool selected,
                   int index,uint8_t flags);
bool EmoteTab(void *builder, const char *id, uintptr_t icon, float width, bool selected);
void TabStrip(void *builder, float width);
bool PermanentButton(void *builder, float shiftLeft);
bool FriendActions(void *builder, void *content, const char *id, float right, float width,
                   const char *label, uintptr_t icon, bool enabled);
void BeforeFriendAction(void *builder);
bool SearchField(void *builder, const char *hint, uintptr_t icon, float width, std::string &query);
void Caption(void *builder, const char *id, const char *label);
}
