#pragma once
#include "friend_stars.h"
#include <set>

namespace stars {
// The roster flag alone can be stale. Only queue a concrete gift, never an
// instruction to claim whatever might arrive for this sender in the future.
inline uint64_t claimable(const Friend &f,Action kind){
  if(f.id==Id{})return 0;
  if(kind==Action::ReceiveLight && f.light && !f.receiving)return f.incomingLight;
  if(kind==Action::ReceiveHeart && f.heart && !f.receivingHeart)return f.incomingHeart;
  return 0;
}
inline bool giftTypeMatches(Action kind,uint8_t type){
  return (kind==Action::ReceiveLight && (type==6 || type==3)) ||
         (kind==Action::ReceiveHeart && type==2);
}
struct ReceiptBatch {
  std::vector<Click> items;
  size_t cursor=0;
  uint64_t nextAt=0;
  bool active()const{return cursor<items.size();}
  void clear(){items.clear();cursor=0;nextAt=0;}
  bool start(const Roster &roster,const std::vector<size_t> &indices,Action kind){
    if(active())return false;
    clear();
    std::set<uint64_t> seen;
    for(auto i:indices){
      const auto &f=roster[i];
      const auto gift=claimable(f,kind);
      if(gift && seen.insert(gift).second)items.push_back({f.id,kind,gift});
    }
    return active();
  }
  // At most one request per tick, even after a long frame. Never retry a
  // request automatically. The game supplies the actual receipt state.
  Click take(uint64_t now){
    if(!active() || now<nextAt)return {};
    nextAt=now+350;
    const auto next=items[cursor++];
    if(!active())clear();
    return next;
  }
};
} // namespace stars
