#include "PanelAccessible.h"
#include <cassert>
#include <cstdio>
// The panel exposes tabs and cards; a card with header buttons is a nested
// object so that clients can walk button -> card -> panel.
namespace {
VARIANT id(LONG n){VARIANT v;VariantInit(&v);v.vt=VT_I4;v.lVal=n;return v;}
RECT location(IAccessible* a,LONG n){LONG x=0,y=0,w=0,h=0;assert(a->accLocation(&x,&y,&w,&h,id(n))==S_OK);return {x,y,x+w,y+h};}
bool same(RECT a,RECT b){return EqualRect(&a,&b)!=FALSE;}
IAccessible* object(VARIANT& v){assert(v.vt==VT_DISPATCH);IAccessible* a=nullptr;assert(SUCCEEDED(v.pdispVal->QueryInterface(IID_IAccessible,reinterpret_cast<void**>(&a))));VariantClear(&v);return a;}
}
int main(){
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 HWND hwnd=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,40,50,600,300,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);assert(hwnd);
 SetPropW(hwnd,L"Daste.AccessToken",reinterpret_cast<HANDLE>(7));
 dk::AccessibleSnapshot s;s.window=hwnd;s.message=WM_APP+42;s.token=7;s.focused=2;
 s.items.push_back({-1,ROLE_SYSTEM_PUSHBUTTON,0,{0,0,100,40},L"tab"});
 s.items.push_back({11,ROLE_SYSTEM_LISTITEM,STATE_SYSTEM_SELECTED,{0,60,200,260},L"card"});
 s.items.push_back({12,ROLE_SYSTEM_LISTITEM,0,{210,60,410,260},L"plain card"});
 s.items.push_back({-2000,ROLE_SYSTEM_PUSHBUTTON,0,{136,62,166,94},L"favorite",2});
 s.items.push_back({-2001,ROLE_SYSTEM_PUSHBUTTON,0,{166,62,196,94},L"pin",2});
 auto* root=new dk::PanelAccessible(std::move(s));
 LONG n=0;assert(root->get_accChildCount(&n)==S_OK&&n==3);           // buttons are not panel children
 assert(same(location(root,2),{40,110,240,310}));
 VARIANT v;assert(root->accHitTest(40+50,50+20,&v)==S_OK&&v.vt==VT_I4&&v.lVal==1);
 assert(root->accHitTest(40+300,50+100,&v)==S_OK&&v.vt==VT_I4&&v.lVal==3); // no buttons: simple child
 assert(root->accHitTest(40+500,50+100,&v)==S_OK&&v.vt==VT_I4&&v.lVal==CHILDID_SELF);
 assert(root->accHitTest(0,0,&v)==S_FALSE);
 // Descend panel -> card -> button.
 assert(root->accHitTest(40+180,50+70,&v)==S_OK);IAccessible* card=object(v);
 assert(same(location(card,CHILDID_SELF),{40,110,240,310}));
 assert(card->get_accChildCount(&n)==S_OK&&n==2);
 assert(card->accHitTest(40+180,50+70,&v)==S_OK&&v.vt==VT_I4&&v.lVal==2);
 assert(same(location(card,2),{206,112,236,144}));
 assert(card->accHitTest(40+50,50+200,&v)==S_OK&&v.vt==VT_I4&&v.lVal==CHILDID_SELF);
 assert(card->accHitTest(40+300,50+100,&v)==S_FALSE);
 BSTR name=nullptr;assert(card->get_accName(id(1),&name)==S_OK&&!wcscmp(name,L"favorite"));SysFreeString(name);
 assert(card->get_accName(id(3),&name)==E_INVALIDARG);
 // Ascend card -> panel.
 IDispatch* parent=nullptr;assert(card->get_accParent(&parent)==S_OK);IAccessible* up=nullptr;
 assert(SUCCEEDED(parent->QueryInterface(IID_IAccessible,reinterpret_cast<void**>(&up))));parent->Release();
 assert(same(location(up,CHILDID_SELF),{40,50,640,350}));up->Release();
 // Enumeration: get_accChild gives an object only for the nested card.
 IDispatch* d=nullptr;assert(root->get_accChild(id(2),&d)==S_OK&&d);d->Release();
 assert(root->get_accChild(id(1),&d)==S_FALSE&&!d);assert(root->get_accChild(id(4),&d)==E_INVALIDARG);
 assert(root->accNavigate(NAVDIR_NEXT,id(1),&v)==S_OK&&v.vt==VT_DISPATCH);VariantClear(&v);
 assert(root->accNavigate(NAVDIR_NEXT,id(3),&v)==S_FALSE);
 assert(card->accNavigate(NAVDIR_FIRSTCHILD,id(0),&v)==S_OK&&v.vt==VT_I4&&v.lVal==1);
 assert(root->get_accSelection(&v)==S_OK&&v.vt==VT_DISPATCH);VariantClear(&v);
 // Actions post the nested button's own command.
 assert(card->accDoDefaultAction(id(2))==S_OK);MSG m{};assert(PeekMessageW(&m,hwnd,WM_APP+42,WM_APP+42,PM_REMOVE)&&m.wParam==7&&m.lParam==-2001);
 // A card outlives the panel object, and disconnects once the token moves on.
 root->Release();assert(same(location(card,1),{176,112,206,144}));
 SetPropW(hwnd,L"Daste.AccessToken",reinterpret_cast<HANDLE>(8));LONG x,y,w,h;
 assert(card->accLocation(&x,&y,&w,&h,id(1))==CO_E_OBJNOTCONNECTED);
 assert(card->Release()==0);RemovePropW(hwnd,L"Daste.AccessToken");DestroyWindow(hwnd);CoUninitialize();std::puts("panel_accessible OK");
}
