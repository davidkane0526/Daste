#include "ReconnectBackoff.h"
#include <cassert>
using namespace std::chrono_literals;
int main(){
 dk::sync::ReconnectBackoff b;
 for(auto expected:{500ms,1000ms,2000ms,4000ms,8000ms,16000ms,30000ms,30000ms})assert(b.failed()==expected);
 b.verified();assert(b.failed()==500ms);assert(b.failed()==1000ms);
}
