// Test-only protocol oracle. This executable is never installed. Only the
// shipping Win32 bridge can supply data to Daste.exe --mcp-stdio.
#include "../../DK/Services/McpProtocol.h"
#include <algorithm>
#include <cstdio>
#include <vector>
#include <string_view>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using namespace dk::app;
std::string_view scenario;
unsigned reads=0,selections=0;
bool selected(selected_text::Frame& frame)noexcept{
 ++selections;
 if(scenario!="selection"||selections!=1)return false;
 constexpr std::string_view text="Daste sample \xe6\xb5\x8b\xe8\xaf\x95\nGuest prose.";
 std::copy(text.begin(),text.end(),frame.bytes.begin()+6);
 return frame.finish(text.size());
}
bool image(selected_image::Frame& frame){
 ++selections;
 if(scenario!="image"||selections!=1)return false;
 std::vector<std::uint8_t> bgra;
 bgra.reserve(256*256*4);
 for(unsigned y=0;y<256;++y)for(unsigned x=0;x<256;++x){
  bgra.push_back(static_cast<std::uint8_t>(x));
  bgra.push_back(static_cast<std::uint8_t>(y));
  bgra.push_back(static_cast<std::uint8_t>(x^y));bgra.push_back(255);
 }
 return frame.set(256,256,bgra);
}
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
  if(!framer.feed({&byte,1},sample,send,selected,image))return 2;
 }
 return scenario=="noreads"&&(reads||selections)?3:0;
}
