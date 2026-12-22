#pragma once
#include <windows.h>
#include <oleacc.h>
#include <oleauto.h>
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include <utility>
#pragma comment(lib,"oleacc.lib")
#pragma comment(lib,"oleaut32.lib")
namespace dk {
struct AccessibleItem {
 LONG action=0,role=ROLE_SYSTEM_PUSHBUTTON,state=STATE_SYSTEM_FOCUSABLE;
 RECT rect{};std::wstring name;
 // 0 = child of the panel; otherwise the 1-based index of the owning item.
 // Nested items are appended after all top-level items so that top-level
 // child IDs keep matching the IDs used by NotifyWinEvent.
 LONG parent=0;
};
struct AccessibleSnapshot {
 HWND window=nullptr;UINT message=0;ULONG_PTR token=0;
 LONG focused=0;std::vector<AccessibleItem> items;
};
class PanelAccessible final : public IAccessible {
 // self_ is 0 for the panel, or the 1-based item index of a card that owns
 // nested buttons. Both kinds share one immutable snapshot.
 std::atomic<ULONG> refs_{1};std::shared_ptr<const AccessibleSnapshot> shared_;const AccessibleSnapshot& data_;LONG self_=0;
 LONG count()const{LONG n=0;for(const auto& item:data_.items)if(item.parent==self_)++n;return n;}
 // Child ID relative to this object -> 1-based item index (self for 0).
 LONG itemOf(LONG id)const{if(!id)return self_;for(LONG i=0;i<static_cast<LONG>(data_.items.size());++i)if(data_.items[i].parent==self_&&!--id)return i+1;return 0;}
 bool hasChildren(LONG item)const{if(item>0)for(const auto& it:data_.items)if(it.parent==item)return true;return false;}
 void returnChild(LONG item,LONG id,VARIANT* out)const{
  if(item!=self_&&hasChildren(item)){out->pdispVal=new PanelAccessible(shared_,item);out->vt=VT_DISPATCH;}
  else{out->vt=VT_I4;out->lVal=id;}
 }
 bool valid()const{return IsWindow(data_.window)&&reinterpret_cast<ULONG_PTR>(GetPropW(data_.window,L"Daste.AccessToken"))==data_.token;}
 bool child(VARIANT v,LONG& n)const{if(v.vt!=VT_I4||v.lVal<0)return false;n=itemOf(v.lVal);return !v.lVal||n;}
 static HRESULT string(BSTR* out,const std::wstring& value){if(!out)return E_POINTER;*out=SysAllocStringLen(value.data(),static_cast<UINT>(value.size()));return *out?S_OK:E_OUTOFMEMORY;}
 HRESULT invokeChild(VARIANT v){
  LONG n=0;if(!valid())return CO_E_OBJNOTCONNECTED;if(!child(v,n)||!n)return E_INVALIDARG;
  const auto& item=data_.items[n-1];if(item.state&(STATE_SYSTEM_UNAVAILABLE|STATE_SYSTEM_OFFSCREEN))return E_ACCESSDENIED;
  return PostMessageW(data_.window,data_.message,data_.token,item.action)?S_OK:E_FAIL;
 }
public:
 explicit PanelAccessible(AccessibleSnapshot s):PanelAccessible(std::make_shared<const AccessibleSnapshot>(std::move(s)),0){}
 PanelAccessible(std::shared_ptr<const AccessibleSnapshot> s,LONG self):shared_(std::move(s)),data_(*shared_),self_(self){}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{
  if(!out)return E_POINTER;*out=nullptr;if(iid!=IID_IUnknown&&iid!=IID_IDispatch&&iid!=IID_IAccessible)return E_NOINTERFACE;
  *out=static_cast<IAccessible*>(this);AddRef();return S_OK;
 }
 ULONG STDMETHODCALLTYPE AddRef()override{return ++refs_;}
 ULONG STDMETHODCALLTYPE Release()override{auto n=--refs_;if(!n)delete this;return n;}
 HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* n)override{if(!n)return E_POINTER;*n=0;return S_OK;}
 HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT,LCID,ITypeInfo**)override{return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID,LPOLESTR*,UINT,LCID,DISPID*)override{return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE Invoke(DISPID,REFIID,LCID,WORD,DISPPARAMS*,VARIANT*,EXCEPINFO*,UINT*)override{return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE get_accParent(IDispatch** p)override{if(!p)return E_POINTER;*p=nullptr;if(!valid())return CO_E_OBJNOTCONNECTED;if(self_){try{*p=new PanelAccessible(shared_,data_.items[self_-1].parent);return S_OK;}catch(...){return E_OUTOFMEMORY;}}return AccessibleObjectFromWindow(data_.window,OBJID_WINDOW,IID_IDispatch,reinterpret_cast<void**>(p));}
 HRESULT STDMETHODCALLTYPE get_accChildCount(LONG* n)override{if(!n)return E_POINTER;*n=0;if(!valid())return CO_E_OBJNOTCONNECTED;*n=count();return S_OK;}
 HRESULT STDMETHODCALLTYPE get_accChild(VARIANT v,IDispatch** out)override{if(!out)return E_POINTER;*out=nullptr;LONG n=0;if(!child(v,n)||!v.lVal)return E_INVALIDARG;if(!hasChildren(n))return S_FALSE;try{*out=new PanelAccessible(shared_,n);return S_OK;}catch(...){return E_OUTOFMEMORY;}}
 HRESULT STDMETHODCALLTYPE get_accName(VARIANT v,BSTR* out)override{LONG n=0;if(!child(v,n))return E_INVALIDARG;if(!valid())return CO_E_OBJNOTCONNECTED;return string(out,n?data_.items[n-1].name:L"Daste clipboard history");}
 HRESULT STDMETHODCALLTYPE get_accValue(VARIANT,BSTR* out)override{if(!out)return E_POINTER;*out=nullptr;return S_FALSE;}
 HRESULT STDMETHODCALLTYPE get_accDescription(VARIANT v,BSTR* out)override{LONG n=0;if(!child(v,n))return E_INVALIDARG;return string(out,n?L"Activate or select":L"Native clipboard history. Use Ctrl+F to search, arrows to navigate, Enter to paste.");}
 HRESULT STDMETHODCALLTYPE get_accRole(VARIANT v,VARIANT* out)override{if(!out)return E_POINTER;VariantInit(out);LONG n=0;if(!child(v,n))return E_INVALIDARG;out->vt=VT_I4;out->lVal=n?data_.items[n-1].role:ROLE_SYSTEM_PANE;return S_OK;}
 HRESULT STDMETHODCALLTYPE get_accState(VARIANT v,VARIANT* out)override{if(!out)return E_POINTER;VariantInit(out);LONG n=0;if(!child(v,n))return E_INVALIDARG;out->vt=VT_I4;out->lVal=n?data_.items[n-1].state:STATE_SYSTEM_FOCUSABLE;if(!valid())out->lVal|=STATE_SYSTEM_UNAVAILABLE;if(n&&n==data_.focused&&GetFocus()==data_.window)out->lVal|=STATE_SYSTEM_FOCUSED;return S_OK;}
 HRESULT STDMETHODCALLTYPE get_accHelp(VARIANT,BSTR* out)override{if(!out)return E_POINTER;*out=nullptr;return S_FALSE;}
 HRESULT STDMETHODCALLTYPE get_accHelpTopic(BSTR* out,VARIANT,LONG* topic)override{if(!out||!topic)return E_POINTER;*out=nullptr;*topic=0;return S_FALSE;}
 HRESULT STDMETHODCALLTYPE get_accKeyboardShortcut(VARIANT,BSTR* out)override{if(!out)return E_POINTER;*out=nullptr;return S_FALSE;}
 HRESULT STDMETHODCALLTYPE get_accFocus(VARIANT* out)override{if(!out)return E_POINTER;VariantInit(out);if(!valid()||GetFocus()!=data_.window)return S_OK;if(self_){if(data_.focused==self_){out->vt=VT_I4;out->lVal=CHILDID_SELF;}return S_OK;}try{returnChild(data_.focused,data_.focused,out);return S_OK;}catch(...){return E_OUTOFMEMORY;}}
 HRESULT STDMETHODCALLTYPE get_accSelection(VARIANT* out)override{if(!out)return E_POINTER;VariantInit(out);if(self_)return S_OK;for(LONG i=0;i<static_cast<LONG>(data_.items.size());++i)if(data_.items[i].state&STATE_SYSTEM_SELECTED){try{returnChild(i+1,i+1,out);}catch(...){return E_OUTOFMEMORY;}break;}return S_OK;}
 HRESULT STDMETHODCALLTYPE get_accDefaultAction(VARIANT v,BSTR* out)override{LONG n=0;if(!child(v,n)||!n)return E_INVALIDARG;return string(out,data_.items[n-1].role==ROLE_SYSTEM_LISTITEM?L"Select":L"Open");}
 HRESULT STDMETHODCALLTYPE accSelect(LONG flags,VARIANT v)override{if(!(flags&(SELFLAG_TAKESELECTION|SELFLAG_TAKEFOCUS)))return E_NOTIMPL;LONG n=0;if(!child(v,n)||!n||data_.items[n-1].role!=ROLE_SYSTEM_LISTITEM)return E_INVALIDARG;return invokeChild(v);}
 HRESULT STDMETHODCALLTYPE accLocation(LONG* x,LONG* y,LONG* w,LONG* h,VARIANT v)override{
  if(!x||!y||!w||!h)return E_POINTER;*x=*y=*w=*h=0;LONG n=0;if(!child(v,n))return E_INVALIDARG;if(!valid())return CO_E_OBJNOTCONNECTED;
  RECT rc{};if(n)rc=data_.items[n-1].rect;else GetClientRect(data_.window,&rc);
  POINT pt{rc.left,rc.top};ClientToScreen(data_.window,&pt);*x=pt.x;*y=pt.y;*w=rc.right-rc.left;*h=rc.bottom-rc.top;return S_OK;
 }
 HRESULT STDMETHODCALLTYPE accNavigate(LONG direction,VARIANT v,VARIANT* out)override{
  if(!out)return E_POINTER;VariantInit(out);LONG n=0;if(!child(v,n))return E_INVALIDARG;
  const LONG id=v.lVal;LONG next=0;
  if(direction==NAVDIR_FIRSTCHILD&&!id)next=1;else if(direction==NAVDIR_LASTCHILD&&!id)next=count();
  else if(direction==NAVDIR_NEXT&&id)next=id+1;else if(direction==NAVDIR_PREVIOUS&&id)next=id-1;
  else if(self_&&!id&&(direction==NAVDIR_NEXT||direction==NAVDIR_PREVIOUS)){
   // Siblings of a card belong to the panel; answer with their objects or
   // with S_FALSE for a simple sibling, which has no object of its own.
   const LONG sibling=self_+(direction==NAVDIR_NEXT?1:-1);
   if(sibling<1||sibling>static_cast<LONG>(data_.items.size())||data_.items[sibling-1].parent!=data_.items[self_-1].parent||!hasChildren(sibling))return S_FALSE;
   try{returnChild(sibling,0,out);return S_OK;}catch(...){return E_OUTOFMEMORY;}
  }else return S_FALSE;
  const LONG item=next>0?itemOf(next):0;if(!item)return S_FALSE;
  try{returnChild(item,next,out);return S_OK;}catch(...){return E_OUTOFMEMORY;}
 }
 HRESULT STDMETHODCALLTYPE accHitTest(LONG x,LONG y,VARIANT* out)override{
  if(!out)return E_POINTER;VariantInit(out);if(!valid())return CO_E_OBJNOTCONNECTED;POINT pt{x,y};ScreenToClient(data_.window,&pt);
  RECT rc{};if(self_)rc=data_.items[self_-1].rect;else GetClientRect(data_.window,&rc);if(!PtInRect(&rc,pt))return S_FALSE;
  out->vt=VT_I4;out->lVal=CHILDID_SELF;LONG id=0;
  for(LONG i=0;i<static_cast<LONG>(data_.items.size());++i){const auto& item=data_.items[i];if(item.parent!=self_)continue;++id;
   if(!(item.state&STATE_SYSTEM_OFFSCREEN)&&PtInRect(&item.rect,pt)){try{returnChild(i+1,id,out);}catch(...){return E_OUTOFMEMORY;}break;}}
  return S_OK;
 }
 HRESULT STDMETHODCALLTYPE accDoDefaultAction(VARIANT v)override{return invokeChild(v);}
 HRESULT STDMETHODCALLTYPE put_accName(VARIANT,BSTR)override{return E_NOTIMPL;}
 HRESULT STDMETHODCALLTYPE put_accValue(VARIANT,BSTR)override{return E_NOTIMPL;}
};
inline LRESULT accessibleResult(WPARAM wp,AccessibleSnapshot snapshot){
 try{auto* p=new PanelAccessible(std::move(snapshot));auto result=LresultFromObject(IID_IAccessible,wp,p);p->Release();return result;}catch(...){return 0;}
}
}
