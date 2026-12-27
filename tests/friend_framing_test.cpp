#include "friend_framing.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace stars;
int main(){
  Vec4 original{0,1,0,1}, eye{0,1,4,1}, right{1,0,0,0};
  auto aim=original;
  assert(frameFriends(aim,eye,right,33.7f));
  assert(aim[0]>0.35f && aim[0]<0.5f && aim[1]==1 && aim[2]==0 && aim[3]==1);
  auto next=original;
  assert(frameFriends(next,eye,right,33.7f) && aim==next);
  aim=original;
  assert(frameFriends(aim,{10,1,0,1},{0,0,-1,0},33.7f));
  assert(aim[0]==0 && aim[1]==1 && aim[2]==-0.72f);
  aim=original;
  assert(!frameFriends(aim,eye,{},33.7f) && aim==original);
  assert(!frameFriends(aim,eye,right,std::numeric_limits<float>::quiet_NaN()) && aim==original);
  assert(!frameFriends(aim,original,right,33.7f) && aim==original);
  puts("PASS: camera horizontal shift, cap, invalid inputs and non-accumulation");
}
