#pragma once
#include "Win32McpRole.h"
#include "Win32NativeDiagnosticBridge.h"
#include "../Services/McpProtocol.h"
#include <cwchar>
#include <string_view>

namespace dk::win32 {
// A GUI-subsystem executable can inherit anonymous pipes without a Windows
// console. Never attach to a console, open a profile, log a request or start
// the host to answer a query. Disk file redirection is not a supported mode.
inline int runMcpStdio() noexcept {
 try {
  const auto input=GetStdHandle(STD_INPUT_HANDLE),output=GetStdHandle(STD_OUTPUT_HANDLE);
  if(GetFileType(input)!=FILE_TYPE_PIPE || GetFileType(output)!=FILE_TYPE_PIPE || input==output)return 65;
  BrokerRole role;
  if(!role)return 66;
  diagnostic_pipe::BrokerProof proof;
  const mcp::ReadSnapshot read=[&proof]{return readNativeDiagnosticSnapshot(&proof);};
  bool awaitingReply=false;
  const mcp::ReadSelection selected=[&proof,input,&awaitingReply](app::selected_text::Frame& frame){
   awaitingReply=true;return proof.selected(frame,input);
  };
  const mcp::ReadImage image=[&proof,input,&awaitingReply](app::selected_image::Frame& frame){
   awaitingReply=true;return proof.selectedImage(frame,input);
  };
  const auto send=[input,output,&proof,&awaitingReply](std::string_view bytes) {
   if(std::exchange(awaitingReply,false)&&!diagnostic_pipe::inputOpen(input))return false;
   while(!bytes.empty()) {
    DWORD wrote=0;
    if(!WriteFile(output,bytes.data(),static_cast<DWORD>(bytes.size()),&wrote,nullptr)||!wrote)return false;
    bytes.remove_prefix(wrote);
   }
   proof.replied();
   return true;
  };
  mcp::Framer framer;
  char bytes[4096];
  for(;;) {
   DWORD got=0;
   if(!ReadFile(input,bytes,sizeof(bytes),&got,nullptr)) {
    const auto e=GetLastError();return e==ERROR_BROKEN_PIPE||e==ERROR_NO_DATA?0:67;
   }
   if(!got)return 0;
   if(!framer.feed({bytes,got},read,send,selected,image))return 68;
  }
 } catch(...) {return 69;}
}
// Negative means "not the broker". Never treat a combined or misspelled
// broker invocation as a normal app start, migration or settings operation.
inline int tryMcpStdio(int argc,wchar_t* const* argv) noexcept {
 for(int i=1;i<argc;++i) {
  const std::wstring_view a(argv[i]);
  if(_wcsnicmp(argv[i],L"--mcp",5)!=0||a==L"--mcp-diagnostics"||a==L"--mcp-http")continue;
  if(argc!=2||std::wstring_view(argv[1])!=L"--mcp-stdio")return 64;
  return runMcpStdio();
 }
 return -1;
}
}
