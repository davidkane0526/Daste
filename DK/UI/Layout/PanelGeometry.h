#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
namespace dk {
struct PanelRect {
 float left=0,top=0,right=0,bottom=0;
 bool contains(float x,float y)const noexcept{return x>=left&&x<right&&y>=top&&y<bottom;}
};
struct PanelGeometry {
 bool compact=false;
 float cardTop=66,cardBottom=334,footerTop=350,divider=55;
 bool showTarget=false;
 // Docked side panel: cards run downwards inside [columnLeft,columnRight].
 bool vertical=false;
 float columnLeft=0,columnRight=0;
 PanelRect logo,search,footerStatus,footerTarget,prev,next;
 std::array<PanelRect,5> tabs{};
 explicit PanelGeometry(float width,float height=386.f) noexcept {
  width=(std::max)(0.f,width);compact=width<930.f;columnRight=width;
  cardBottom=(std::max)(130.f,height-52.f);footerTop=cardBottom+16.f;
  prev={width-108,footerTop,width-64,footerTop+26};next={width-58,footerTop,width-14,footerTop+26};
  showTarget=width>=620;footerTarget={width-278,footerTop,width-120,footerTop+26};
  footerStatus={16,footerTop,(std::max)(16.f,showTarget?footerTarget.left-12:prev.left-12),footerTop+26};
  logo={16,12,105,46};
  if(!compact){
   constexpr float start=112,step=108;
   for(std::size_t i=0;i<tabs.size();++i)tabs[i]={start+i*step,12,start+(i+1)*step-6,46};
   search={width-266,13,width-16,47};
  }else{
   search={110,13,(std::max)(111.f,width-16),47};
   float step=(std::max)(0.f,width-32)/5;
   for(std::size_t i=0;i<tabs.size();++i){float x=16+float(i)*step;tabs[i]={x,53,(std::max)(x,x+step-4),85};}
   divider=94;cardTop=104;
  }
 }
 // Side panel. left is where the history column starts inside the window; it is
 // not zero while the preview pane is open on a right-docked panel.
 static PanelGeometry side(float left,float width,float height) noexcept {
  PanelGeometry g(width,height);
  width=(std::max)(0.f,width);
  const float right=left+width,l=left+sideInset,r=(std::max)(l,right-sideInset);
  g.vertical=true;g.compact=true;g.showTarget=false;g.columnLeft=left;g.columnRight=right;
  g.logo={};g.footerTarget={};
  g.search={l,12,(std::max)(l,r-48),52};
  g.tabs[4]={(std::max)(l,r-40),12,r,52};
  const float step=(r-l)/4;
  for(std::size_t i=0;i<4;++i){const float x=l+float(i)*step;g.tabs[i]={x,60,(std::max)(x,x+step-(i<3?4.f:0.f)),94};}
  g.divider=98;g.cardTop=104;
  g.cardBottom=(std::max)(g.cardTop+1,height-44);g.footerTop=(std::max)(g.cardBottom,height-38);
  const float top=g.footerTop+6,bottom=top+26;
  g.next={r-44,top,r,bottom};g.prev={r-94,top,r-50,bottom};
  g.footerStatus={l+2,top,(std::max)(l+2,g.prev.left-8),bottom};
  return g;
 }
 static constexpr float sideInset=12.f;
 PanelRect cardSlot(float offset,float extent)const noexcept{return {columnLeft+sideInset,cardTop+offset,columnRight-sideInset,cardTop+offset+extent};}
 int tabAt(float x,float y)const noexcept {for(std::size_t i=0;i<tabs.size();++i)if(tabs[i].contains(x,y))return static_cast<int>(i);return -1;}
};
// Preview paint, pointer dispatch and accessibility share these exact bounds.
// Action indices match the panel preview command contract.
struct PreviewToolbar {
 bool compact=false,editing=false,hasEditor=false;
 PanelRect title{};
 std::array<PanelRect,5> actions{};
 // `widths` are content-measured button widths (ink + derived padding,
 // floored at the design base) for actions 0..4; zero keeps the legacy
 // equal split. When the measured widths do not fit, they shrink
 // proportionally and the labels trim, as before.
 PreviewToolbar(float width,bool edit,bool editor,
                std::array<float,5> widths={}) noexcept:editing(edit),hasEditor(editor){
  width=(std::max)(0.f,width);
  compact=width<(editing&&hasEditor?760.f:640.f);
  const float edge=12.f,gap=6.f,backWidth=compact?34.f:(widths[0]>0.f?widths[0]:142.f);
  const float backRight=(std::min)(width-edge,edge+backWidth);
  actions[0]={edge,12.f,(std::max)(edge,backRight),44.f};
  float right=(std::max)(edge,width-edge);
  if(hasEditor){
   const int count=editing?3:2;
   const float available=(std::max)(0.f,right-backRight-gap*count);
   const int order[3]={editing?2:1,3,4};
   float desired[3]={},total=0.f;
   for(int i=0;i<count;++i){
    const int action=i==0?order[0]:i==1?(editing?3:4):4;
    desired[i]=widths[action]>0.f?widths[action]:108.f;total+=desired[i];
   }
   const float shrink=total>available&&total>0.f?available/total:1.f;
   int placed=0;
   auto place=[&](int action){
    const float buttonWidth=desired[placed++]*shrink;
    actions[action]={right-buttonWidth,12.f,right,44.f};right-=buttonWidth+gap;
   };
   place(editing?2:1);if(editing)place(3);place(4);
  }
  title=compact?PanelRect{edge,46.f,(std::max)(edge,width-edge),66.f}:
      PanelRect{backRight+gap,12.f,(std::max)(backRight+gap,right-gap),44.f};
 }
 bool visible(int action)const noexcept{return action>=0&&action<5&&actions[action].right>actions[action].left;}
 int at(float x,float y)const noexcept{
  for(int i=0;i<5;++i)if(visible(i)&&actions[i].contains(x,y))return i;
  return -1;
 }
};
inline int panelHeightPixels(int available,int monitorHeight,unsigned dpi,int dip)noexcept{if(available<=0)return 0;double scale=(dpi?dpi:96)/96.0;auto requested=dip?int(dip*scale+.5):monitorHeight/3;return (std::min)(available,(std::max)(int(240*scale+.5),requested));}
// Where the history panel is attached. Values are stored in the profile.
enum class PanelDock {bottom=0,left=1,right=2};
inline constexpr int sideWidthDefault=380,sideWidthMin=320,sideWidthMax=480;
inline constexpr float sidePreviewWidth=520.f;
struct PixelRect {int left=0,top=0,right=0,bottom=0;};
// Full work-area height with an 8 DIP margin. extraDip widens the panel inwards.
inline PixelRect sidePanelBounds(PixelRect area,unsigned dpi,int widthDip,int extraDip,bool left)noexcept{
 const double scale=(dpi?dpi:96)/96.0;auto px=[&](int dip){return int(dip*scale+.5);};
 const int margin=px(8),room=(std::max)(1,area.right-area.left-2*margin);
 const int width=(std::min)(room,px((std::max)(sideWidthMin,(std::min)(sideWidthMax,widthDip))+(std::max)(0,extraDip)));
 const int top=area.top+margin,bottom=(std::max)(top+1,area.bottom-margin);
 return left?PixelRect{area.left+margin,top,area.left+margin+width,bottom}:PixelRect{area.right-margin-width,top,area.right-margin,bottom};
}
// Favorite (1) and pin (2) buttons of a side-panel row, shared by paint, hit
// testing and accessibility. Tall cards keep them in the header line.
inline PanelRect sideCardButton(PanelRect card,int button,bool tall)noexcept{
 const float right=card.right-(tall?8.f:36.f)-(button==1?28.f:0.f),middle=tall?card.top+22.f:(card.top+card.bottom)/2;
 return {right-28.f,middle-14.f,right,middle+14.f};
}
inline PanelRect searchBounds(PanelRect full,float progress)noexcept{auto width=full.right-full.left;auto collapsed=(std::min)(width,92.f);full.left=full.right-collapsed-(width-collapsed)*(std::max)(0.f,(std::min)(1.f,progress));return full;}
// Shared settings paint/hit-test geometry, flush to the same left inset as history.
struct SettingsGeometry{
 float usable,edge,rowHeight,rowGap,top,contentLeft,contentWidth,tabStep;int columns=2;bool sidebar;int rows=3;float lead=0;
 explicit SettingsGeometry(float w,float maxWidth=1800,float height=58,float gap=19,float panelHeight=386,int rowCount=3,bool single=false,float leadHeight=0)noexcept:
  // settings.maxWidth caps the usable width (centred when capped) and
  // settings.rowGap is honoured as written; both used to be silently
  // ignored/clamped to 5, so the UI style token lied about the layout.
  usable((std::max)(0.f,(std::min)(w-32.f,maxWidth>0.f?maxWidth:w))),
  edge((std::max)(16.f,(w-usable)/2)),
  rowHeight(w<930?(std::min)(height,48.f):height),rowGap((std::max)(0.f,gap)),top(w<930?142.f:77.f),
  contentLeft(edge),contentWidth(usable),tabStep((std::clamp)((panelHeight-top-48.f)/4.f,28.f,46.f)),sidebar(w>=930&&usable>=820),rows((std::max)(1,rowCount)){
  rowHeight=(std::min)(rowHeight,(std::max)(24.f,(panelHeight-top-20-(rows-1)*rowGap)/rows));
  if(sidebar){contentLeft+=180;contentWidth-=180;}
  if(single){
   // One column for the docked side panel; lead is the taller first tile.
   columns=1;lead=leadHeight;top=150.f;edge=contentLeft=PanelGeometry::sideInset;usable=contentWidth=(std::max)(0.f,w-2*edge);
   const int plain=(std::max)(1,rows-(lead>0?1:0));
   rowHeight=(std::min)(48.f,(std::max)(24.f,(panelHeight-top-20-(lead>0?lead+12:0)-(plain-1)*rowGap)/plain));
  }
 }
 int groups()const noexcept{return columns==1&&lead<=0?1:2;}
 PanelRect tile(int i)const noexcept{
  if(columns==1){
   if(lead>0&&i==0)return {contentLeft,top,contentLeft+contentWidth,top+lead};
   const float y=lead>0?top+lead+12+(i-1)*(rowHeight+rowGap):top+i*(rowHeight+rowGap);return {contentLeft,y,contentLeft+contentWidth,y+rowHeight};
  }
  float step=(contentWidth-16)/2,x=contentLeft+(i%2)*(step+16),y=top+(i/2)*(rowHeight+rowGap);return {x,y,x+step,y+rowHeight};}
 PanelRect tab(int i)const noexcept{if(sidebar){float y=top+i*tabStep;return {edge,y,edge+160,y+tabStep-8};}float step=usable/4;return {edge+i*step,top-48,edge+(i+1)*step-6,top-14};}
 PanelRect group(int i)const noexcept{
  if(columns==1){if(lead>0&&i==0)return tile(0);auto a=tile(lead>0?1:0),b=tile(rows-1);return {a.left,a.top,b.right,b.bottom};}
  auto a=tile(i),b=tile(i+(rows-1)*columns);return {a.left,a.top,b.right,b.bottom};}
};
// Accumulate sub-notch trackpad/wheel deltas; never turn each partial event into a whole card.
class WheelSteps {
 int remainder_=0;
public:
 void reset() noexcept{remainder_=0;}
 int feed(int delta) noexcept{
  delta=(std::max)(-960,(std::min)(960,delta));
  int total=remainder_+delta;int steps=total/120;remainder_=total%120;return steps;
 }
};
// Short bounded, demand-driven visual transition; no timer when settled.
class VisualProgress {
 std::uint64_t start_=0;bool running_=false;unsigned duration_=160;
public:
 void begin(std::uint64_t now,bool enabled,unsigned duration=160) noexcept{start_=now;running_=enabled;duration_=duration?duration:1;}
 void reset() noexcept{running_=false;}
 bool active() const noexcept{return running_;}
 float value(std::uint64_t now) noexcept{
  if(!running_)return 1.f;
  auto elapsed=now>=start_?now-start_:0;
  if(elapsed>=duration_){running_=false;return 1.f;}
  float t=static_cast<float>(elapsed)/duration_;return t*t*(3.f-2.f*t);
 }
};
class ScrollMotion {
 float from_=0,target_=0,value_=0,velocity_=0,slope_=0;
 unsigned duration_=150;
 std::uint64_t started_=0;
 bool active_=false;
public:
 float value()const noexcept{return value_;}
 bool active()const noexcept{return active_;}
 void reset(std::size_t first) noexcept{from_=target_=value_=static_cast<float>(first);velocity_=slope_=0;active_=false;}
 void update(std::uint64_t now) noexcept{
  if(!active_)return;
  auto elapsed=now>=started_?now-started_:0;
  if(elapsed>=duration_){value_=target_;velocity_=0;active_=false;return;}
  float t=static_cast<float>(elapsed)/duration_,t2=t*t,t3=t2*t;
  const float distance=target_-from_;
  value_=(std::max)((std::min)(from_,target_),(std::min)((std::max)(from_,target_),from_+distance*(3*t2-2*t3)+slope_*(t3-2*t2+t)));
  velocity_=(distance*(6*t-6*t2)+slope_*(3*t2-4*t+1))/duration_;
 }
 void retarget(std::size_t first,std::uint64_t now,bool enabled,unsigned duration=150) noexcept{
  update(now);float next=static_cast<float>(first);
  if(!enabled||std::abs(next-value_)>4.f){reset(first);return;}
  if(next==target_&&active_)return;
  if(next==value_){reset(first);return;}
  from_=value_;target_=next;started_=now;duration_=duration?duration:1;
  float distance=target_-from_;
  // Carry same-direction velocity across retargets, bounded for a monotonic cubic.
  slope_=distance*velocity_>0?distance*(std::min)(3.f,velocity_*duration_/distance):0.f;
  active_=true;
 }
 float x(std::size_t index,float inset,float step)const noexcept{return inset+(static_cast<float>(index)-value_)*step;}
 std::size_t firstDraw()const noexcept{return static_cast<std::size_t>((std::max)(0.f,std::floor(value_)));}
 std::size_t hit(float xPos,std::size_t count,float inset,float step,float width)const noexcept{
  constexpr auto none=static_cast<std::size_t>(-1);
  if(xPos<inset||step<=0||width<=0||!count)return none;
  float index=(xPos-inset)/step+value_;
  if(index<0||index>=static_cast<float>(count))return none;
  auto i=static_cast<std::size_t>(index);
  return xPos>=x(i,inset,step)&&xPos<x(i,inset,step)+width?i:none;
 }
};
}
