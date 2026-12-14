// Test-only protocol oracle. This executable is never installed. Only the
// shipping Win32 bridge can supply data to Daste.exe --mcp-stdio.
#include "../../DK/Services/McpProtocol.h"
#include <cstdio>
#include <string_view>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using namespace dk::app;
std::string_view scenario;
unsigned reads=0;
NativeDiagnosticResult sample() noexcept {
 ++reads;
 NativeDiagnosticSnapshot s{};
 s.version=191;s.uptimeSeconds=123;s.ageMs=25;s.host=HostState::running;s.listener=ListenerState::paused;
 s.trayVisible=true;s.listenerRestarts=1;s.syncKnown=scenario!="unknown";s.syncEnabled=true;
 s.syncWorkers=3;s.syncOnline=2;s.syncFault=false;
 s.processKnown=scenario!="unknown";s.handles=240;s.workingSetMiB=42;
 if(scenario=="stale")s.ageMs=2501;
 if(scenario=="denied")return {DiagnosticStatus::denied,s};
 if(scenario=="invalid")return {DiagnosticStatus::invalid,s};
 if(scenario=="absent")return {DiagnosticStatus::unavailable,s};
 return {DiagnosticStatus::live,s};
}
}
int main(int argc,char** argv) {
 if(argc!=2)return 1;
 scenario=argv[1];
#ifdef _WIN32
 _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
 dk::mcp::Framer framer;
 auto send=[](std::string_view s){return std::fwrite(s.data(),1,s.size(),stdout)==s.size()&&std::fflush(stdout)==0;};
 for(int ch;(ch=std::getchar())!=EOF;) {
  const char byte=static_cast<char>(ch);
  if(!framer.feed({&byte,1},sample,send))return 2;
 }
 return scenario=="noreads"&&reads?3:0;
}
