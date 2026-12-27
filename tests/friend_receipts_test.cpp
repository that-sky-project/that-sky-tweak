#include "friend_receipts.h"
#include <cassert>
#include <cstdio>
using namespace stars;
int main(){
  Roster r(4);
  for(size_t i=0;i<r.size();++i){
    r[i].id[0]=static_cast<unsigned char>(i+1);
    r[i].light=r[i].heart=true;
    r[i].incomingLight=100+i;r[i].incomingHeart=200+i;
  }
  r[1].receiving=true;r[2].receivingHeart=true;
  ReceiptBatch batch;
  assert(!batch.start(r,{},Action::ReceiveHeart));
  assert(!batch.start(r,{0},Action::Light)); // sending is not receiving
  assert(batch.start(r,{2,1,0,2},Action::ReceiveLight));
  assert(batch.items.size()==2 && !batch.start(r,{0},Action::ReceiveHeart));
  r[0].incomingLight=999; // a new gift must not enter the snapshot
  auto a=batch.take(5);assert(a.id==r[2].id && a.gift==102 && a.action==Action::ReceiveLight);
  assert(batch.take(354).action==Action::None);
  auto b=batch.take(355);assert(b.id==r[0].id && b.gift==100 && !batch.active());
  assert(batch.start(r,{1,2},Action::ReceiveHeart));
  auto h=batch.take(500);assert(h.gift==201 && h.action==Action::ReceiveHeart && !batch.active());
  assert(batch.start(r,{0,1},Action::ReceiveHeart));batch.clear();
  assert(batch.take(1000).action==Action::None);
  for(int i=0;i<256;++i){
    assert(giftTypeMatches(Action::ReceiveHeart,i)==(i==2));
    assert(giftTypeMatches(Action::ReceiveLight,i)==(i==3 || i==6));
  }
  puts("PASS: filtered snapshot, gift type, deduplication, throttling and cancellation");
}
