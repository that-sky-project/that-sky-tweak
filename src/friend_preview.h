#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace stars {
using PreviewCostume=std::array<unsigned char,0x84>;

// 1726f74..17270e6: the normal costume update copies two size controls in
// reverse order. With resize disabled only the second one is still copied.
// Prepare a private snapshot; never modify the friend's profile or transform.
inline bool retainPreviewSize(PreviewCostume &copy,float height,float size){
  if(!std::isfinite(height) || height < -3.f || height > 3.f || !std::isfinite(size))return false;
  std::memcpy(copy.data()+0x74,&size,sizeof size);
  std::memcpy(copy.data()+0x78,&height,sizeof height);
  return true;
}

// Horizontal separation is independent of costume height. Reuse the last
// good relative stance when possible; a first-frame overlap has no such
// reference, so fall back to screen-right. Never adjust a normal stance.
struct PreviewSpacing {
  float dx=0, dz=0;
  uint64_t since=0, overlapSince=0;
  bool corrected=false;
  void arm(uint64_t now){since=now;overlapSince=0;corrected=false;}
  bool step(uint64_t now,float x,float z,float rightX,float rightZ,float &moveX,float &moveZ){
    moveX=moveZ=0;
    const float d2=x*x+z*z;
    if(!std::isfinite(d2) || d2>=0.65f*0.65f){
      overlapSince=0;
      if(d2>=1.f && d2<=9.f){dx=x;dz=z;}
      return false;
    }
    if(corrected || now-since>1800)return false;
    if(!overlapSince)overlapSince=now;
    if(now-since<180 || now-overlapSince<80)return false;
    float tx=dx,tz=dz;
    if(tx==0 && tz==0){
      const float len=std::hypot(rightX,rightZ);
      if(!(len>0.8f && len<1.2f))return false;
      tx=1.55f*rightX/len;tz=1.55f*rightZ/len;
    }
    moveX=tx-x;moveZ=tz-z;
    corrected=true;
    return true;
  }
};

// One short observation window per switch. No actor pointers or player IDs
// survive a frame. Report relative movement only, not world coordinates.
struct VerticalRange {
  float initial=0, low=0, high=0;
  void start(float y){initial=y;low=high=0;}
  void sample(float y){
    const float delta=y-initial;
    if(!std::isfinite(delta))return;
    if(delta<low)low=delta;
    if(delta>high)high=delta;
  }
};
struct PreviewTrace {
  uint64_t until=0;
  VerticalRange player,friendActor,feet,scale;
  unsigned samples=0;
  float minGap=0,maxGap=0;
  void start(uint64_t now,float p,float f,float y,float s){
    player.start(p);friendActor.start(f);feet.start(y);scale.start(s);
    samples=0;until=now+900;
  }
  void sample(float p,float f,float y,float s,float gap){
    if(!std::isfinite(gap))return;
    if(!samples || gap<minGap)minGap=gap;
    if(!samples || gap>maxGap)maxGap=gap;
    player.sample(p);friendActor.sample(f);feet.sample(y);scale.sample(s);++samples;
  }
};
} // namespace stars
