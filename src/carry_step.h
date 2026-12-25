#pragma once
#include <cstdint>
#include <cstring>

// Sky PC 0.35.6.433304. Relationship implementation, not the public handle.
namespace CarryStep {
using Byte = unsigned char;
static_assert(sizeof(void *) == 8, "Expected Sky PC x64");
constexpr unsigned kDisableStep = 0x16e1;

template<typename T>
inline T read(const Byte *base, unsigned offset) {
  T value;
  std::memcpy(&value, base + offset, sizeof(value));
  return value;
}

struct Snapshot {
  Byte *owner;
  Byte *passenger;
  Byte *controller;
  bool canRestore;
};

inline bool isLocalCarrier(const Byte *rel, const Snapshot &s) {
  // Only the root of a carry chain. A rider can also have a passenger.
  if (!s.owner || !s.passenger || !s.controller || s.owner == s.passenger ||
      read<std::uint32_t>(rel, 0x240) != 0 || read<Byte *>(rel, 0x2a8)) return false;
  const auto barn = read<std::uintptr_t>(rel, 0x20);
  return barn && reinterpret_cast<std::uintptr_t>(s.owner) == barn + 0x30 &&
         s.owner[0xb8b0] == 1;
}

inline Snapshot snapshot(const Byte *rel) {
  Snapshot s{read<Byte *>(rel, 0x140), read<Byte *>(rel, 0x2a0),
             read<Byte *>(rel, 0x160), false};
  s.canRestore = isLocalCarrier(rel, s) && s.controller[kDisableStep] == 0;
  return s;
}

inline bool restore(const Byte *rel, const Snapshot &s) {
  // Preserve an earlier DisableStep event and avoid stale pointers on detach.
  if (!s.canRestore || read<Byte *>(rel, 0x140) != s.owner ||
      read<Byte *>(rel, 0x2a0) != s.passenger || read<Byte *>(rel, 0x160) != s.controller ||
      !isLocalCarrier(rel, s) || s.controller[kDisableStep] != 1) return false;
  s.controller[kDisableStep] = 0;
  return true;
}
} // namespace CarryStep
