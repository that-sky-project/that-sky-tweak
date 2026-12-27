#include "friend_filter.h"
#include "friend_navigation.h"
#include <cassert>
#include <cstdio>
using namespace stars;
int main(){
  PanelKeys keys;
  assert(keys.pressed(1,true)==0); // already held when the view appears
  assert(keys.pressed(0,true)==0);
  assert(stepCategory(All,keys.pressed(1,true))==Hearts);
  assert(keys.pressed(1,true)==0);
  assert(stepCategory(Hearts,keys.pressed(2,true))==All);
  assert(keys.pressed(0,false)==0 && keys.pressed(2,false)==0);
  assert(keys.pressed(2,true)==0); // exiting search with C still down
  assert(keys.pressed(4,true)==4 && keys.pressed(4,true)==0);
  assert(keys.pressed(8,false)==0 && keys.pressed(8,true)==0); // typing X
  assert(keys.pressed(0,true)==0 && keys.pressed(8,true)==8);
  assert(keys.pressed(8,true)==0); // held X
  Navigation nav;
  const Id previous{1}, next{2};
  nav.select(previous,10);
  nav.select(next,11);
  assert(nav.target==next && nav.takeMain(12)==Action::None);
  assert(nav.phase==Navigation::Loading && nav.expired(5011));
  nav.detailHidden(15,false);
  assert(nav.phase==Navigation::Idle && nav.takeMain(16)==Action::None);
  nav.select(next,20);
  nav.back(21);
  nav.select(previous,22);
  nav.detailHidden(23,false);
  assert(nav.takeMain(24)==Action::Close && nav.takeMain(25)==Action::None);
  nav.detailHidden(26,true);
  assert(nav.takeMain(27)==Action::Close);
  nav.select(next,30);nav.detailHidden(31,true);
  assert(nav.takeMain(4031)==Action::None && nav.phase==Navigation::Idle);
  nav.back(5000,Action::Permanent);
  assert(nav.takeMain(5001)==Action::None); // must wait for the detail to close
  nav.back(5002); // stray Back must not overwrite the destination
  nav.detailHidden(5003,true);
  assert(nav.takeMain(5004)==Action::Permanent && nav.takeMain(5005)==Action::None);
  puts("PASS: category and X keys, preview, close, timeout, permanent switch");
}
