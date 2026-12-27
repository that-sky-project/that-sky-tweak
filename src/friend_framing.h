#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace stars {
using Vec4=std::array<float,4>;
// The original shot already reserves the list column. Shift the focus toward
// the extra tools column by half its width, projecting points at the current
// camera depth. Always start from the newly computed native target.
inline bool frameFriends(Vec4 &focus,const Vec4 &eye,const Vec4 &right,float fov){
  if(!std::isfinite(fov) || fov<20.f || fov>65.f)return false;
  float depth2=0;
  for(int i=0;i<3;++i){
    const float d=focus[i]-eye[i];
    depth2+=d*d;
  }
  const float axis2=right[0]*right[0]+right[2]*right[2];
  if(!(depth2>0.25f && depth2<144.f && axis2>0.8f && axis2<1.2f))return false;
  constexpr float extraWidth=236.f, referenceHeight=672.f;
  const float shift=(std::min)(0.72f,std::sqrt(depth2)*std::tan(fov*0.00872664626f)*extraWidth/referenceHeight);
  const float scale=shift/std::sqrt(axis2);
  focus[0]+=right[0]*scale;
  focus[2]+=right[2]*scale;
  return true;
}
} // namespace stars
