#include "../../DK/Services/NativeApplicationLifecycle.h"
#include "../../DK/Services/NativeStartupSelection.h"
#include <cassert>
#include <vector>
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
 std::u16string saved;
 std::int32_t integer(std::u16string_view,std::int32_t f)override{return f;}
 bool setInteger(std::u16string_view,std::int32_t)override{return false;}
 std::u16string text(std::u16string_view,std::u16string_view)override{return saved;}
 bool setText(std::u16string_view k,std::u16string_view v)override{if(!appSettingKey(k))return false;saved=v;return true;}
};
int main(){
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
}
