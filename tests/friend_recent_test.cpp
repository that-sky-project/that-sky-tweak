#include "friend_recent.h"
#include <cassert>
#include <cstdio>
using namespace stars;
int main(){
  constexpr uint64_t now=1800000000000ULL;
  constexpr uint64_t day=86400000ULL;
  static_assert(now>UINT32_MAX);
  for(uint64_t days=0;days<=365*7;days++){
    const auto timestamp=now-days*day;
    assert(meetingTime(uint32_t(timestamp),now)==timestamp);
  }
  // The native counter wraps in the middle of an ordinary play session.
  const auto before=((uint64_t{400}<<32)/1000)*1000;
  const auto after=before+1000;
  assert(uint32_t(after)<uint32_t(before));
  assert(meetingTime(uint32_t(before),after)==before);
  assert(meetingTime(uint32_t(after),after)==after);
  assert(meetingTime(0,now)==0 && meetingTime(UINT64_MAX,now)==0);
  assert(meetingTime(UINT32_MAX,now)==0);
  assert(meetingTime(now-day,now)==now-day);
  puts("PASS: native meeting timestamps, rollover and missing values");
}
