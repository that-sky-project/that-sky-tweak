#include "friend_filter.h"
#include <cassert>
#include <cstdio>
using namespace stars;
int main() {
  Roster friends;
  auto add=[&](const char *label, uint32_t when, bool fav, bool on, bool light, bool heart){
    Friend f; f.id[0]=static_cast<unsigned char>(1+friends.size());
    f.name=label; f.wide=wideQuery(label); f.added=when; f.favorite=fav;
    f.online=on; f.light=light; f.heart=heart; friends.push_back(f);
  };
  add("小星星",30,true,true,false,true);
  add("Cloud10",10,false,true,true,true);
  add("Cloud2",20,false,false,true,false);
  add("Cloud2",0,true,false,false,false);
  add("",0,false,false,false,false);
  auto check=[&](int cat,int order,const char *query,std::vector<size_t> expected){
    assert(visibleRows(friends,cat,order,query,false)==expected);
  };
  check(All,NameAsc,"CLOUD",{2,3,1});check(All,NameDesc,"cl",{1,2,3});
  check(Favorites,Newest,"星星",{0});check(Online,Oldest,"",{1,0});
  check(Lights,Newest,"",{2,1});check(Hearts,Newest,"",{0,1});
  check(All,Oldest,"",{1,2,0,3,4});check(All,Newest,"",{0,2,1,3,4});
  check(Hearts,Oldest,"Cloud2",{});check(Favorites,NameAsc,"2",{3});
  assert(visibleRows({},All,NameAsc,"",true).empty());
  static_assert(defaultOrder==RecentMeeting && OrderCount==5);
  check(All,defaultOrder,"cloud",{2,3,1}); // no history: natural names, then IDs
  friends[1].lastMet=1700000002000ULL;
  friends[3].lastMet=1700000001000ULL;
  check(All,defaultOrder,"cloud",{1,3,2}); // recently met first, even with unknown added dates
  check(Online,defaultOrder,"",{1,0});
  check(All,Newest,"cloud",{2,1,3}); // adding-time order ignores encounters
  friends[2].lastMet=friends[3].lastMet=friends[1].lastMet;
  check(All,defaultOrder,"cloud",{2,3,1});
  friends[4].lastMet=1700000003000ULL;
  assert(visibleRows(friends,All,defaultOrder,"",true).front()==4); // unnamed but most recent
  const auto selected=friends[2].id;
  assert(!detailFriend(friends,Id{}));
  assert(detailFriend(friends,selected)==&friends[2]); // offline, not in Online
  std::swap(friends[2],friends[3]);
  assert(detailFriend(friends,selected)==&friends[3]);
  assert(!detailFriend({},selected));
  puts("PASS: filters, recent-first order, missing encounters, ties, legacy sorts and selection");
}
