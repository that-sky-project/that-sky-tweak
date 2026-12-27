// UiConstellationFriendMenu: input, scrolling and drawing all use the native view.
#include "friend_filter.h"
#include "friend_receipts.h"
#include "nativepage.h"
#include <cstdio>

namespace stars {
namespace {
struct Panel {
  std::shared_ptr<const Roster> source;
  std::vector<size_t> indices;
  std::string query;
  int category=All, order=defaultOrder;
  bool dirty=true, english=false;
  unsigned revision=0;
  PanelKeys keys;
  void changed(){dirty=true;++revision;}
  void selectTab(int next){if(category!=next){category=next;changed();}}
} ui;

constexpr uintptr_t groups[]={0x26961c8,0x26b6588,0x269c488,0x26b6e08,0x269d688};
constexpr uintptr_t flameIcon=0x2695f88, backIcon=0x2693308;
constexpr uintptr_t searchIcon=0x2693408; // UiMenuBadgePen (native TextEdit)
constexpr uintptr_t sortIcon=0x269b148, closeIcon=0x269e9c8;
constexpr float panelWidth=386, inset=14, contentWidth=panelWidth-2*inset;
constexpr float toolsRight=panelWidth+10, toolsWidth=216;
constexpr float backdropWidth=toolsRight+toolsWidth+10;
constexpr float tabWidth=46, tabStep=56, listTop=108;
static_assert(42+(CategoryCount-1)*tabStep+tabWidth<=panelWidth-71);
struct AbsStack {
  void *builder;
  const char *id;
  bool valid;
  AbsStack(void *b,const char *name,float right,float top,float width)
    :builder(b),id(name),valid(native::BeginAbsStack(b,name,right,top,width)){}
  ~AbsStack(){if(valid)native::EndStack(builder,id);}
  AbsStack(const AbsStack&)=delete;
};
std::string label(const std::wstring &w, size_t limit){
  auto text=w.substr(0,limit);
  if(!text.empty() && IS_HIGH_SURROGATE(text.back()))text.pop_back();
  for(auto &c:text)if(c==L'<')c=L'＜';else if(c==L'>')c=L'＞';
  const int n=WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
  std::string s(n,0);
  if(n)WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),s.data(),n,nullptr,nullptr);
  return s+(w.size()>limit?"…":"");
}
uint64_t key(const Id &id){
  uint64_t v=14695981039346656037ULL;
  for(auto c:id)v=(v^c)*1099511628211ULL;
  return v;
}
}

void resetPanel(){ui=Panel{};}
Click drawPanel(void *builder,const std::shared_ptr<const Roster>& rows,bool en,
                const char *status,const Id &pendingLight,const Id &activeDetail,
                ReceiptBatch &receipts,bool focused,void *nativeContent,bool managing){
  auto tr=[en](const char *cn,const char *english){return en?english:cn;};
  const char *sorts[]={tr("默认排序","Default"),tr("名字↑","A-Z"),tr("名字↓","Z-A"),
                       tr("最近添加","Newest"),tr("最早添加","Oldest")};
  static_assert(sizeof sorts/sizeof *sorts==OrderCount);
  if(!native::BeginPanel(builder,"StarSidePanel",0,0,backdropWidth,100))return {};
  native::EndStack(builder,"StarSidePanel");
  native::TabStrip(builder,panelWidth);
  constexpr float sortWidth=120, searchWidth=contentWidth-sortWidth-8;
  bool editing=false;
  {
    AbsStack slot(builder,"StarSearchSlot",inset+sortWidth+8,54,searchWidth);
    const auto previous=ui.query;
    if(slot.valid)editing=native::SearchField(builder,tr("搜索好友","Search friends"),searchIcon,searchWidth,ui.query);
    if(previous!=ui.query)ui.changed();
  }
  DWORD pid=0;
  GetWindowThreadProcessId(GetForegroundWindow(),&pid);
  auto down=[](int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;};
  const bool foreground=focused && pid==GetCurrentProcessId();
  const unsigned held=foreground ? unsigned(down('Z')) | (unsigned(down('C'))<<1) |
                                      (unsigned(down(VK_ESCAPE))<<2) | (unsigned(down('X'))<<3) : 0;
  const bool enabled=foreground && !editing && !down(VK_CONTROL) && !down(VK_MENU);
  const unsigned keys=ui.keys.pressed(held,enabled);
  if(keys&4)return {{},managing?Action::LeaveManage:Action::Close};
  // Center in the uncovered scene: (viewport width - backdrop width) / 2.
  const bool switchPage=native::PermanentButton(builder,backdropWidth*0.5f);
  if(enabled && (switchPage || (keys&8)))return {activeDetail,Action::Permanent};
  if((held&3)!=3)ui.selectTab(stepCategory(ui.category,keys));
  static const char *tabs[]={"StarCatAll","StarCatFav","StarCatLive","StarCatLight","StarCatHeart"};
  for(int c=0;c<CategoryCount;++c){
    const float right=panelWidth-42-tabWidth-c*tabStep;
    AbsStack slot(builder,tabs[c],right,4,tabWidth);
    if(slot.valid && native::EmoteTab(builder,tabs[c],groups[c],tabWidth,c==ui.category))ui.selectTab(c);
  }
  {
    AbsStack slot(builder,"StarCloseSlot",4,4,40);
    if(slot.valid && native::FriendButton(builder,"StarClose",nullptr,closeIcon,40,false))return {{},Action::Close};
  }
  {
    AbsStack slot(builder,"StarSortSlot",inset,54,sortWidth);
    if(slot.valid && native::Button(builder,"StarSideSort",sorts[ui.order],sortIcon,sortWidth)){
      ui.order=(ui.order+1)%OrderCount;ui.changed();
    }
  }
  if(ui.dirty || ui.source!=rows || ui.english!=en){
    ui.source=rows;ui.english=en;ui.dirty=false;
    ui.indices=visibleRows(*rows,ui.category,ui.order,ui.query.c_str(),en);
  }
  const Friend *selected=detailFriend(*rows,activeDetail);
  const bool giftTab=ui.category==Lights || ui.category==Hearts;
  if(giftTab){
    const bool heart=ui.category==Hearts;
    const Action kind=heart?Action::ReceiveHeart:Action::ReceiveLight;
    const bool running=receipts.active();
    const bool available=focused && !running && std::any_of(ui.indices.begin(),ui.indices.end(),
      [&](size_t i){return claimable((*rows)[i],kind)!=0;});
    std::string caption=heart?tr("一键收爱心","Collect all hearts"):tr("一键收心火","Collect all light");
    if(running && receipts.items.front().action==kind){
      caption=tr("领取中 ","Collecting ")+std::to_string(receipts.cursor)+"/"+std::to_string(receipts.items.size());
    }
    AbsStack slot(builder,"StarCollectSlot",inset+4,listTop,contentWidth-8);
    if(slot.valid && native::Button(builder,heart?"StarCollectHearts":"StarCollectLights",
         caption.c_str(),groups[ui.category],contentWidth-8,available) && available)
      receipts.start(*rows,ui.indices,kind);
  }
  Click result{};
  {
    AbsStack list(builder,"StarSideListColumn",inset-4,listTop+(giftTab?native::FriendRowPitch:0),contentWidth+8);
    if(list.valid && ui.indices.empty()){
      native::Caption(builder,"StarSideEmpty",ui.query.empty()?tr("暂无好友","No friends"):tr("无匹配好友","No matches"));
    }else if(list.valid){
      char scroll[40];std::snprintf(scroll,sizeof scroll,"StarSideList_%u",ui.revision);
      const size_t maxRows=giftTab?9:10;
      const float height=6+native::FriendRowPitch*float((std::min)(ui.indices.size(),maxRows));
      if(native::BeginScroll(builder,scroll,height)){
        for(auto i:ui.indices){
          const auto &f=(*rows)[i];
          const bool active=f.id==activeDetail;
          char id[44];std::snprintf(id,sizeof id,"StarRow_%016llX",(unsigned long long)key(f.id));
          const std::string title=f.wide.empty()?tr("未命名好友","Unnamed"):label(f.wide,16);
          const auto press=native::FriendRow(builder,id,title.c_str(),contentWidth-8,active,
                                             int(i),starFlags(f));
          if(result.action==Action::None && focused){
            if(press==native::RowPress::Star && f.light){
              if(!receipts.active() && claimable(f,Action::ReceiveLight))result={f.id,Action::ReceiveLight,f.incomingLight};
            }else if(press!=native::RowPress::None && !active)result={f.id,Action::Select};
          }
        }
        native::EndStack(builder,"StarSideListEnd");
      }
    }
  }
  if(selected){
    const auto token=(unsigned long long)key(selected->id);
    char id[48];
    std::snprintf(id,sizeof id,"StarTools_%016llX_%d",token,int(managing));
    const bool sent=selected->lit, pending=selected->id==pendingLight;
    const bool available=managing || (!sent && pendingLight==Id{});
    const char *name=managing?tr("返回好友功能","Back to friend"):sent?tr("已点亮","Lit"):
                     pending?tr("发送中","Sending"):tr("送心火","Light");
    if(nativeContent && result.action==Action::None &&
       native::FriendActions(builder,nativeContent,id,toolsRight,toolsWidth,name,
                             managing?backIcon:flameIcon,available) && available)
      result={selected->id,managing?Action::LeaveManage:Action::Light};
  }
  if(status && *status){
    AbsStack feedback(builder,"StarStatusSlot",inset,614,contentWidth);
    if(feedback.valid)native::Caption(builder,"StarSideStatus",status);
  }
  return result;
}
} // namespace stars
