#pragma once
#include "UiStyle.h"
#include <string>
#include <utility>
namespace dk {
inline constexpr int remoteNative=16;
inline constexpr wchar_t remoteManifestHost[]=L"raw.githubusercontent.com";
inline constexpr wchar_t remoteManifestPath[]=L"/davidkane0526/Daste/main/ui/channel-alpha16.json";
struct UiManifest {int native=0,revision=0,size=0;std::string hash;};
inline bool parseUiManifest(std::string_view s,UiManifest& out){
 if(s.size()>512)return false;
 ui_detail::Parser p(s);UiManifest m;std::array<std::string_view,5> seen{};size_t count=0;
 if(!p.take('{'))return false;
 do{
   std::string_view key;if(count>=seen.size()||!p.quoted(key)||!p.take(':'))return false;
   for(size_t i=0;i<count;++i)if(seen[i]==key)return false;seen[count++]=key;
   if(key=="version"){int v=0;if(!p.integer(v)||v!=1)return false;}
   else if(key=="native"){if(!p.integer(m.native)||m.native!=remoteNative)return false;}
   else if(key=="revision"){if(!p.integer(m.revision)||m.revision<0||m.revision>9999)return false;}
   else if(key=="size"){if(!p.integer(m.size)||m.size<0||m.size>static_cast<int>(uiConfigMaxBytes))return false;}
   else if(key=="sha256"){std::string_view v;if(!p.quoted(v)||v.size()!=64)return false;for(char c:v)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;m.hash.assign(v);}
   else return false;
   if(p.take('}')){
     if(!p.end()||count!=5||m.native!=remoteNative||m.hash.empty())return false;
     if(m.revision==0?m.size!=0:m.size<2)return false;
     out=std::move(m);return true;
   }
 }while(p.take(','));
 return false;
}
inline std::wstring remoteAssetPath(int revision){
 if(revision<1||revision>9999)return {};
 auto n=std::to_wstring(revision);n.insert(0,4-n.size(),L'0');
 return L"/davidkane0526/Daste/releases/download/v0.1.0-alpha.16-a"+n+L"/Daste-UI-bundle.json";
}
inline bool newerUi(const UiManifest& m,int highwater){return m.native==remoteNative&&m.revision>highwater&&m.revision>0&&m.size>=2;}
}
