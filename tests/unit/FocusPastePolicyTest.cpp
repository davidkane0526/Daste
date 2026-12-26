#include "FocusPastePolicy.h"
#include <cassert>
int main(){
 using namespace dk;using D=PasteDecision;
 FocusPastePolicy policy;policy.begin(100);
 assert(!policy.mayHidePanel(true,true,false));
 assert(!policy.mayHidePanel(true,false,true));
 assert(!policy.mayHidePanel(false,true,true));
 assert(policy.mayHidePanel(true,true,true));
 assert(policy.observe({true,true,false,false,110})==D::wait);
 assert(policy.observe({true,true,true,false,120})==D::restoreTarget);
 assert(policy.observe({true,true,true,true,130})==D::wait);
 assert(policy.observe({true,true,true,true,174})==D::wait);
 assert(policy.observe({true,true,true,true,175})==D::send);
 policy.begin(200);
 assert(policy.observe({true,true,true,true,210})==D::wait);
 assert(policy.observe({true,true,false,true,240})==D::wait);
 assert(policy.observe({true,true,true,true,255})==D::wait);
 assert(policy.observe({true,true,true,false,260})==D::restoreTarget);
 assert(policy.observe({true,true,true,true,270})==D::wait);
 assert(policy.observe({true,true,true,true,315})==D::send);
 assert(policy.observe({true,false,true,true,320})==D::clipboardChanged);
 assert(policy.observe({false,true,true,true,321})==D::targetInvalid);
 policy.begin(1000);
 assert(policy.observe({true,true,true,true,3470})==D::wait);
 assert(policy.observe({true,true,true,true,3500})==D::timedOut);
 policy.begin(0);
 assert(policy.observe({true,true,true,true,0})==D::wait);
 assert(policy.observe({true,true,true,true,45})==D::send);
 // Windows may activate an unrelated window when the panel hides.
 policy.begin(5000);
 assert(policy.mayActivate(true,5000)&&!policy.mayActivate(false,5000));
 policy.panelHidden(5010);
 assert(policy.mayActivate(false,5011)&&policy.mayActivate(false,5509)&&!policy.mayActivate(false,5510));
 policy.targetReached(); // from here a switch is the user's own
 assert(!policy.mayActivate(false,5020)&&policy.mayActivate(true,5020));
 policy.begin(6000);assert(!policy.mayActivate(false,6001));
 static_assert(static_cast<int>(PasteOutcome::sent)==1&&static_cast<int>(PasteOutcome::sendFailed)==5);
}
