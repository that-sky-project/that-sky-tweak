// Link with src/friend_panel.cpp instead of nativepage.cpp. No game or events.
#include "friend_filter.h"
#include "friend_receipts.h"
#include "nativepage.h"
#include <cassert>
#include <cstdio>
using namespace stars;
namespace {
std::string click, query, sortLabel;
int firstRow=-1;
native::RowPress hit{};
int depth, visible, actions, selected;
uint8_t flags;
float height, panelWidth, listY, collectY;
std::string collectLabel;
bool collectEnabled;
ReceiptBatch receipts;
}
namespace native {
bool BeginPanel(void*,const char*,float,float,float w,float){panelWidth=w;++depth;return true;}
bool BeginAbsStack(void*,const char*id,float,float top,float,bool,int){
  if(std::string(id)=="StarSideListColumn")listY=top;
  if(std::string(id)=="StarCollectSlot")collectY=top;
  ++depth;return true;
}
bool BeginScroll(void*,const char*,float h){height=h;++depth;return true;}
void EndStack(void*,const char*){assert(--depth>=0);}
void TabStrip(void*,float){}
bool SearchField(void*,const char*,uintptr_t icon,float width,std::string &s){
  assert(icon==0x2693408 && width==230); // UiMenuBadgePen, unchanged native edit area
  s=query;return false;
}
bool EmoteTab(void*,const char *id,uintptr_t,float,bool){return click==id;}
bool FriendButton(void*,const char *id,const char*,uintptr_t,float,bool){return click==id;}
bool PermanentButton(void*,float shiftLeft){
  assert(shiftLeft>0 && shiftLeft*2==panelWidth);
  return click=="switch";
}
bool FriendActions(void*,void *content,const char*,float right,float width,const char *label,uintptr_t,bool enabled){
  assert(content && right>=386 && right+width<=panelWidth && width>0);++actions;
  assert(std::string(label)=="送心火" || std::string(label)=="返回好友功能" || std::string(label)=="已点亮");
  return enabled && click=="quick";
}
bool Button(void*,const char *id,const char*label,uintptr_t,float,bool enabled){
  if(std::string(id)=="StarSideSort")sortLabel=label;
  if(std::string(id).find("StarCollect")==0){collectLabel=label;collectEnabled=enabled;}
  return enabled && click==id;
}
RowPress FriendRow(void*,const char*,const char*,float,bool active,int index,uint8_t state){
  if(!visible)firstRow=index;
  ++visible;if(active)++selected;
  if(index!=1)return RowPress::None;
  flags=state;return hit;
}
void Caption(void*,const char*,const char*){}
}
int main(){
  auto rows=std::make_shared<Roster>(55);
  for(size_t i=0;i<rows->size();++i){auto &f=(*rows)[i];f.id[0]=i+1;f.wide=std::to_wstring(i+1);f.online=i>=1 && i<=3;}
  auto &f=(*rows)[1];f.light=f.heart=true;f.incomingLight=1234;
  Id shown=(*rows)[0].id;
  auto frame=[&](std::string button="",native::RowPress row=native::RowPress::None){
    visible=selected=actions=depth=0;height=0;click=button;hit=row;
    collectLabel.clear();collectEnabled=false;collectY=listY=0;
    auto result=drawPanel(nullptr,rows,false,"",{},shown,receipts,true,&actions);
    assert(!depth && panelWidth==622);
    assert(collectLabel.empty()?listY==108:(collectY==108 && listY==158));
    assert(height==(visible?6+50*(std::min)(visible,collectLabel.empty()?10:9):0));
    return result;
  };
  (*rows)[3].lastMet=1700000001000ULL;
  assert(frame().action==Action::None && visible==55 && selected==1);
  assert(sortLabel=="默认排序" && firstRow==3);
  for(const char *next:{"名字↑","名字↓","最近添加","最早添加","默认排序"}){
    assert(frame("StarSideSort").action==Action::None);
    assert(frame().action==Action::None && sortLabel==next && selected==1);
  }
  assert(firstRow==3);
  assert(frame("StarCatLive").action==Action::None && visible==3 && selected==0 && actions==1);
  auto light=frame("quick");assert(light.action==Action::Light && light.id==shown);
  assert(drawPanel(nullptr,rows,false,"",{},shown,receipts,false,&actions,true).action==Action::LeaveManage);
  assert(frame("StarCatFav").action==Action::None && !visible && actions==1);
  rows=std::make_shared<Roster>(*rows);
  (*rows)[3].favorite=true;
  assert(frame().action==Action::None && visible==1 && selected==0 && actions==1);
  (*rows)[0].lit=true;
  assert(frame("quick").action==Action::None && actions==1);
  auto &live=(*rows)[1];
  assert(frame("StarCatLight").action==Action::None && visible==1 && (flags&4) && !(flags&8));
  assert(collectLabel=="一键收心火" && collectEnabled && !receipts.active());
  assert(frame("StarCollectLights").action==Action::None && receipts.active());
  assert(frame("StarCollectLights").action==Action::None && !collectEnabled);
  auto one=receipts.take(100);
  assert(one.action==Action::ReceiveLight && one.id==live.id && one.gift==1234 && !receipts.active());
  assert(frame("StarSideSort").action==Action::None && !selected);
  auto press=[&](native::RowPress row){
    hit=row;click.clear();return drawPanel(nullptr,rows,false,"",{},shown,receipts,true);
  };
  auto take=press(native::RowPress::Star);
  assert(take.action==Action::ReceiveLight && take.id==live.id && take.gift==1234);
  auto pick=press(native::RowPress::Name);
  assert(pick.action==Action::Select && pick.id==live.id && !pick.gift);
  live.receiving=true;assert(press(native::RowPress::Star).action==Action::None);
  live.receiving=live.light=false;live.incomingLight=0;
  assert(frame("StarCatHeart").action==Action::None && (flags&8));
  assert(collectLabel=="一键收爱心" && !collectEnabled); // stale heart badge
  assert(press(native::RowPress::Star).action!=Action::ReceiveLight);
  live.incomingHeart=987;
  assert(frame("StarCollectHearts").action==Action::None && receipts.active());
  auto heart=receipts.take(500);
  assert(heart.action==Action::ReceiveHeart && heart.id==live.id && heart.gift==987);
  query="nothing";assert(frame().action==Action::None && !visible && actions==1 && !collectEnabled);
  query.clear();assert(frame("StarCatAll").action==Action::None && selected==1 && collectLabel.empty());
  puts("PASS: retained subject, star, light and heart batches, layout and disabled states");
}
