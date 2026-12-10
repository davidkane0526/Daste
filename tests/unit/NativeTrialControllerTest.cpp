#include "NativeTrialLifecycle.h"
#include <cassert>
#include <memory>
using namespace dk::app;
struct FakeCapture final:INativeTrialCapture{
 bool good=true,startOk=true,runAfterStart=true,running=false;
 int starts=0,stops=0;
 bool valid()noexcept override{return good;}
 bool startCapture()noexcept override{++starts;if(startOk)running=runAfterStart;return startOk;}
 bool capturing()const noexcept override{return running;}
 void stopCapture()noexcept override{++stops;running=false;}
};
int main(){
 NativeTrialController c;
 assert(c.state()==NativeTrialState::inactive&&!c.active()&&c.generation()==0);
 auto f=std::make_shared<FakeCapture>();
 assert(!c.start(f,true,false)&&c.state()==NativeTrialState::failed&&f->starts==0);
 assert(!c.start(f,false,true)&&f->starts==0);
 auto invalid=std::make_shared<FakeCapture>();invalid->good=false;
 assert(!c.start(invalid,false,false)&&invalid->starts==0);
 auto failed=std::make_shared<FakeCapture>();failed->startOk=false;
 assert(!c.start(failed,false,false)&&failed->starts==1&&failed->stops==1&&!c.active());
 auto notRunning=std::make_shared<FakeCapture>();notRunning->runAfterStart=false;
 assert(!c.start(notRunning,false,false)&&notRunning->starts==1&&notRunning->stops==1&&!c.active());
 assert(c.start(f,false,false)&&c.active()&&c.owns(f.get())&&c.generation()==1);
 auto second=std::make_shared<FakeCapture>();
 assert(!c.start(second,false,false)&&second->starts==0&&c.active());
 f->running=false;assert(!c.active()&&c.owns(f.get()));
 assert(c.stop()&&!c.owns(f.get())&&c.state()==NativeTrialState::inactive&&f->stops==1&&c.generation()==2);
 assert(!c.stop());
 assert(c.start(f,false,false)&&c.active()&&c.generation()==3);
 assert(c.stop()&&c.generation()==4&&f->stops==2);
}
