#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <cwchar>
namespace dk::win32 {
// Which input control is under the pointer, for windows that refuse an OLE
// drop. Nothing is clicked: a synthetic click could press a button or a link.
struct NativeInput{HWND root=nullptr,focus=nullptr;std::optional<DWORD> caret;};
inline HWND dropRootAt(POINT at)noexcept{
 const HWND h=WindowFromPoint(at);const HWND root=h?GetAncestor(h,GA_ROOT):nullptr;
 DWORD pid=0;if(!root||!GetWindowThreadProcessId(root,&pid)||pid==GetCurrentProcessId())return nullptr;
 return root;
}
inline std::optional<NativeInput> nativeInputAt(POINT at,bool wantCaret)noexcept{
 const HWND root=dropRootAt(at);if(!root||!IsWindowEnabled(root))return {};
 const HWND h=WindowFromPoint(at);wchar_t cls[128]{};
 if(!h||!IsWindowEnabled(h)||!GetClassNameW(h,cls,128))return {};
 if(!_wcsicmp(cls,L"ConsoleWindowClass"))return NativeInput{root,root,{}};
 const bool edit=!_wcsicmp(cls,L"Edit")||!_wcsnicmp(cls,L"WindowsForms10.EDIT.",20);
 if(!edit&&_wcsnicmp(cls,L"RichEdit",8)&&_wcsnicmp(cls,L"WindowsForms10.RichEdit",23))return {};
 if(GetWindowLongPtrW(h,GWL_STYLE)&ES_READONLY)return {};
 NativeInput out{root,h,{}};
 // EM_CHARFROMPOS takes packed coordinates in EDIT only; in RichEdit it is a
 // pointer that must not cross processes. The result holds 16 bits.
 DWORD_PTR length=0,index=0;
 if(edit&&wantCaret&&SendMessageTimeoutW(h,WM_GETTEXTLENGTH,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&length)&&length<65535){
  POINT p=at;PhysicalToLogicalPointForPerMonitorDPI(h,&p);
  const auto old=SetThreadDpiAwarenessContext(GetWindowDpiAwarenessContext(h));
  const bool mapped=ScreenToClient(h,&p)!=FALSE;
  if(old)SetThreadDpiAwarenessContext(old);
  if(mapped&&SendMessageTimeoutW(h,EM_CHARFROMPOS,0,MAKELPARAM(p.x,p.y),SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&index)&&LOWORD(index)!=0xffff)
   out.caret=(std::min)(DWORD(LOWORD(index)),DWORD(length));
 }
 return out;
}
// UI Automation answers for browsers, WPF, Qt and similar. Calls go to other
// processes, so they stay on this worker with short provider timeouts. The
// worker exists only while a card is being dragged.
class DropInputProbe{
 using Clock=std::chrono::steady_clock;
 std::mutex lock_;std::condition_variable wake_,ready_;
 bool stop_=false,focus_=false,focusDone_=false,focused_=false;
 std::optional<POINT> want_;POINT answered_{LONG_MIN,LONG_MIN};bool editable_=false;
 std::thread worker_;
 static bool same(POINT a,POINT b)noexcept{return a.x==b.x&&a.y==b.y;}
 static bool flag(IUIAutomationElement* e,PROPERTYID id){
  VARIANT v;VariantInit(&v);const bool on=SUCCEEDED(e->GetCachedPropertyValue(id,&v))&&v.vt==VT_BOOL&&v.boolVal!=VARIANT_FALSE;VariantClear(&v);return on;
 }
 static bool editable(IUIAutomationElement* e){
  CONTROLTYPEID type=0;BOOL enabled=FALSE,focusable=FALSE;
  if(FAILED(e->get_CachedControlType(&type))||FAILED(e->get_CachedIsEnabled(&enabled))||FAILED(e->get_CachedIsKeyboardFocusable(&focusable))||!enabled||!focusable)return false;
  const bool value=flag(e,UIA_IsValuePatternAvailablePropertyId);
  if(value&&flag(e,UIA_ValueIsReadOnlyPropertyId))return false;
  if(type==UIA_EditControlTypeId)return true;
  // A read-only page is also a Document; require evidence that it is editable.
  if(type==UIA_DocumentControlTypeId)return value||flag(e,UIA_IsTextEditPatternAvailablePropertyId);
  return type==UIA_ComboBoxControlTypeId&&value;
 }
 void run()noexcept{
  const bool com=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
  {
   using Microsoft::WRL::ComPtr;
   ComPtr<IUIAutomation2> uia;ComPtr<IUIAutomationCacheRequest> cache;ComPtr<IUIAutomationTreeWalker> walker;ComPtr<IUIAutomationElement> hit;
   if(com&&SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(uia.GetAddressOf())))){
    uia->put_ConnectionTimeout(250);uia->put_TransactionTimeout(250);uia->put_AutoSetFocus(FALSE);
    uia->get_ControlViewWalker(walker.GetAddressOf());
    if(SUCCEEDED(uia->CreateCacheRequest(cache.GetAddressOf())))
     for(auto id:{UIA_ControlTypePropertyId,UIA_IsEnabledPropertyId,UIA_IsKeyboardFocusablePropertyId,UIA_IsValuePatternAvailablePropertyId,UIA_ValueIsReadOnlyPropertyId,UIA_IsTextEditPatternAvailablePropertyId})cache->AddProperty(id);
   }
   std::unique_lock hold(lock_);
   while(!stop_){
    wake_.wait(hold,[&]{return stop_||focus_||want_;});
    if(stop_)break;
    if(want_){
     const auto at=*want_;want_.reset();hold.unlock();
     hit.Reset();ComPtr<IUIAutomationElement> e;
     if(cache&&walker&&SUCCEEDED(uia->ElementFromPointBuildCache(at,cache.Get(),e.GetAddressOf())))
      // The hit can be a text run inside the field.
      for(int depth=0;e&&depth<4;++depth){
       if(editable(e.Get())){hit=e;break;}
       ComPtr<IUIAutomationElement> parent;
       if(FAILED(walker->GetParentElementBuildCache(e.Get(),cache.Get(),parent.GetAddressOf())))break;
       e=parent;
      }
     hold.lock();answered_=at;editable_=hit!=nullptr;ready_.notify_all();continue;
    }
    focus_=false;hold.unlock();
    const bool ok=hit&&SUCCEEDED(hit->SetFocus());
    hold.lock();focused_=ok;focusDone_=true;ready_.notify_all();
   }
  }
  if(com)CoUninitialize();
 }
public:
 DropInputProbe()=default;DropInputProbe(const DropInputProbe&)=delete;DropInputProbe& operator=(const DropInputProbe&)=delete;
 ~DropInputProbe(){stop();}
 void stop()noexcept{
  {std::lock_guard hold(lock_);stop_=true;}wake_.notify_all();
  if(worker_.joinable())worker_.join();
 }
 void ask(POINT at){
  {std::lock_guard hold(lock_);if(stop_||same(at,answered_)||(want_&&same(*want_,at)))return;want_=at;}
  try{if(!worker_.joinable())worker_=std::thread([this]{run();});}catch(...){return;}
  wake_.notify_all();
 }
 // The last finished answer, for pointer feedback only.
 bool known(POINT at){std::lock_guard hold(lock_);return editable_&&std::abs(at.x-answered_.x)<=6&&std::abs(at.y-answered_.y)<=6;}
 bool editableAt(POINT at,DWORD waitMs){
  ask(at);std::unique_lock hold(lock_);
  return ready_.wait_for(hold,std::chrono::milliseconds(waitMs),[&]{return same(at,answered_);})&&editable_;
 }
 bool focusAnswer(DWORD waitMs){
  if(!worker_.joinable())return false;
  std::unique_lock hold(lock_);focus_=true;focusDone_=false;wake_.notify_all();
  return ready_.wait_for(hold,std::chrono::milliseconds(waitMs),[&]{return focusDone_;})&&focused_;
 }
};
}
