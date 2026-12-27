// Friend constellation, Sky PC Global 0.35.6.433304. Native menu callbacks
// run on the game UI thread. Only use the main menu in its own callback.
#include "friend_stars.h"
#include "friend_navigation.h"
#include "friend_receipts.h"
#include "friend_framing.h"
#include "friend_preview.h"
#include "friend_filter.h"
#include "friend_recent.h"
#include <ctime>
#include "nativepage.h"
#include "toolkit.h"
#include "htmodloader/htmod.h"
#include "htmodloader/htmodloader.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <set>
#include <map>

namespace stars {
namespace {
using Byte = unsigned char;
template<class T> T get(const void *p, size_t n) {
  T result{};
  if (p) std::memcpy(&result, static_cast<const Byte *>(p) + n, sizeof result);
  return result;
}
Byte *ptr(const void *p, size_t n) { return get<Byte *>(p,n); }
template<class T> auto fn(uintptr_t rva) { return reinterpret_cast<T *>(g_base + rva); }
using MainBuild = void(__fastcall *)(void *, void *);
using DetailMenu = void(__fastcall *)(void *, void *);
using DetailLayout = void(__fastcall *)(void *, void *, void *, void *, void *, void *);
HTAsmFunction mainHook{"FriendStarsMain",nullptr,nullptr,nullptr};
HTAsmFunction detailHook{"FriendStarsDetail",nullptr,nullptr,nullptr};
HTAsmFunction layoutHook{"FriendStarsLayout",nullptr,nullptr,nullptr};
HTAsmFunction actionHook{"FriendStarsActionRow",nullptr,nullptr,nullptr};
HTAsmFunction cameraHook{"FriendStarsCamera",nullptr,nullptr,nullptr};
HTAsmFunction placementHook{"FriendStarsPlacement",nullptr,nullptr,nullptr};
// Set only around our own rebind, never the game's first opening or closing.
struct RebindScope {
  void *interaction,*ctx;
  bool skipped=false;
};
thread_local RebindScope *rebinding=nullptr;
void __fastcall hookPlacement(void *interaction,void *ctx){
  if(rebinding && rebinding->interaction==interaction && rebinding->ctx==ctx){
    rebinding->skipped=true;
    return;
  }
  reinterpret_cast<decltype(&hookPlacement)>(placementHook.origin)(interaction,ctx);
}
struct CameraFrame {Byte *camera=nullptr;};
thread_local CameraFrame *detailFrame=nullptr;
bool installed = false;
bool recentLookupAvailable = false;
struct Session {
  uintptr_t mainMenu=0, detailMenu=0;
  void *ctx=nullptr;
  uint64_t activity=0, mainSeen=0, detailSeen=0, refreshed=0;
  uint64_t statusUntil=0, lightUntil=0, lastAuto=0, lastProfile=0, pendingUntil=0;
  uint64_t pointerUntil=0;
  int lastGroupCount=-1,lastFavoriteCount=-1;
  Navigation nav;
  PreviewTrace trace;
  PreviewSpacing spacing;
  bool autoPending=false, builtDetail=false, permanent=false;
  Id returnFriend{};
  const char *status="";
  std::shared_ptr<const Roster> rows;
  Id pendingLight{};
  std::map<uint64_t,uint64_t> receiptDeadlines;
  ReceiptBatch receipts;
  Click pending{};
} session;
void reset() {session={};resetPanel();}
void notice(const char *zh,const char *en){
  session.status=g_opts.language==1?en:zh;
  session.statusUntil=GetTickCount64()+2400;
}

// Native gists are 56-byte records with an MSVC std::string at +0x18. Never
// cast or free game-owned STL objects with the mod's own runtime.
struct Range {
  Byte *data=nullptr; size_t count=0;
  bool contains(const Id &id) const {
    if (id==Id{}) return false;
    for(size_t i=0;i<count;++i)if(get<Id>(data+i*56,1)==id)return true;
    return false;
  }
};
bool listRange(void *ctx, Range &out) {
  auto barn = ptr(ctx,0x780);
  if (!barn || !ptr(barn,0x10)) return false;
  auto impl = ptr(barn,0x10);
  auto begin = get<uintptr_t>(impl,0x30), end = get<uintptr_t>(impl,0x38);
  if (end < begin || (end-begin)%56 || end-begin > 4096*56 || (!begin && end)) return false;
  out = {reinterpret_cast<Byte *>(begin),(end-begin)/56};
  return true;
}
std::string nickname(const Byte *row) {
  auto n = get<size_t>(row,0x28), cap = get<size_t>(row,0x30);
  if (!n || n>512 || n>cap || cap>65536) return {};
  const auto p = cap<16 ? row+0x18 : ptr(row,0x18);
  if (!p) return {};
  std::string text(reinterpret_cast<const char *>(p),n);
  for (char &c : text) if (static_cast<unsigned char>(c)<32) c=' ';
  return text;
}
// The detail screen and its peer event path use the detail profile cache.
Byte *profile(void *account, const Id &id) {
  auto data=ptr(account,0x6d8);
  if (!data) return nullptr;
  alignas(16) Id key=id;
  auto rec=fn<Byte *(void *,const Id *,bool)>(0x1aad750)(data,&key,true);
  return rec && get<Id>(rec,0)==id ? rec : nullptr;
}
// Same lookup used by the native friend list (5aa8ff, 59e301). This merges
// the full friend profile cache so favorites/dates are available without
// opening every friend first. It must not be passed to the detail event.
Byte *friendProfile(void *account, const Id &id) {
  if (!account || id==Id{}) return nullptr;
  alignas(16) Id key=id;
  auto rec=fn<Byte *(void *,const Id *,bool,bool)>(0x1b26a70)(account,&key,true,true);
  return rec && get<Id>(rec,0)==id ? rec : nullptr;
}
constexpr Byte lights[]={6,3}, hearts[]={2};
bool alreadyLit(void *gifts,const Id &id){
  alignas(16) Id key=id;
  return gifts && fn<bool(void *,const Id *,const Byte *,int)>(0x1a87980)(gifts,&key,lights,2);
}
const Byte *incoming(void *gifts,const Id &id,bool heart){
  if(!gifts || id==Id{})return nullptr;
  alignas(16) Id key=id;
  return fn<const Byte *(void *,const Id *,const Byte *,int)>(0x1a871f0)(
      gifts,&key,heart?hearts:lights,heart?1:2);
}
uint64_t giftFor(void *gifts,const Id &id,Action kind){
  const auto *gift=incoming(gifts,id,kind==Action::ReceiveHeart);
  if(!gift || get<Id>(gift,0x20)!=id || !giftTypeMatches(kind,gift[8]))return 0;
  return get<uint64_t>(gift,0);
}
bool receiving(void *gifts,uint64_t gift){
  return session.receiptDeadlines.count(gift)!=0 || fn<bool(void *,uint64_t)>(0x1a879e0)(gifts,gift);
}
// Mirror the single-gift Redeem branch at a93454. Never infer a target from
// the currently displayed avatar, and never substitute a later gift.
void receiveGift(void *ctx,void *account,const Click &click){
  auto *gifts=ptr(account,0x740), *events=ptr(ctx,0x6b0);
  const uint64_t gift=giftFor(gifts,click.id,click.action);
  session.refreshed=0;
  if(!gift || gift!=click.gift || receiving(gifts,gift))return;
  auto *type=fn<void *()>(0x1a89830)();
  auto *event=events && type ? fn<Byte *(void *,void *,uintptr_t,uintptr_t)>(0x1285030)(
      events,type,0,UINT32_MAX) : nullptr;
  if(!event){
    session.receipts.clear();
    if(click.action==Action::ReceiveHeart)notice("无法领取爱心","Cannot receive heart");
    else notice("无法领取心火","Cannot receive light");
    return;
  }
  std::memcpy(event+0x38,click.id.data(),click.id.size());
  std::memcpy(event+0x48,&gift,sizeof gift);
  session.receiptDeadlines[gift]=GetTickCount64()+5000;
  session.statusUntil=0;
  fn<void(void *)>(0x12814e0)(event);
}
std::shared_ptr<const Roster> collect(const Range &range,void *account){
  auto rows=std::make_shared<Roster>();
  rows->reserve(range.count);
  std::set<Id> seen;
  const auto now=GetTickCount64();
  for(auto it=session.receiptDeadlines.begin();it!=session.receiptDeadlines.end();){
    if(now>=it->second)it=session.receiptDeadlines.erase(it);else ++it;
  }
  auto online=ptr(account,0x6e8),gifts=ptr(account,0x740);
  // PreviousGameData's native lookup (1ac3660). False is the read-only
  // branch: never promote entries, create records or save our own history.
  auto *recent=recentLookupAvailable ? ptr(account,0x18) : nullptr;
  const auto recentCount=get<uint32_t>(recent,0x2e58);
  const auto clockSeconds=std::time(nullptr);
  if(!recentCount || recentCount>64 || clockSeconds<=0)recent=nullptr;
  // Mirror the membership check in RelationshipFavoritePlayer (a94fa0).
  // Groups are local account data, independent of per-friend profile loading.
  auto *data=ptr(account,0x6d8);
  std::array<void *,10> groups{};
  const auto count=data?fn<unsigned(void *)>(0x1aade80)(data):0u;
  unsigned valid=0;
  if(count<=groups.size())for(unsigned i=0;i<count;++i){
    auto *group=fn<void *(void *,unsigned)>(0x1aadce0)(data,i);
    if(group && get<uint32_t>(group,0xcc)<=10)groups[valid++]=group;
  }
  int grouped=0,favorites=0;
  for(size_t i=0;i<range.count;++i){
    auto row=range.data+i*56;
    alignas(16) Id id=get<Id>(row,1);
    if(id==Id{} || !seen.insert(id).second)continue;
    Friend f{};f.id=id;f.name=nickname(row);
    if(recent){
      const auto *entry=fn<const Byte *(const void *,const Id *,bool)>(0x1ac3660)(recent,&id,false);
      if(entry && get<Id>(entry,0)==id)
        f.lastMet=meetingTime(get<uint64_t>(entry,0x98),uint64_t(clockSeconds)*1000);
    }
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,f.name.data(),int(f.name.size()),nullptr,0);
    if(n>0){
      f.wide.resize(n);
      MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,f.name.data(),int(f.name.size()),f.wide.data(),n);
    }else f.name.clear();
    if(auto rec=friendProfile(account,id)){
      f.cached=true;f.favorite=get<Byte>(rec,0x4f8)==1;
      f.added=get<uint32_t>(rec,0x60);
      if(f.added==UINT32_MAX)f.added=0;
    }
    for(unsigned g=0;g<valid;++g){
      if(fn<bool(void *,const Id *)>(0xedbdc0)(groups[g],&id)){
        f.favorite=true;++grouped;break;
      }
    }
    favorites+=int(f.favorite);
    f.online=online && fn<void *(void *,const Id *)>(0x1aaf660)(online,&id);
    f.incomingLight=giftFor(gifts,id,Action::ReceiveLight);
    f.light=f.incomingLight!=0;
    f.receiving=f.light && receiving(gifts,f.incomingLight);
    f.incomingHeart=giftFor(gifts,id,Action::ReceiveHeart);
    f.receivingHeart=f.incomingHeart && receiving(gifts,f.incomingHeart);
    f.heart=(row[0]&8)!=0 || f.incomingHeart!=0;
    f.lit=alreadyLit(gifts,id);
    rows->push_back(std::move(f));
  }
  if(session.lastGroupCount!=grouped || session.lastFavoriteCount!=favorites){
    session.lastGroupCount=grouped;session.lastFavoriteCount=favorites;
    ToolkitLog("FriendStars: groups=%u grouped=%d favorites=%d roster=%zu",valid,grouped,favorites,rows->size());
  }
  return rows;
}

// One explicit click, one native daily-light event. No gifts/currency involved.
void sendLight(void *ctx,void *account,const Id &id){
  auto gifts=ptr(account,0x740),events=ptr(ctx,0x6b0);
  const auto now=GetTickCount64();
  if(!gifts || !events){notice("心火暂不可用","Light unavailable");return;}
  auto rec=profile(account,id);
  if(rec && (rec[0x4fb] || rec[0x4fc] || rec[0x4fd] || rec[0x4fe])){
    notice("暂时无法点亮","Light unavailable");return;
  }
  if(alreadyLit(gifts,id) || (session.pendingLight!=Id{} && now<session.lightUntil))return;
  auto type=fn<void *()>(0x1a89350)();
  auto ev=type?fn<Byte *(void *,void *,uintptr_t,uintptr_t)>(0x1285030)(events,type,0,UINT32_MAX):nullptr;
  if(!ev){notice("无法发起点亮","Cannot send light");return;}
  std::memcpy(ev+0x38,id.data(),id.size());
  ev[0x48]=6; // FriendDisplay's single daily-light action (11e3df2).
  session.pendingLight=id;session.lightUntil=now+3500;
  fn<void(void *)>(0x12814e0)(ev);
  session.statusUntil=0;
  session.refreshed=0;
}
bool loadProfile(void *ctx,const Id &id){
  auto events=ptr(ctx,0x6b0);
  auto type=fn<void *()>(0x1ab05e0)();
  if(!events || !type)return false;
  auto ev=fn<Byte *(void *,void *,uintptr_t,uintptr_t)>(0x1285030)(events,type,0,UINT32_MAX);
  if(!ev)return false;
  std::memcpy(ev+0x38,id.data(),id.size());
  fn<void(void *)>(0x12814e0)(ev);
  return true;
}

// Same non-editing row click path as the original list (5b1350 -> 5b1e20).
bool requestDetail(void *menu,void *ctx,void *account,const Id &selected){
  if(!menu || !ctx || !account || selected==Id{} ||
     !ptr(menu,0x15370) || !ptr(menu,0x15388))return false;
  alignas(16) Id id=selected;
  auto rec=profile(account,id);
  if(!rec)return false;
  int page=get<int>(menu,0x40);
  if(page<0 || page>4096)return false;
  page=page>1?page-1:0;
  alignas(16) float offset[4]{},position[4]{};
  fn<void *(void *,float *,void *,int,float *,int,bool)>(0x59d130)(menu,position,ctx,page,offset,1,false);
  fn<void(void *,float *,const Id *,int,void *)>(0x5b1e20)(menu,position,&id,page,rec);
  return true;
}

void tryAutoOpen(void *menu,void *ctx){
  void *account=ptr(ctx,0x1d8);
  Range range{};
  if(!account || !listRange(ctx,range)){
    static uint64_t logged=0;const auto t=GetTickCount64();
    if(t-logged>1000){logged=t;ToolkitLog("FriendStars: tryAutoOpen no range account=%p barn=%p",account,ptr(ctx,0x780));}
    return;
  }
  auto rows=collect(range,account);
  auto index=visibleRows(*rows,All,defaultOrder,"",g_opts.language==1);
  static uint64_t logged=0;const auto now=GetTickCount64();
  if(now-logged>1000){
    logged=now;
    const auto matched=std::count_if(rows->begin(),rows->end(),[](const Friend &f){return f.lastMet!=0;});
    ToolkitLog("FriendStars: tryAutoOpen rows=%zu recentMatches=%zu",rows->size(),size_t(matched));
  }
  if(index.empty())return;
  const Id first=detailFriend(*rows,session.returnFriend) ? session.returnFriend : (*rows)[index.front()].id;
  if(!profile(account,first)){
    ToolkitLog("FriendStars: first profile not loaded, requesting");
    if(now-session.lastProfile>800 && loadProfile(ctx,first))session.lastProfile=now;
    return;
  }
  ToolkitLog("FriendStars: requesting detail for first friend");
  if(!requestDetail(menu,ctx,account,first)){
    ToolkitLog("FriendStars: requestDetail returned false");
    return;
  }
  session.autoPending=false;
  session.lastAuto=now;
  session.lastProfile=now;
  ToolkitLog("FriendStars: auto-open first friend requested");
}

void onMain(void *menu,void *ctx){
  if(!g_base || !menu || !ctx)return;
  const auto now=GetTickCount64();
  if(!g_opts.betterFriendConstellation){
    if(session.activity)reset();
    return;
  }
  const bool sameView=session.mainMenu==uintptr_t(menu) && session.ctx==ctx;
  const bool returning=sameView && session.nav.phase!=Navigation::Idle && !session.nav.expired(now);
  if(!sameView || (!returning && now-session.activity>700)){
    reset();
    session.autoPending=true;
    ToolkitLog("FriendStars: main open menu=%p ctx=%p",menu,ctx);
  }
  session.activity=now;session.mainSeen=now;
  session.mainMenu=(uintptr_t)menu;session.ctx=ctx;
  const auto destination=session.nav.takeMain(now);
  if(destination==Action::Close){
    // Use the main view's own Back command, only outside edit mode.
    if(!get<int>(menu,0x64) && !get<Byte>(menu,0x8e) && !get<Byte>(menu,0x496)){
      ToolkitLog("FriendStars: exit constellation");
      fn<void(void *)>(0xf9bfd0)(menu);
    }
    return;
  }
  const int mode=get<int>(menu,0x54);
  if(destination==Action::Permanent && mode==1){
    // Mirror the native DownButton branch (5960ec). Only the live main
    // menu can switch pages, after the detail view has actually closed.
    if(get<int>(menu,0x64)!=0 || get<Byte>(menu,0x8e) || get<Byte>(menu,0x496) ||
       get<int>(menu,0x49c)<=0)return;
    auto *bytes=static_cast<Byte *>(menu);
    const int permanentMode=0;
    std::memcpy(bytes+0x5c,bytes+0x54,8);
    std::memcpy(bytes+0x54,&permanentMode,sizeof permanentMode);
    session.autoPending=false;session.permanent=true;
    fn<void(void *,void *)>(0x5b1ad0)(menu,ctx);
    ToolkitLog("FriendStars: switched to permanent constellations");
    return;
  }
  if(mode==0){session.permanent=true;session.autoPending=false;return;}
  if(mode!=1 || get<int>(menu,0x64)!=0 || get<Byte>(menu,0x8e))return;
  if(session.permanent){
    session.permanent=false;session.autoPending=true;session.lastAuto=0;
  }
  if(session.autoPending && (session.lastAuto==0 || now-session.lastAuto>600)){
    session.lastAuto=now;
    tryAutoOpen(menu,ctx);
  }
}

void processDetailAction(void *menu,void *ctx){
  auto click=session.pending;
  session.pending={};
  const auto now=GetTickCount64();
  if(session.nav.phase!=Navigation::Idle)return;
  if(click.action==Action::None){
    auto &batch=session.receipts;
    if(!batch.active() || now<batch.nextAt)return;
    const auto view=ptr(menu,0xd8);
    if(!view || !fn<bool(void *)>(0x74f170)(view))return;
    click=batch.take(now);
  }else if(now>session.pendingUntil)return;
  auto account=ptr(ctx,0x1d8);
  Range range{};
  if(!account || ptr(menu,0)!=account || !listRange(ctx,range)){
    session.receipts.clear();return;
  }
  if(!range.contains(click.id))return;
  if(click.action==Action::ReceiveLight || click.action==Action::ReceiveHeart){
    receiveGift(ctx,account,click);
    return;
  }
  // All other friend actions run through the native content callback.
  if(click.action==Action::Light && get<Id>(menu,0x98)==click.id)
    sendLight(ctx,account,click.id);
}

// Retain the detail view's preview actor. The native release routine clears
// its owner and hides it; reacquiring it also resets the spawn transform.
struct Preview {
  Byte *display, *actor, *transform;
  bool ownedBy(void *menu) const {
    return display && actor && transform && ptr(display,0x1c8)==menu &&
      ptr(display,0x1c0)==actor && ptr(actor,0x18)==transform && !get<Byte>(display,0x646c);
  }
};
Preview currentPreview(void *menu){
  auto *display=ptr(ptr(ptr(menu,0x58),0xa0),0x180);
  auto *actor=ptr(display,0x1c0);
  return {display,actor,ptr(actor,0x18)};
}

Byte *localActor(void *menu){
  auto *barn=ptr(menu,8);
  return barn ? fn<Byte *(void *,bool)>(0x17ccd10)(barn,true) : nullptr;
}
void finishTrace(){
  auto &t=session.trace;
  if(t.until && t.samples)ToolkitLog("FriendStars: v13 frames=%u deltaY player=[%.3f,%.3f] preview=[%.3f,%.3f] feet=[%.3f,%.3f] scale=[%.3f,%.3f] gapXZ=[%.3f,%.3f]",
    t.samples,t.player.low,t.player.high,t.friendActor.low,t.friendActor.high,
    t.feet.low,t.feet.high,t.scale.low,t.scale.high,t.minGap,t.maxGap);
  t={};
}
void observePreview(void *menu,uint64_t now,Byte *camera){
  auto &t=session.trace;
  auto &spacing=session.spacing;
  if(!t.until && !camera)return;
  if(!session.builtDetail || session.detailMenu!=uintptr_t(menu) || !g_opts.betterFriendConstellation ||
     get<Byte>(menu,0xa8)!=0 || session.nav.phase==Navigation::Closing){finishTrace();return;}
  const auto preview=currentPreview(menu);
  if(!preview.ownedBy(menu)){finishTrace();return;}
  auto *local=localActor(menu);
  auto *player=ptr(local,0x18);
  if(!player || local==preview.actor || player==preview.transform){finishTrace();return;}
  const auto p=get<Vec4>(player,0), f=get<Vec4>(preview.transform,0);
  const float dx=f[0]-p[0], dz=f[2]-p[2];
  if(t.until){
    t.sample(p[1],f[1],get<float>(preview.transform,0x144),get<float>(preview.transform,0xc8),std::hypot(dx,dz));
    if(now>=t.until)finishTrace();
  }
  if(!camera || get<uintptr_t>(camera,0x238)!=g_base+0x204a94b ||
     get<Byte>(menu,0xf4) || session.nav.phase!=Navigation::Idle ||
     !std::isfinite(f[1]-p[1]) || std::abs(f[1]-p[1])>1.6f)return;
  auto right=get<Vec4>(camera,0x430);
  float moveX,moveZ;
  if(!spacing.step(now,dx,dz,right[0],right[2],moveX,moveZ))return;
  // The renderer reads the center; the placement helper takes a ground anchor.
  // Invert the game's center offset, not the possibly stale spawn coordinates.
  alignas(16) Vec4 offset{};
  fn<void *(void *,Vec4 *)>(0x1755c60)(preview.transform,&offset);
  alignas(16) Vec4 anchor=f;
  for(int i=0;i<3;++i){anchor[i]+=offset[i];if(!std::isfinite(anchor[i]))return;}
  anchor[0]+=moveX;anchor[2]+=moveZ;
  if(!preview.ownedBy(menu) || localActor(menu)!=local)return;
  fn<void(void *,const Vec4 *,bool)>(0x1756030)(preview.transform,&anchor,false);
  ToolkitLog("FriendStars: separated overlapping preview gapXZ=%.3f -> %.3f",std::hypot(dx,dz),std::hypot(dx+moveX,dz+moveZ));
}

// Rebind between frames, before native Update computes the camera and draws.
// Never retain a borrowed preview pointer across frames.
void updatePreview(void *menu,void *ctx,uint64_t now){
  auto &nav=session.nav;
  if(nav.phase!=Navigation::Loading)return;
  const Id target=nav.target;
  const Id previous=get<Id>(menu,0x98);
  auto *view=ptr(menu,0xd8);
  auto *account=ptr(ctx,0x1d8);
  Range range{};
  if(previous==target || previous==Id{} || !view || ptr(view,0x30)!=menu ||
     !account || ptr(menu,0)!=account || get<Byte>(menu,0xa8)!=0 ||
     !listRange(ctx,range) || !range.contains(target)){
    nav={};ToolkitLog("FriendStars: cancelled stale preview request");return;
  }
  if(nav.expired(now)){
    nav={};notice("好友资料暂不可用","Friend unavailable");return;
  }
  const auto *rec=profile(account,target);
  if(!rec || !fn<bool(void *)>(0x74f170)(view))return;
  const auto preview=currentPreview(menu);
  auto *player=localActor(menu);
  auto *playerTransform=ptr(player,0x18);
  if(!preview.ownedBy(menu) || !playerTransform || preview.actor==player ||
     preview.transform==playerTransform)return;
  auto *outfit=ptr(preview.actor,0x58);
  if(!outfit || outfit==ptr(player,0x58))return;
  // Copy before OnShow can refresh account data. Keep the standing preview's
  // proportions stable even if the incoming costume has different size values.
  alignas(16) auto costume=get<PreviewCostume>(rec,0x46c);
  if(!retainPreviewSize(costume,get<float>(outfit,0x20b0),get<float>(outfit,0x20b4)))return;
  finishTrace();
  session.trace.start(now,get<float>(playerTransform,4),get<float>(preview.transform,4),
                      get<float>(preview.transform,0x144),get<float>(preview.transform,0xc8));
  nav={};
  const auto anchor=get<Vec4>(menu,0xc0);
  const auto started=get<float>(menu,0xf8);
  const auto entered=get<Byte>(menu,0xfc);
  auto bind=[&](const Id &id){
    fn<void(void *,const Id *)>(0x5bd5a0)(view,&id);
    // OnShow -> relationship setup -> placement writes BOTH actors' poses.
    // Only skip the last step for this exact UI context and this synchronous call.
    RebindScope scope{ptr(menu,0x68),ctx};
    auto *outer=rebinding;
    rebinding=&scope;
    fn<int(void *,void *)>(0x5ba150)(menu,ctx);
    rebinding=outer;
    ToolkitLog("FriendStars: rebind skipped placement=%d",int(scope.skipped));
    // OnShow initializes these for a fresh entrance. This is the same camera.
    auto *bytes=static_cast<Byte *>(menu);
    std::memcpy(bytes+0xc0,anchor.data(),anchor.size());
    std::memcpy(bytes+0xf8,&started,sizeof started);
    bytes[0xfc]=entered;
  };
  ToolkitLog("FriendStars: refreshing owned preview");
  bind(target);
  if(get<Id>(menu,0x98)!=target || !ptr(menu,0x108) || !ptr(menu,0x118) || !preview.ownedBy(menu) ||
     ptr(preview.actor,0x58)!=outfit){
    bind(previous);notice("好友预览暂不可用","Preview unavailable");
    ToolkitLog("FriendStars: restored previous preview");return;
  }
  // Do not invoke the spawn path or recalculate the body's collision height.
  // The fourth argument suppresses the outfit size override (1726f74).
  fn<void(void *,const void *,bool,bool,const void *)>(0x1726d90)(
      outfit,costume.data(),true,false,reinterpret_cast<const void *>(g_base+0x1ed8948));
  session.spacing.arm(now);
  session.refreshed=0;session.statusUntil=0;
}

void onDetailStart(void *menu,void *ctx){
  if(!g_base || !menu || !ctx)return;
  const auto now=GetTickCount64();
  if(!g_opts.betterFriendConstellation || session.ctx!=ctx)return;
  if(session.detailMenu==uintptr_t(menu) && session.builtDetail && now-session.detailSeen<250){
    updatePreview(menu,ctx,now);
    processDetailAction(menu,ctx);
  }
  session.detailMenu=uintptr_t(menu);
}

void onDetailLayout(void *menu,void *builder,void *exitFlag,void *content){
  if(!g_base || !menu || !builder || !g_opts.betterFriendConstellation)return;
  const auto now=GetTickCount64();
  session.builtDetail=true;
  session.autoPending=false;
  session.detailSeen=now;session.detailMenu=(uintptr_t)menu;session.activity=now;
  void *main=(void *)session.mainMenu;
  void *ctx=session.ctx;
  if(!main || !ctx)return;
  void *account=ptr(ctx,0x1d8);
  Range range{};
  if(!account || !listRange(ctx,range))return;
  if(!session.rows || now-session.refreshed>=1000){
    session.rows=collect(range,account);
    session.refreshed=now;
  }
  if(session.pendingLight!=Id{}){
    if(alreadyLit(ptr(account,0x740),session.pendingLight)){
      session.pendingLight={};session.refreshed=0;
    }else if(now>=session.lightUntil){
      session.pendingLight={};notice("尚未确认点亮","Light not confirmed");
    }
  }
  const auto active=get<Id>(menu,0x98);
  auto &nav=session.nav;
  if(nav.expired(now))nav={};
  const auto view=ptr(menu,0xd8);
  const bool focused=view && fn<bool(void *)>(0x74f170)(view);
  const bool busy=nav.phase!=Navigation::Idle;
  const auto click=drawPanel(builder,session.rows,g_opts.language==1,
                             now<session.statusUntil?session.status:"",
                             session.pendingLight,busy?Id{}:active,session.receipts,focused,content,get<Byte>(menu,0xf4)!=0);
  static bool loggedDraw=false;
  if(!loggedDraw){
    loggedDraw=true;ToolkitLog("FriendStars: detail sidebar rendered, rows=%zu",session.rows?session.rows->size():0);
  }
  if(click.action==Action::LeaveManage){
    static_cast<Byte *>(menu)[0xf4]=0;
    return;
  }
  if((click.action==Action::Close || click.action==Action::Permanent) && exitFlag){
    session.receipts.clear();
    session.pending={};nav.back(now,click.action);
    if(click.action==Action::Permanent)session.returnFriend=active;
    *static_cast<Byte *>(exitFlag)=1;
    ToolkitLog("FriendStars: leaving detail, permanent=%d",int(click.action==Action::Permanent));
    return;
  }
  if(click.action==Action::Select && nav.phase!=Navigation::Closing &&
     nav.phase!=Navigation::MainReady && click.id!=active && range.contains(click.id)){
    session.pending={};nav.select(click.id,now);session.statusUntil=0;
    if(!profile(account,click.id) && !loadProfile(ctx,click.id)){
      nav={};notice("好友详情暂不可用","Friend unavailable");return;
    }
  }
  if(nav.phase==Navigation::Idle && click.action!=Action::None &&
     click.action!=Action::Select && session.pending.action==Action::None){
    session.pending=click;session.pendingUntil=now+350;
  }
}

bool signature(uintptr_t rva,const char *prefix) {
  char hex[33]{};
  const auto p=reinterpret_cast<const Byte *>(g_base+rva);
  for(int i=0;i<16;++i)std::snprintf(hex+2*i,3,"%02x",p[i]);
  return std::strcmp(hex,prefix)==0;
}
// Raw detours forward untouched arguments to each original function. The
// detail layout builder takes two additional stack arguments (a5, a6).
bool __fastcall hookAction(void *builder,void *row,uint8_t mode){
  if(mode==1)native::BeforeFriendAction(builder);
  return reinterpret_cast<decltype(&hookAction)>(actionHook.origin)(builder,row,mode);
}
void __fastcall hookCamera(Byte *camera,float fov,float blend,const char *source,bool flag){
  reinterpret_cast<decltype(&hookCamera)>(cameraHook.origin)(camera,fov,blend,source,flag);
  // Scope the capture to the live detail Update, excluding InviteOffer and
  // unrelated cameras. The game finishes calculating its focus after this call.
  if(detailFrame && source==reinterpret_cast<const char *>(g_base+0x204a94b))
    detailFrame->camera=camera;
}
void __fastcall hookMain(void *menu, void *ctx) {
  reinterpret_cast<MainBuild>(mainHook.origin)(menu, ctx);
  onMain(menu, ctx);
}
void __fastcall hookDetail(void *menu, void *ctx) {
  const bool wasVisible=session.builtDetail && session.ctx==ctx && session.detailMenu==uintptr_t(menu);
  const auto now=GetTickCount64();
  if(!wasVisible || !g_opts.betterFriendConstellation || now-session.detailSeen>=250)
    session.receipts.clear();
  if(wasVisible && (GetAsyncKeyState(VK_LBUTTON)&0x8000))session.pointerUntil=now+350;
  onDetailStart(menu, ctx);
  session.builtDetail=false;
  CameraFrame frame;
  auto *parent=detailFrame;
  detailFrame=g_opts.betterFriendConstellation && session.ctx==ctx ? &frame : nullptr;
  reinterpret_cast<DetailMenu>(detailHook.origin)(menu, ctx);
  detailFrame=parent;
  auto *cam=frame.camera;
  if(session.builtDetail && !wasVisible){session.spacing={};session.spacing.arm(now);}
  if(session.trace.until || session.builtDetail)observePreview(menu,now,cam);
  if(session.builtDetail && cam && session.nav.phase!=Navigation::Closing &&
     get<Byte>(menu,0xa8)==0 && get<Byte>(cam,0x424)==1 &&
     get<uintptr_t>(cam,0x238)==g_base+0x204a94b){
    auto focus=get<Vec4>(cam,0x4a0);
    if(frameFriends(focus,get<Vec4>(cam,0x460),get<Vec4>(cam,0x430),get<float>(cam,0x27c)))
      std::memcpy(cam+0x4a0,focus.data(),sizeof focus);
  }
  if(!g_opts.betterFriendConstellation || session.ctx!=ctx || session.builtDetail ||
     session.detailMenu!=uintptr_t(menu))return;
  // Blank-space Back is handled by the game outside the sidebar. Require a
  // real dismissal, not a layout skipped during a dialog or profile refresh.
  const bool outside=wasVisible && now<=session.pointerUntil && get<Id>(menu,0x98)==Id{};
  if(session.nav.phase==Navigation::Closing || outside){
    session.pending={};session.pointerUntil=0;
    session.nav.detailHidden(now,outside);
    ToolkitLog("FriendStars: detail hidden, outside=%d",int(outside));
  }
}
void __fastcall hookLayout(void *menu, void *builder, void *a3, void *a4, void *a5, void *a6) {
  if(g_opts.betterFriendConstellation && session.mainMenu && session.ctx &&
     session.detailMenu==uintptr_t(menu)){
    // Only consume the known inline UiConstellationFriendMenu callback. The
    // game's layout normally invokes it at 5c4659 and destroys it at 5c4bea.
    auto *content=ptr(a6,0x38);
    if(content && content==a6 && ptr(content,0)==reinterpret_cast<Byte *>(g_base+0x1ee50f0) &&
       ptr(content,8)==menu && ptr(content,0x20)==a5 && ptr(ptr(content,0x28),0)==session.ctx &&
       ptr(content,0x30) && get<uintptr_t>(ptr(content,0),0x10)==g_base+0x5c5720){
      onDetailLayout(menu,builder,a4,content);
      using Destroy=void(__fastcall *)(void *,bool);
      get<Destroy>(ptr(content,0),0x20)(content,false);
      std::memset(content+0x38,0,sizeof(void *));
      return;
    }
  }
  reinterpret_cast<DetailLayout>(layoutHook.origin)(menu, builder, a3, a4, a5, a6);
}
} // namespace
void install(){
  if(!g_base || installed)return;
  // If only the optional native history layout changed, keep the existing
  // star panel available. With no matching history, default is name order.
  recentLookupAvailable=signature(0x1ac3660,"554881ecc0000000488dac2480000000") &&
     signature(0x1ac3624,"8b91582e00008b815c2e0000448d4001") &&
     signature(0x1ac36cc,"4489c84869c0b80000004801c84883c0") &&
     signature(0x1a3c9b0,"488b86d8010000488b4818c4c1781006") &&
     signature(0x17f9047,"4169cce803000048894c24404189c4c5") &&
     signature(0x17f9244,"488b442440498985980000004180bda8");
  if(!signature(0x591b90,"554157415641554154565753b8081b00") ||
     !signature(0x5bb390,"554157415641554154565753b8e81a00") ||
     !signature(0x5c3c60,"554157415641545657534881ecb00500") ||
     !signature(0x1aad750,"554883ec10488d6c2410c5f857c0c5f8") ||
     !signature(0x1b26a70,"555657534883ec58488d6c24504489cb") ||
     !signature(0xf93b40,"5541574156415541545657534881ec48") ||
     !signature(0x1aaf660,"554889e54889c88b89800100004885c9") ||
     !signature(0x1a871f0,"5541565657534881ec90000000488dac") ||
     !signature(0x1a879e0,"554889e5448b81a09201004d85c07441") ||
     !signature(0x1a89830,"554889e5488b05b592f4005dc3cccccc") ||
     !signature(0xa93474,"488b0b48894848c4c1781007c5f81140") ||
     !signature(0xa93484,"384889c1e853e07e004889bdd8080000") ||
     !signature(0x4695c0,"5541574156415541545657534881ec28") ||
     !signature(0x46afdd,"4c8d8dc40900004c89f94c89f24531c0") ||
     !signature(0x57ea50,"5541574156415541545657534881eca8") ||
     !signature(0x5801a6,"e8a5e8ffff4584f60f8495190000803d") ||
     !signature(0x2fa220,"5541565657534883ec30488d6c243048") ||
     !signature(0x1ab05e0,"554889e5488b05e53af2005dc3cccccc") ||
     !signature(0x59d130,"5541574156415541545657534881eca8") ||
     !signature(0x5b1e20,"55415741565657534883ec48488d6c24") ||
     !signature(0x5bb552,"c5fc10876c040000c5fc108f8c040000") ||
     !signature(0x17ccd10,"554889e580b9e0b80000017511488d41") ||
     !signature(0x1726d90,"5541574156415541545657534883ec28") ||
     !signature(0x1767c26,"488b4e58488d05170d77004889442420") ||
     !signature(0x1726f74,"84db7430c5fa104774488b46084885c0") ||
     !signature(0x1726fad,"c5fa104778c5fa5f05c2d97100c5fa5d") ||
     !signature(0x1727099,"c5f81386b02000000f8429ffffff0fb6") ||
     !signature(0x95e440,"5556574881ecc0000000488dac248000") ||
     !signature(0x95e7f5,"4889f94889f2e840fcffffc68708b505") ||
     !signature(0x5ba1dc,"4889dae88c453a000fb686a800000083") ||
     !signature(0x95e4a2,"c5f82900488b8640b50500488b481848") ||
     !signature(0x95e4d2,"c5f82900488b8610b50500488b7818c5") ||
     !signature(0x1755c60,"554889e54889d0c5fa1081c8000000c4") ||
     !signature(0x1756030,"554889e5c681440d00000048c7811001") ||
     !signature(0x1756057,"c5f82802c5f8298140010000c5fa1081") ||
     !signature(0x1aade80,"555657534883ec28488d6c2420803d1c") ||
     !signature(0x1aadce0,"554881ecb0000000488dac2480000000") ||
     !signature(0xedbdc0,"554889e5448b81cc0000004d85c07435") ||
     !signature(0xa94fc0,"4889d94489e2e8158d0101c5f81007c5") ||
     !signature(0xf93100,"555657534883ec58488d6c24504489c3") ||
     !signature(0x5c5925,"e8d6d79c004c89f9e81eb0bcff49ffc6") ||
     !signature(0x1d4b40,"554889e50fb64530c5fa11897c020000") ||
     !signature(0x5bbc32,"4c8d0d12eda801c5fa100d9b9192014c") ||
     !signature(0x5bbe5d,"c44178299ea00400006641c786240400") ||
     !signature(0x2f6300,"5556574881ec00060000488dac248000") ||
     !signature(0x2dc590,"555657534883ec38488d6c2430e8ce00") ||
     !signature(0x469110,"554157415641545657534883ec50488d") ||
     !signature(0x2dd470,"5541565657534883ec30488d6c243048") ||
     !signature(0x5bd5a0,"554889e5488b4130c5f81002c5f81180") ||
     !signature(0x5ba150,"5541565657534881ecb0000000488dac") ||
     !signature(0x7b3160,"5541574156415541545657534881ecb8") ||
     !signature(0x755a80,"554883ec50488d6c245041b8e2c92e76") ||
     !signature(0x755cf0,"5541565657534883ec50488d6c245041") ||
     !signature(0x585e20,"5541574156415541545657534881ece8") ||
     !signature(0x595fc4,"c74424280d000000c644242003c5fa10") ||
     !signature(0x596102,"488b46544889465c8956544889f1488b") ||
     !signature(0x5b1ad0,"555657534881ec98000000488dac2480") ||
     !signature(0x300de0,"5541565657534883ec30488d6c243048") ||
     !signature(0x364df0,"5541565657534883ec40488d6c244048") ||
     !signature(0x5c5720,"554889e54883c1085de902000000cccc") ||
     !signature(0x5c5730,"55415741564154565753b800160000e8") ||
     !signature(0x5c7a30,"5541574156415541545657534881ec18") ||
     !signature(0x5bd325,"48894c242848894424204c8d8ddf1900") ||
     !signature(0x5c4645,"498b4c24384885c90f844a060000488b") ||
     !signature(0x5c4bd7,"498b4c24384885c974154c39e10f95c2") ||
     !signature(0x5c3e64,"4c8db3f4000000440fb683f40000004c") ||
     !signature(0x190950,"554881ec90000000488dac2480000000") ||
     !signature(0x74f170,"554883ec50488d6c2450488b056f4fe6") ||
     !signature(0x1a87980,"5541565657534883ec40488d6c244044") ||
     !signature(0x1a89350,"554889e5488b051597f4005dc3cccccc") ||
     !signature(0x11e3de4,"488b4c2460c5f81001c5f8114038c640") ||
     get<uint16_t>(reinterpret_cast<void *>(g_base+0x11e3df4),0)!=0x0648 ||
     !signature(0x1575b10,"5556574883ec40488d6c24404889d648") ||
     !signature(0x7b30b0,"555657534883ec68488d6c24604c89c7") ||
     !signature(0x1db930,"554157415641545657534881ec000100") ||
     !signature(0x79f4d0,"5556574881ece0060000488dac248000") ||
     !signature(0x79f650,"5541565657534881ecd0040000488dac") ||
     !signature(0x7aad80,"5541574156415541545657534881ec08") ||
     !signature(0x2f51f0,"55564883ec48488d6c24404889cec601") ||
     !signature(0x18ce00,"5556574881ecc0000000488dac248000") ||
     !signature(0x753cb0,"555657534883ec58488d6c245041b891") ||
     !signature(0x2fc11f,"c5fa1007c5fa1186ac000000804e3208") ||
     !signature(0x5f3e59,"0fb607884651804e30024889f04883c4") ||
     !signature(0x3061df,"c5fa1007c5fa1186a0020000804e3b08") ||
     !signature(0xf9bfd0,"554889e5488b41100fb651184889c15d") ||
     !signature(0x595b2b,"089e9604000074524889f14c89eae892") ||
     !signature(0x195850,"55415741565657534881ece800000048") ||
     !signature(0x18d420,"554881ec30010000488dac2480000000") ||
     !signature(0x18db50,"55564881ecc8000000488dac24800000")){
    ToolkitLog("FriendStars: incompatible version, native views retained");return;
  }
  mainHook.fn=(void *)(g_base+0x591b90);mainHook.detour=(void *)hookMain;
  detailHook.fn=(void *)(g_base+0x5bb390);detailHook.detour=(void *)hookDetail;
  layoutHook.fn=(void *)(g_base+0x5c3c60);layoutHook.detour=(void *)hookLayout;
  actionHook.fn=(void *)(g_base+0xf93100);actionHook.detour=(void *)hookAction;
  cameraHook.fn=(void *)(g_base+0x1d4b40);cameraHook.detour=(void *)hookCamera;
  placementHook.fn=(void *)(g_base+0x95e440);placementHook.detour=(void *)hookPlacement;
  HTAsmFunction *hooks[]={&placementHook,&actionHook,&cameraHook,&layoutHook,&detailHook,&mainHook};
  for(auto *hook:hooks){
    if(HTAsmHookCreate(g_hModule,hook)!=HT_SUCCESS || !hook->origin){
      ToolkitLog("FriendStars: failed to create %s",hook->name);return;
    }
  }
  size_t enabled=0;
  for(auto *hook:hooks){
    if(HTAsmHookEnable(g_hModule,hook->fn)!=HT_SUCCESS){
      while(enabled)HTAsmHookDisable(g_hModule,hooks[--enabled]->fn);
      ToolkitLog("FriendStars: failed to enable %s",hook->name);return;
    }
    ++enabled;
  }
  installed=true;
  ToolkitLog("FriendStars: Tgui v16 default meeting order enabled=%d nativeHistory=%d",
             int(g_opts.betterFriendConstellation),int(recentLookupAvailable));
}
void remove(){
  if(!installed)return;
  HTAsmHookDisable(g_hModule,mainHook.fn);
  HTAsmHookDisable(g_hModule,detailHook.fn);
  HTAsmHookDisable(g_hModule,layoutHook.fn);
  HTAsmHookDisable(g_hModule,cameraHook.fn);
  HTAsmHookDisable(g_hModule,actionHook.fn);
  HTAsmHookDisable(g_hModule,placementHook.fn);
  installed=false;reset();
}
} // namespace stars
