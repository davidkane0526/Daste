#pragma once
#include <windows.h>
#include <commctrl.h>
namespace dk {
// Native Task Dialog when supported, MessageBox fallback. No hyperlink execution.
// Use explicit IDs and a safe negative default for confirmations.
inline int nativePrompt(HWND owner,const wchar_t* message,const wchar_t* title,UINT flags,
 const wchar_t* yes,const wchar_t* no,const wchar_t* ok,const wchar_t* cancel){
 UINT type=flags&MB_TYPEMASK;
 if(type!=MB_YESNO&&type!=MB_OKCANCEL&&type!=MB_OK)return MessageBoxW(owner,message,title,flags);
 TASKDIALOG_BUTTON buttons[2]{};UINT count=1;
 buttons[0]={type==MB_YESNO?IDYES:IDOK,type==MB_YESNO?yes:ok};
 if(type!=MB_OK){count=2;buttons[1]={type==MB_YESNO?IDNO:IDCANCEL,type==MB_YESNO?no:cancel};}
 TASKDIALOGCONFIG config{};config.cbSize=sizeof(config);config.hwndParent=owner;
 config.dwFlags=TDF_POSITION_RELATIVE_TO_WINDOW|TDF_ALLOW_DIALOG_CANCELLATION|TDF_SIZE_TO_CONTENT;
 config.pszWindowTitle=title;config.pszContent=message;config.cButtons=count;config.pButtons=buttons;
 config.nDefaultButton=count==2?buttons[1].nButtonID:buttons[0].nButtonID;
 switch(flags&MB_ICONMASK){
 case MB_ICONWARNING:config.pszMainIcon=TD_WARNING_ICON;break;
 case MB_ICONERROR:config.pszMainIcon=TD_ERROR_ICON;break;
 default:config.pszMainIcon=TD_INFORMATION_ICON;break;
 }
 int result=0;
 if(FAILED(TaskDialogIndirect(&config,&result,nullptr,nullptr)))return MessageBoxW(owner,message,title,flags);
 if(result==buttons[0].nButtonID)return result;
 return count==2?buttons[1].nButtonID:IDOK;
}
}
