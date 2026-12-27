#pragma once
#include "friend_stars.h"
#include <algorithm>
#include <windows.h>

namespace stars {
enum Category { All, Favorites, Online, Lights, Hearts, CategoryCount };
enum Order { RecentMeeting, NameAsc, NameDesc, Newest, Oldest, OrderCount };
constexpr Order defaultOrder = RecentMeeting;
// Sample even when blocked so holding a key while searching cannot switch
// categories on focus return. Bits 0..3: Z, C, Esc, X.
struct PanelKeys {
  unsigned held=0;
  bool ready=false;
  unsigned pressed(unsigned down,bool enabled){
    const auto edge=ready && enabled ? down & ~held : 0u;
    held=down;ready=enabled;
    return edge;
  }
};
inline int stepCategory(int current,unsigned keys){
  const int delta=int(bool(keys&2))-int(bool(keys&1));
  return (current+delta+CategoryCount)%CategoryCount;
}
inline std::wstring wideQuery(const char *utf8) {
  const int n=MultiByteToWideChar(CP_UTF8,0,utf8,-1,nullptr,0);
  if (n<=1) return {};
  std::wstring result(n,0);
  MultiByteToWideChar(CP_UTF8,0,utf8,-1,result.data(),n);
  result.pop_back();return result;
}
// The active detail belongs to the full roster, not the current filter.
inline const Friend *detailFriend(const Roster &roster, const Id &shown) {
  if (shown!=Id{}) for (const auto &f:roster) if (f.id==shown) return &f;
  return nullptr;
}
// UiConstellationMenu's populated, online, lit, light and heart bits. If
// both gifts are waiting, show the light until its receipt is confirmed.
inline uint8_t starFlags(const Friend &f) {
  return uint8_t(0x10 | (f.online?1:0) | (f.lit?2:0) |
                 (f.light ? (f.receiving?0:4) : (f.heart?8:0)));
}
inline bool matches(const Friend &f, int cat, const std::wstring &q) {
  const bool flags[]={true,f.favorite,f.online,f.light,f.heart};
  if (cat<0 || cat>=CategoryCount || !flags[cat]) return false;
  if (q.empty()) return true;
  return !f.wide.empty() && FindNLSStringEx(LOCALE_NAME_INVARIANT,FIND_FROMSTART|NORM_IGNORECASE,
    f.wide.data(),int(f.wide.size()),q.data(),int(q.size()),nullptr,nullptr,nullptr,0)>=0;
}
inline std::vector<size_t> visibleRows(const Roster &friends,int cat,int order,const char *query,bool english) {
  const auto q=wideQuery(query);
  std::vector<size_t> result;
  for(size_t i=0;i<friends.size();++i) if(matches(friends[i],cat,q)) result.push_back(i);
  std::stable_sort(result.begin(),result.end(),[&](size_t a,size_t b){
    const auto &l=friends[a], &r=friends[b];
    // Positive timestamps precede unknowns. Ties (including two unknowns)
    // fall through to the same natural name and ID ordering as NameAsc.
    if (order==RecentMeeting && l.lastMet!=r.lastMet) return l.lastMet>r.lastMet;
    if ((order==Newest || order==Oldest) && l.added!=r.added) {
      if (!l.added || !r.added) return l.added!=0; // Unknown dates always last.
      return order==Newest ? l.added>r.added : l.added<r.added;
    }
    if (l.wide.empty()!=r.wide.empty()) return !l.wide.empty();
    const auto cmp=CompareStringEx(english?L"en-US":L"zh-CN",NORM_IGNORECASE|SORT_DIGITSASNUMBERS,
      l.wide.c_str(),-1,r.wide.c_str(),-1,nullptr,nullptr,0);
    if (cmp==CSTR_EQUAL || !cmp) return l.id<r.id;
    return cmp==(order==NameDesc?CSTR_GREATER_THAN:CSTR_LESS_THAN);
  });
  return result;
}
} // namespace stars
