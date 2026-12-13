#pragma once
#include "../Core/ContentPattern.h"
#include "CaptureSourcePolicy.h"
#include <array>
#include "SettingsStore.h"

namespace dk::rules {
inline constexpr std::u16string_view contentKey=u"DasteNativeContentExclusions";
inline constexpr std::u16string_view shortcutKey=u"DasteNativeApplicationKeys";
inline constexpr std::size_t slots=15;
using Lines=std::array<std::u16string,slots>;

// One setting per list so process and expression are replaced atomically.
inline std::optional<Lines> split(std::u16string_view value){
 Lines result;
 if(value.size()>slots*513||value.find(u'\0')!=value.npos||value.find(u'\r')!=value.npos)return {};
 for(auto& line:result){
  const auto pos=value.find(u'\n');
  if(value.substr(0,pos).size()>512)return {};
  line=value.substr(0,pos);
  if(pos==value.npos)return result;
  value.remove_prefix(pos+1);
 }
 return {};
}
inline std::u16string join(const Lines& lines){
 std::u16string out;
 for(const auto& line:lines){out+=line;out+=u'\n';}
 while(!out.empty()&&out.back()==u'\n')out.pop_back();
 return out;
}
inline std::optional<std::string> scope(std::u16string_view value){
 if(value.empty()||value.size()>128)return {};
 std::string app;
 for(auto c:value){
  if(c>=u'A'&&c<=u'Z')c+=32;
  if(!((c>=u'a'&&c<=u'z')||(c>=u'0'&&c<=u'9')||c==u'.'||c==u'-'||c==u'_'||c==u'*'||c==u'?'||c==u' '))return {};
  app.push_back(static_cast<char>(c));
 }
 if(app.front()==' '||app.back()==' '||(!app.ends_with(".exe")&&app!="*"))return {};
 return app;
}
struct Exclusion {
 std::string app;
 ContentPattern pattern;
 static std::optional<Exclusion> parse(std::u16string_view line){
  auto sep=line.find(u'=');
  if(sep==line.npos)return {};
  auto app=scope(line.substr(0,sep));
  auto pattern=ContentPattern::compile(line.substr(sep+1));
  if(!app||!pattern)return {};
  return Exclusion{*app,std::move(*pattern)};
 }
};
enum class Action {copy,cut,paste};
enum class Chord {standard,ctrlShift,insertKey};
struct Binding {
 std::string app;
 Action action;
 Chord chord;
 static std::optional<Binding> parse(std::u16string_view line){
  auto sep=line.find(u'=');
  if(sep==line.npos)return {};
  auto app=scope(line.substr(0,sep));
  if(!app)return {};
  auto value=std::u16string(line.substr(sep+1));
  for(auto& c:value)if(c>=u'A'&&c<=u'Z')c+=32;
  for(auto a:{Action::copy,Action::cut,Action::paste}){
   const auto letter=a==Action::copy?u'c':a==Action::cut?u'x':u'v';
   if(value==std::u16string(u"ctrl+")+letter)return Binding{*app,a,Chord::standard};
   if(value==std::u16string(u"ctrl+shift+")+letter)return Binding{*app,a,Chord::ctrlShift};
   if(value==(a==Action::copy?u"ctrl+insert":a==Action::cut?u"shift+delete":u"shift+insert"))return Binding{*app,a,Chord::insertKey};
  }
  return {};
 }
};
inline std::optional<Chord> parseActionChord(Action action,std::u16string_view raw){
 std::u16string value(raw);
 for(auto& c:value)if(c>=u'A'&&c<=u'Z')c+=32;
 const auto letter=action==Action::copy?u'c':action==Action::cut?u'x':u'v';
 if(value.empty()||value==std::u16string(u"ctrl+")+letter||value==std::u16string(u"^")+letter)return Chord::standard;
 if(value==std::u16string(u"ctrl+shift+")+letter||value==std::u16string(u"^+")+letter)return Chord::ctrlShift;
 if(action==Action::copy&&(value==u"ctrl+insert"||value==u"^{ins}"||value==u"^{insert}"))return Chord::insertKey;
 if(action==Action::cut&&(value==u"shift+delete"||value==u"+{del}"||value==u"+{delete}"))return Chord::insertKey;
 if(action==Action::paste&&(value==u"shift+insert"||value==u"+{ins}"||value==u"+{insert}"))return Chord::insertKey;
 return {};
}
inline std::u16string_view describeActionChord(Action action,Chord chord)noexcept{
 if(chord==Chord::insertKey)return action==Action::copy?u"Ctrl+Insert":action==Action::cut?u"Shift+Delete":u"Shift+Insert";
 if(chord==Chord::ctrlShift)return action==Action::copy?u"Ctrl+Shift+C":action==Action::cut?u"Ctrl+Shift+X":u"Ctrl+Shift+V";
 return action==Action::copy?u"Ctrl+C":action==Action::cut?u"Ctrl+X":u"Ctrl+V";
}
inline std::optional<Chord> resolve(const Lines& lines,std::string_view app,Action action,Chord fallback=Chord::standard){
 for(const auto& line:lines)if(!line.empty()){
  auto binding=Binding::parse(line);
  if(!binding)return {};
  if(binding->action==action&&sync::localGlob(binding->app,app))return binding->chord;
 }
 return fallback;
}

enum class List {exclusions,keys};
enum class Update {saved,invalid,failed};
// UI thread owns this cache. Capture workers read the committed policy on
// their own connection. No storage access during focus checks or SendInput.
class Book {
 ISettingsStore& store_;
 std::optional<Lines> exclusions_,keys_;
public:
 explicit Book(ISettingsStore& store):store_(store),
  exclusions_(split(store.text(contentKey,u""))),keys_(split(store.text(shortcutKey,u""))){}
 const std::optional<Lines>& lines(List which)const{return which==List::keys?keys_:exclusions_;}
 Update replace(List which,std::size_t slot,std::u16string line){
  auto& current=which==List::keys?keys_:exclusions_;
  if(!current||slot>=slots||line.size()>512||line.find_first_of(u"\r\n")!=line.npos||line.find(u'\0')!=line.npos)return Update::invalid;
  if(!line.empty()&&(which==List::keys?!Binding::parse(line):!Exclusion::parse(line)))return Update::invalid;
  auto next=*current;
  next[slot]=std::move(line);
  if(!store_.setText(which==List::keys?shortcutKey:contentKey,join(next)))return Update::failed;
  current=std::move(next);
  return Update::saved;
 }
};
}
