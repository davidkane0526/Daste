// A client cannot drive the UI or choose a history ID. This menu command
// binds one explicit local review to one already-waiting, expiring request.
#pragma once
#include "../../Services/McpDisplayedPreview.h"
namespace dk_native {
constexpr UINT_PTR mcpProofTimer=537;
struct McpSelectionProof {
 dk::app::IMcpSession* session=nullptr;
 std::uint64_t ticket=0;
 std::int64_t id=0,revision=0;
 std::string source;
 bool image=false;
 std::wstring shown;
 dk::app::mcp_setup::DisplayedPreview preview;
 ~McpSelectionProof(){if(!shown.empty())SecureZeroMemory(shown.data(),shown.size()*sizeof(wchar_t));}
 bool verify(dk::IHistoryReadSession& reader)const{
  if(image)return reader.matchesLocalRaster(id,revision);
  std::u16string text(shown.begin(),shown.end());
  struct Wipe{std::u16string& value;~Wipe(){SecureZeroMemory(value.data(),value.size()*sizeof(char16_t));}} wipe{text};
  return reader.matchesLocalPlainText(id,revision,text);
 }
 bool submit(const ViewRow& row)const{
  if(!image)return row.summary==shown&&session->shareSelectedText(ticket,shown,true);
  dk::app::mcp_setup::DisplayedPreview current;
  const auto& p=row.preview;
  return current.set(p.width,p.height,p.bgra,p.premultiplied)&&preview.sameAs(current)&&
   session->shareSelectedImage(ticket,preview.width(),preview.height(),preview.bytes(),true);
 }
};
dk::BackgroundTaskSlot<bool> mcpProofTask{databaseTaskGate};
std::shared_ptr<McpSelectionProof> mcpPendingProof;
bool mcpEligibleCard(HWND hwnd,std::int64_t id,std::int64_t revision,bool image){
 if(hwnd!=panel||!IsWindowVisible(hwnd)||transition.closing()||previewing||settingsOpen||loading||
    selection.size()!=1||layout.selected>=page.rows.size()||!selection.contains(layout.selected)||
    !sameDatabase()||!currentSearchForAction(hwnd))return false;
 const auto& row=page.rows[layout.selected];
 if(row.id!=id||row.crc!=revision||revision<=0||row.partial)return false;
 if(!image)return row.kind==1&&!row.summary.empty()&&row.summary.size()<=dk::app::selected_text::maxBytes;
 return row.kind==2&&dk::app::mcp_setup::DisplayedPreview::eligible(row.preview.width,row.preview.height,row.preview.bgra.size());
}
void finishMcpProof(HWND hwnd,bool closing=false){
 if(!mcpPendingProof)return;
 if(!closing&&mcpProofTask.valid()&&mcpProofTask.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,mcpProofTimer);
 auto proof=std::move(mcpPendingProof);
 auto* session=currentMcp();
 bool sent=false;
 try{
  if(!closing&&mcpProofTask.valid()&&mcpProofTask.get()&&session&&session==proof->session&&
     session->selectionRequest()==proof->ticket&&session->selectionWantsImage(proof->ticket)==proof->image&&
     path==proof->source&&mcpEligibleCard(hwnd,proof->id,proof->revision,proof->image))
   sent=proof->submit(page.rows[layout.selected]);
 }catch(...){}
 mcpProofTask.drain();
 if(!sent&&session&&session==proof->session)session->cancelSelection(proof->ticket);
 busy=false;
 if(!closing){
  operationNotice=sent?(language?L"已批准这一次分享":L"One share approved"):
   (language?L"未分享：条目不符或请求已过期":L"Not shared: ineligible or expired");
  InvalidateRect(hwnd,nullptr,FALSE);
 }
}
void beginMcpProof(HWND hwnd,dk::app::IMcpSession* session,std::uint64_t ticket,std::int64_t id,std::int64_t revision,bool image){
 if(!session||!ticket||session!=currentMcp()||session->selectionRequest()!=ticket||busy||mcpPendingProof)return;
 if(session->selectionWantsImage(ticket)!=image||!mcpEligibleCard(hwnd,id,revision,image)){session->cancelSelection(ticket);return;}
 busy=true;
 try{
  const bool remote=session->selectionViaHttp(ticket);
  std::wstring question=remote?
   (language?L"请求来自已验证的 HTTP 客户端，可能在远端。":L"An authenticated HTTP client, possibly remote, made this request."):
   (language?L"请求来自本机 STDIO 客户端。":L"A local STDIO client made this request.");
  question+=image?
   (language?L"\n\n仅分享所选图片或已有截图的白底 SDR 预览？最长边 256 像素。不传原图或元数据，不截取当前屏幕。":
    L"\n\nShare only the selected image or saved screenshot as a small SDR preview on white (up to 256 px)? No original, metadata or live screen capture."):
   (language?L"\n\n只向本次请求分享所选的一条完整纯文本？":L"\n\nShare this one complete plain text item with this request?");
  question+=language?
   L"\n\n内容可能发给 AI 模型。请确认它属于你且不含秘密。不是你刚发起的请求，请拒绝。最多等待 20 秒。":
   L"\n\nIt may go to an AI model. Confirm it is yours and contains no secrets. Decline unexpected requests. The request waits up to 20 seconds.";
  const auto title=image?(language?L"分享图片预览 (MCP)":L"Share image preview (MCP)"):
   (language?L"分享一条文本 (MCP)":L"Share one text (MCP)");
  if(prompt(hwnd,question.c_str(),title,MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES&&
     session==currentMcp()&&session->selectionRequest()==ticket&&session->selectionWantsImage(ticket)==image&&
     mcpEligibleCard(hwnd,id,revision,image)){
   auto proof=std::make_shared<McpSelectionProof>();
   proof->session=session;proof->ticket=ticket;proof->id=id;proof->revision=revision;
   proof->source=path;proof->image=image;
   const auto& row=page.rows[layout.selected];
   const auto& p=row.preview;
   if(!image)proof->shown=row.summary;
   if(!image||proof->preview.set(p.width,p.height,p.bgra,p.premultiplied)){
    auto reader=dk::panel::panelBackend().reader(proof->source);
    if(reader&&SetTimer(hwnd,mcpProofTimer,50,nullptr)&&mcpProofTask.start([reader,proof]{return proof->verify(*reader);})){
     mcpPendingProof=std::move(proof);return;
    }
   }
  }
 }catch(...){}
 KillTimer(hwnd,mcpProofTimer);busy=false;
 if(session==currentMcp())session->cancelSelection(ticket);
 if(IsWindow(hwnd)){operationNotice=language?L"未分享":L"Not shared";InvalidateRect(hwnd,nullptr,FALSE);}
}
}
