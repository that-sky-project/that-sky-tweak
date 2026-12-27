#include "friend_preview.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace stars;
int main(){
  PreviewCostume original{};
  for(size_t i=0;i<original.size();++i)original[i]=static_cast<unsigned char>(i);
  auto copy=original;
  assert(retainPreviewSize(copy,-0.75f,1.25f));
  float values[2]{};std::memcpy(values,copy.data()+0x74,sizeof values);
  assert(values[0]==1.25f && values[1]==-0.75f);
  for(size_t i=0;i<copy.size();++i)if(i<0x74 || i>=0x7c)assert(copy[i]==original[i]);
  const auto stable=copy;
  assert(!retainPreviewSize(copy,4.f,0) && copy==stable);
  assert(!retainPreviewSize(copy,0,std::numeric_limits<float>::quiet_NaN()) && copy==stable);
  PreviewTrace trace;
  trace.start(50,20,21,19,1);
  trace.sample(20,20.5f,19,1,1.5f);
  trace.sample(20,21.25f,19,1,0.1f);
  assert(trace.minGap==0.1f && trace.maxGap==1.5f);
  assert(trace.samples==2 && trace.friendActor.low==-0.5f && trace.friendActor.high==0.25f);
  assert(trace.player.low==0 && trace.feet.low==0 && trace.scale.high==0);
  trace.start(1000,10,11,10,1);
  assert(trace.samples==0 && trace.friendActor.low==0 && trace.until==1900);
  PreviewSpacing spacing;
  float x,z;
  spacing.arm(1000);
  assert(!spacing.step(1030,0,0,1,0,x,z)); // entrance
  assert(!spacing.step(1180,1.3f,0.4f,1,0,x,z)); // healthy native spacing
  spacing.arm(1500);
  assert(!spacing.step(1501,0,0,1,0,x,z));
  assert(spacing.step(1700,0.1f,0.1f,1,0,x,z));
  assert(std::abs(x-1.2f)<0.001f && std::abs(z-0.3f)<0.001f);
  assert(!spacing.step(1900,0,0,1,0,x,z)); // no repeated writes
  spacing={};spacing.arm(2000);
  assert(!spacing.step(2001,0,0,0,0,x,z));
  assert(!spacing.step(2200,0,0,0,0,x,z)); // invalid camera
  assert(spacing.step(2300,0,0,0,-1,x,z) && x==0 && z==-1.55f);
  spacing.arm(3000);
  assert(!spacing.step(3200,0,0,1,0,x,z));
  assert(!spacing.step(3210,1,0,1,0,x,z)); // temporary overlap clears
  assert(!spacing.step(3250,0,0,1,0,x,z));
  assert(!spacing.step(5100,0,0,1,0,x,z)); // outside the switch window
  puts("PASS: preview size, vertical trace, native spacing, fallback, transient overlap and correction limit");
}
