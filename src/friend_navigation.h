#pragma once
#include "friend_stars.h"

namespace stars {
// Friend selection stays in the detail view. Back and the permanent-stars
// shortcut both close that view, but have different destinations afterwards.
struct Navigation {
  enum Phase { Idle, Loading, Closing, MainReady } phase=Idle;
  Id target{};
  uint64_t deadline=0;
  Action destination=Action::None;
  bool expired(uint64_t now) const {return phase!=Idle && now>=deadline;}
  void select(const Id &id,uint64_t now){
    if(id==Id{} || phase==Closing || phase==MainReady)return;
    target=id;phase=Loading;deadline=now+5000;
  }
  void back(uint64_t now,Action to=Action::Close){
    if(phase==Closing || phase==MainReady)return;
    destination=to;target={};phase=Closing;deadline=now+2000;
  }
  void detailHidden(uint64_t now,bool outside){
    if(outside && (phase==Idle || phase==Loading))back(now);
    if(phase==Closing)phase=MainReady;
    else if(phase==Loading)*this={};
  }
  Action takeMain(uint64_t now){
    if(phase!=MainReady)return Action::None;
    const auto result=expired(now)?Action::None:destination;
    *this={};return result;
  }
};
} // namespace stars
