#pragma once
#include "UiStyle.h"
#include <string>
#include <utility>
namespace dk {
#ifdef DASTE_STANDALONE_VERSION
inline constexpr int programVersion=DASTE_STANDALONE_VERSION;
#else
inline constexpr int programVersion=158;
#endif
// Alpha 42 still uses the Alpha 34 UI bundle contract.
inline constexpr int remoteNative=34;
inline constexpr wchar_t remoteManifestHost[]=L"raw.githubusercontent.com";
inline constexpr wchar_t remoteManifestPath[]=L"/davidkane0526/Daste/main/ui/channel-alpha34.json";
// Stable program channel, independent of the version-specific UI bundle.
inline constexpr wchar_t nativeManifestPath[]=L"/davidkane0526/Daste/main/ui/native-release.txt";
inline bool parseNativeVersion(std::string_view text,int& out) noexcept{
 constexpr std::string_view prefix="DASTE-NATIVE 1 ";
 if(text.substr(0,prefix.size())!=prefix)return false;
 text.remove_prefix(prefix.size());
 if(!text.empty()&&text.back()=='\n')text.remove_suffix(1);
 if(!text.empty()&&text.back()=='\r')text.remove_suffix(1);
 if(text.empty()||text.size()>4||(text.size()>1&&text.front()=='0'))return false;
 int n=0;for(char c:text){if(c<'0'||c>'9')return false;n=n*10+c-'0';}
 out=n;return true;
}
// Separate signed-off publication channel for the independent distribution.
// Zero means no independent release has been published. Do not interpret a
// legacy program manifest as a standalone upgrade.
inline constexpr wchar_t standaloneManifestPath[]=L"/davidkane0526/Daste/main/ui/daste-release.txt";
// Beta builds share the same increasing version numbers, tags and packages, but
// are advertised only here. Installations that never opted in do not read it.
inline constexpr wchar_t betaManifestPath[]=L"/davidkane0526/Daste/main/ui/daste-beta.txt";
enum class UpdateChannel:int{stable=0,beta=1};
inline constexpr UpdateChannel updateChannelFrom(long value)noexcept{return value==1?UpdateChannel::beta:UpdateChannel::stable;}
inline bool parseChannelVersion(std::string_view text,std::string_view prefix,int& out)noexcept{
 if(text.substr(0,prefix.size())!=prefix)return false;
 text.remove_prefix(prefix.size());
 if(!text.empty()&&text.back()=='\n')text.remove_suffix(1);
 if(!text.empty()&&text.back()=='\r')text.remove_suffix(1);
 if(text.empty()||text.size()>4||(text.size()>1&&text.front()=='0'))return false;
 int n=0;for(char c:text){if(c<'0'||c>'9')return false;n=n*10+c-'0';}
 if(n!=0&&n<167)return false;
 out=n;return true;
}
inline bool parseStandaloneVersion(std::string_view text,int& out)noexcept{return parseChannelVersion(text,"DASTE-STANDALONE 1 ",out);}
inline bool parseBetaVersion(std::string_view text,int& out)noexcept{return parseChannelVersion(text,"DASTE-BETA 1 ",out);}
struct ProgramTarget {int version=-1;bool beta=false;};
// Inputs are -1 when a pointer could not be fetched or validated. The beta
// channel follows whichever pointer is higher, so it never misses a newer
// stable build. A missing beta pointer is not reported as "up to date".
inline constexpr ProgramTarget programTarget(UpdateChannel channel,int stable,int beta,int installed)noexcept{
 if(channel==UpdateChannel::stable)return {stable,false};
 if(beta<0)return {stable>installed?stable:-1,false};
 if(beta>stable&&beta>0)return {beta,true};
 return {stable,false};
}
inline std::wstring nativeReleaseUrl(int n){
 if(n<=0||n>9999)return {};
 return L"https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha."+std::to_wstring(n);
}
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
 return L"/davidkane0526/Daste/releases/download/v0.1.0-alpha.34-a"+n+L"/Daste-UI-bundle.json";
}
inline bool newerUi(const UiManifest& m,int highwater){return m.native==remoteNative&&m.revision>highwater&&m.revision>0&&m.size>=2;}
}
