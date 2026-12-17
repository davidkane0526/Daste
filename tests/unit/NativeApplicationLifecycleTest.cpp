#include "../../DK/Services/NativeStartupCommand.h"
#include "../../DK/Services/NativeApplicationLifecycle.h"
#include "../../DK/Services/NativeStartupSelection.h"
#include <cassert>
#include <vector>
#include <map>
#include <stdexcept>
using namespace dk;
using namespace dk::app;
struct Parts:INativeApplicationParts{
 std::vector<int> trace;int fail=0;bool raises=false;
 bool step(int n){trace.push_back(n);if(n==fail&&raises)throw std::runtime_error("start");return n!=fail;}
 bool openUi()override{return step(1);}
 bool openShell()override{return step(2);}
 bool openCapture()override{return step(3);}
 void closeCapture()noexcept override{trace.push_back(-3);}
 void closeShell()noexcept override{trace.push_back(-2);}
 void closeUi()noexcept override{trace.push_back(-1);}
};
struct Settings:ISettingsStore{
 std::map<std::u16string,std::u16string> saved;
 std::int32_t integer(std::u16string_view,std::int32_t f)override{return f;}
 bool setInteger(std::u16string_view,std::int32_t)override{return false;}
 std::u16string text(std::u16string_view key,std::u16string_view fallback)override{auto it=saved.find(std::u16string(key));return it==saved.end()?std::u16string(fallback):it->second;}
 bool setText(std::u16string_view k,std::u16string_view v)override{if(!appSettingKey(k))return false;saved[std::u16string(k)]=v;return true;}
};
void startupProfileTest(){
 const std::wstring exe=L"C:\\Program Files\\Daste\\Daste.exe";
 const std::wstring profile=L"D:\\Test space\\\u4e34\u65f6";
 const std::wstring original=L"\""+exe+L"\"";
 assert(nativeStartupCommand(exe,L"",false)==original);
 const auto expected=original+L" --profile-dir \""+profile+L"\"";
 for(const auto& suffix:{L"",L"\\",L"\\\\",L"/"})assert(nativeStartupCommand(exe,profile+suffix,false)==expected);
 for(const auto& invalid:{L"relative",L"Z:\\",L"Z:local",L"Z:\\a:b",L"X:\\a\"b",L"X:\\a\nb",L"X:\\a\rb"})
  assert(nativeStartupCommand(exe,invalid,false).empty());
 for(const auto& bad:{L"",L"x\"y",L"x\ry",L"x\ny",L"x\\"})assert(nativeStartupCommand(bad,profile,false).empty());
 assert(nativeStartupCommand(exe,profile+L'\0'+L"b",false).empty());
 assert(nativeStartupCommand(exe+L'\0'+L"b",profile,false).empty());
 assert(nativeStartupCommand(exe,L"C:\\"+std::wstring(260,L'x'),false).empty());
 assert(nativeStartupCommand(exe,profile,true).empty());
 for(const auto& arg:{L"--isolated-peer",L"--no-consent-prompt",L"--self-test",L"--self-test-acrylic",L"--self-test-materials",L"--iphone-probe",L"--iphone-pair-usb",L"--iphone-discover",L"--iphone-wifi-verify",L"--iphone-install-ddi",L"--iphone-forget"})
  assert(transientStartupArgument(arg));
 assert(!transientStartupArgument(L"--profile-dir")&&!transientStartupArgument(L"--fresh"));
 using S=StartupState;
 assert(canChangeNativeStartup(true,true,S::disabled)&&canChangeNativeStartup(true,true,S::enabled));
 assert(!canChangeNativeStartup(true,true,S::otherOrUnavailable));
 assert(canChangeNativeStartup(false,true,S::otherOrUnavailable)); // normal UI still requires confirmation
 for(auto s:{S::disabled,S::enabled,S::otherOrUnavailable})assert(!canChangeNativeStartup(false,false,s)&&!canChangeNativeStartup(true,false,s));
}
int main(){
 startupProfileTest();
 for(int failure=1;failure<=3;++failure)for(bool raises:{false,true}){
  Parts p;p.fail=failure;p.raises=raises;NativeApplicationLifecycle life(p);
  assert(!life.start(true,true)&&life.state()==NativeApplicationState::failed);
  std::vector<int> expected;for(int i=1;i<=failure;++i)expected.push_back(i);for(int i=failure;i>0;--i)expected.push_back(-i);
  assert(p.trace==expected&&!life.stop()&&!life.start(true,true));
 }
 Parts p;{NativeApplicationLifecycle life(p);assert(!life.start(false,true)&&!life.start(true,false)&&p.trace.empty());assert(life.start(true,true)&&!life.start(true,true));}
 assert((p.trace==std::vector<int>{1,2,3,-3,-2,-1}));
 Settings s;NativeStartupSelection choice(s);BackendTrialGates gates{true,true,true,true,true,true,true};using D=NativeStartupDecision;using P=BackendTrialPhase;
 assert(choice.decide(u"a:b",P::accepted,gates)==D::notSelected);
 assert(!choice.select(u"a:b",P::prepared,gates,true)&&!choice.select(u"a:b",P::accepted,gates,false));
 assert(choice.select(u"a:b",P::accepted,gates,true));NativeStartupSelection reopened(s);
 assert(reopened.decide(u"a:b",P::accepted,gates)==D::native&&reopened.decide(u"a:c",P::accepted,gates)==D::denied);
 assert(reopened.decide(u"a:b",P::running,gates)==D::denied);gates.legacyStopped=false;
 assert(reopened.decide(u"a:b",P::accepted,gates)==D::denied&&reopened.clear()&&reopened.decide(u"a:b",P::accepted,gates)==D::notSelected);
 gates.legacyStopped=true;gates.formatParity=false;
 assert(!choice.select(u"a:b",P::accepted,gates,true));
 assert(!choice.selectReview(u"a:b:policy",P::prepared,gates,false));
 assert(choice.selectReview(u"a:b:policy",P::prepared,gates,true));
 assert(reopened.decideReview(u"a:b:policy",P::prepared,gates)==D::review);
 assert(reopened.decideReview(u"a:b:other-policy",P::prepared,gates)==D::denied);
 assert(reopened.decideReview(u"a:b:policy",P::accepted,gates)==D::denied);
 gates.syncIsolated=false;assert(reopened.decideReview(u"a:b:policy",P::prepared,gates)==D::denied);
 assert(reopened.clearReview()&&reopened.decideReview(u"a:b:policy",P::prepared,gates)==D::notSelected);
}
