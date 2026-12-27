#pragma once
#include <cstdint>

namespace stars {
// Sky 0.35.6 multiplies whole Unix seconds by 1000 in a 32-bit register
// (17f9047), then stores the zero-extended result in a 64-bit slot. Its
// low word wraps every ~49.7 days. Of the possible past cycles, only one
// in 125 lands on a whole second. No separate history or clock is saved.
inline uint64_t meetingTime(uint64_t raw, uint64_t nowMs) {
  if(!raw || raw>nowMs)return 0;
  if(raw>UINT32_MAX)return raw; // Already a full millisecond timestamp.
  constexpr uint64_t cycle=uint64_t{1}<<32;
  uint64_t candidate=raw+((nowMs-raw)/cycle)*cycle;
  for(unsigned i=0;i<125;++i){
    if(candidate%1000==0)return candidate;
    if(candidate<cycle)break;
    candidate-=cycle;
  }
  return 0;
}
} // namespace stars
