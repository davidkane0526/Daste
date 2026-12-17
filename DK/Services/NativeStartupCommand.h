#pragma once
#include "ApplicationHost.h"
#include <string>
#include <string_view>
namespace dk::app {
// The Run key contains exactly one command. Never reconstruct it from a
// raw command line: an interactive profile may persist, not fixture flags.
inline bool transientStartupArgument(std::wstring_view arg)noexcept{
 return arg==L"--isolated-peer"||arg==L"--no-consent-prompt"||
        arg==L"--self-test"||arg==L"--self-test-acrylic"||arg==L"--self-test-materials"||
        arg==L"--iphone-probe"||arg==L"--iphone-pair-usb"||arg==L"--iphone-discover"||
        arg==L"--iphone-wifi-verify"||arg==L"--iphone-install-ddi"||arg==L"--iphone-forget";
}
inline std::wstring nativeStartupCommand(std::wstring_view exe,std::wstring_view profile,bool transient){
 const auto valid=[](std::wstring_view s){
  return s.find_first_of(L"\"\r\n")==s.npos&&s.find(L'\0')==s.npos;
 };
 if(transient||exe.empty()||!valid(exe)||exe.back()==L'\\'||exe.back()==L'/')return {};
 std::wstring out=L"\"";out.append(exe);out+=L"\"";
 if(!profile.empty()){
  // Match setCustomProfileDirectory's normalized local-drive paths.
  // Do not leave a backslash immediately before a closing quote.
  while(profile.size()>3&&(profile.back()==L'\\'||profile.back()==L'/'))profile.remove_suffix(1);
  if(!valid(profile)||profile.size()<4||profile[1]!=L':'||profile[2]!=L'\\'||
     !((profile[0]>=L'A'&&profile[0]<=L'Z')||(profile[0]>=L'a'&&profile[0]<=L'z'))||
     profile.find(L':',2)!=profile.npos)return {};
  out+=L" --profile-dir \"";out.append(profile);out+=L"\"";
 }
 // Windows documents a 260-character limit for Run/RunOnce commands.
 return out.size()<=260?out:std::wstring{};
}
inline bool canChangeNativeStartup(bool custom,bool usable,StartupState state)noexcept{
 // A trial must not offer to delete or replace a normal startup entry.
 return usable&&(!custom||state!=StartupState::otherOrUnavailable);
}
}
