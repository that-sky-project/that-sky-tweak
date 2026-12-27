#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace stars {
using Id = std::array<unsigned char,16>;
struct Friend {
  Id id{};
  std::string name;
  std::wstring wide;
  uint32_t added = 0;
  uint64_t lastMet = 0; // Native recent-player time only; zero means unknown.
  uint64_t incomingLight = 0, incomingHeart = 0;
  bool receiving = false, receivingHeart = false;
  bool favorite = false, online = false, light = false, heart = false, cached = false, lit = false;
};
using Roster = std::vector<Friend>;
enum class Action { None, Select, Light, Close, ReceiveLight, ReceiveHeart, Permanent, LeaveManage };
struct ReceiptBatch;
struct Click { Id id{}; Action action = Action::None; uint64_t gift=0; };
void install();
void remove();
void resetPanel();
Click drawPanel(void *builder, const std::shared_ptr<const Roster>& rows, bool english,
                const char *status, const Id &pendingLight, const Id &activeDetail,
                ReceiptBatch &receipts, bool focused = true, void *nativeContent = nullptr,
                bool managing = false);
} // namespace stars
