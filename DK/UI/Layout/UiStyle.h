#pragma once
#include "../Renderer/PanelTheme.h"
#include <array>
#include <cstdint>
#include <string_view>
namespace dk {
// Integer DIPs / milliseconds, stroke widths in tenths of a DIP. Only visual
// tokens; no executable commands, paths, URLs or data/clipboard operations.
struct UiStyle {
 PanelTheme light=lightPanel,dark=darkPanel;
 int cardInset=16,cardGap=12,cardRadius=13,cardShadow=1,cardStroke=8,selectionStroke=18;
 int tabRadius=9,searchRadius=10,keyRadius=5,settingsRadius=10,settingsWidth=1800,settingsHeight=58,settingsGap=19;
 int bodyFont=14,labelFont=12,headingFont=17,mediumFont=13,editFont=15,codeFont=14;
 int menuFont=13,menuRow=32,menuRadius=6,menuHighlightRadius=4;
 int scrollMs=150,revealMs=160,hoverMs=120,openMs=200,closeMs=150,travel=32,materialTint=-1;
};
inline constexpr std::size_t uiConfigMaxBytes=8192;
namespace ui_detail {
struct Number {std::string_view key;int UiStyle::*member;int low,high;};
inline constexpr Number numbers[]={
 {"card.inset",&UiStyle::cardInset,10,28},{"card.gap",&UiStyle::cardGap,6,24},{"card.radius",&UiStyle::cardRadius,4,22},{"card.shadow",&UiStyle::cardShadow,0,1},
 {"card.strokeTenths",&UiStyle::cardStroke,5,15},{"card.selectionTenths",&UiStyle::selectionStroke,10,30},
 {"toolbar.radius",&UiStyle::tabRadius,3,16},{"search.radius",&UiStyle::searchRadius,4,16},{"footer.keyRadius",&UiStyle::keyRadius,2,9},
 {"settings.radius",&UiStyle::settingsRadius,4,16},{"settings.maxWidth",&UiStyle::settingsWidth,640,2000},{"settings.rowHeight",&UiStyle::settingsHeight,52,58},{"settings.rowGap",&UiStyle::settingsGap,8,19},
 {"font.body",&UiStyle::bodyFont,12,16},{"font.label",&UiStyle::labelFont,10,13},{"font.heading",&UiStyle::headingFont,15,19},{"font.medium",&UiStyle::mediumFont,11,14},{"font.edit",&UiStyle::editFont,12,15},{"font.code",&UiStyle::codeFont,12,16},
 {"menu.font",&UiStyle::menuFont,11,15},{"menu.rowHeight",&UiStyle::menuRow,28,40},{"menu.radius",&UiStyle::menuRadius,3,12},{"menu.highlightRadius",&UiStyle::menuHighlightRadius,2,9},
 {"motion.scrollMs",&UiStyle::scrollMs,60,500},{"motion.revealMs",&UiStyle::revealMs,60,500},{"motion.hoverMs",&UiStyle::hoverMs,60,500},{"motion.openMs",&UiStyle::openMs,60,500},{"motion.closeMs",&UiStyle::closeMs,60,500},{"motion.travel",&UiStyle::travel,0,64},
 {"material.tint",&UiStyle::materialTint,-1,90}
};
struct Color {std::string_view key;std::uint32_t PanelTheme::*member;};
inline constexpr Color colors[]={
 {"bg",&PanelTheme::bg},{"toolbar",&PanelTheme::toolbar},{"active",&PanelTheme::active},{"foreground",&PanelTheme::foreground},{"muted",&PanelTheme::muted},{"line",&PanelTheme::line},{"card",&PanelTheme::card},{"ink",&PanelTheme::ink},{"cardMuted",&PanelTheme::cardMuted},{"selection",&PanelTheme::selection},{"search",&PanelTheme::search}
};
class Parser {
 std::string_view s_;std::size_t i_=0;
public:
 explicit Parser(std::string_view s):s_(s){if(s_.size()>=3&&static_cast<unsigned char>(s_[0])==239&&static_cast<unsigned char>(s_[1])==187&&static_cast<unsigned char>(s_[2])==191)i_=3;}
 void ws(){while(i_<s_.size()&&(s_[i_]==' '||s_[i_]=='\r'||s_[i_]=='\n'||s_[i_]=='\t'))++i_;}
 bool take(char c){ws();if(i_>=s_.size()||s_[i_]!=c)return false;++i_;return true;}
 bool end(){ws();return i_==s_.size();}
 bool quoted(std::string_view& out){if(!take('"'))return false;auto start=i_;while(i_<s_.size()&&s_[i_]!='"'){unsigned char c=s_[i_++];if(c<32||c>=127||c==92)return false;}if(i_>=s_.size())return false;out=s_.substr(start,i_-start);++i_;return true;}
 bool integer(int& out){
  ws();bool negative=i_<s_.size()&&s_[i_]=='-';if(negative)++i_;
  auto digit=[&](){return i_<s_.size()&&s_[i_]>='0'&&s_[i_]<='9';};
  if(!digit())return false;bool zero=s_[i_]=='0';int v=0,n=0;
  while(digit()){if(++n>4||(zero&&n>1))return false;v=v*10+(s_[i_++]-'0');}
  out=negative?-v:v;return true;
 }
 bool color(std::uint32_t& out){std::string_view v;if(!quoted(v)||v.size()!=7||v.front()!='#')return false;out=0;for(char c:v.substr(1)){unsigned n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:16;if(n>15)return false;out=out*16+n;}return true;}
};
}
// Strict flat JSON object. Unknown, duplicate or out-of-range keys reject the
// WHOLE snapshot. Missing fields restore defaults. Never mutates output on error.
inline bool parseUiStyle(std::string_view input,UiStyle& output){
 if(input.size()>uiConfigMaxBytes)return false;
 ui_detail::Parser p(input);UiStyle candidate;std::array<std::string_view,64> seen{};std::size_t count=0;
 if(!p.take('{'))return false;
 if(p.take('}')){if(!p.end())return false;output=candidate;return true;}
 do{
  std::string_view key;if(count>=seen.size()||!p.quoted(key)||!p.take(':'))return false;
  for(std::size_t j=0;j<count;++j)if(seen[j]==key)return false;seen[count++]=key;
  bool matched=false;
  if(key=="version"){int v=0;if(!p.integer(v)||v!=1)return false;matched=true;}
  if(!matched)for(auto& n:ui_detail::numbers)if(key==n.key){int v=0;if(!p.integer(v)||v<n.low||v>n.high||(key=="material.tint"&&v!=-1&&v<40))return false;candidate.*(n.member)=v;matched=true;break;}
  if(!matched&&key.size()>5){
   PanelTheme* theme=nullptr;
   if(key.substr(0,6)=="light."){theme=&candidate.light;key.remove_prefix(6);}
   else if(key.substr(0,5)=="dark."){theme=&candidate.dark;key.remove_prefix(5);}
   if(theme)for(auto& c:ui_detail::colors)if(key==c.key){std::uint32_t v=0;if(!p.color(v))return false;(*theme).*(c.member)=v;matched=true;break;}
  }
  if(!matched)return false;
  if(p.take('}')){if(!p.end())return false;output=candidate;return true;}
 }while(p.take(','));
 return false;
}
}
