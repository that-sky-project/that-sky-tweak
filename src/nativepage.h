#pragma once
#include <cstdint>
#include <cstring>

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
}
