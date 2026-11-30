"""Patch a clean, pinned Ditto checkout for opt-in Daste integration."""
import argparse
from pathlib import Path
import shutil
import subprocess

PIN = 'a80fd3536bc407cac8cce43b5682022282ace983'
ROOT = Path(__file__).resolve().parents[1]

def replace_once(data, old, new):
    old, new = old.encode(), new.encode()
    if b'\r\n' in data:
        old = old.replace(b'\n', b'\r\n')
        new = new.replace(b'\n', b'\r\n')
    if data.count(old) != 1:
        raise ValueError('Upstream anchor changed')
    return data.replace(old, new, 1)

def stage(checkout):
    checkout = Path(checkout).resolve(strict=True)
    if checkout == (ROOT / 'vendor/Ditto').resolve():
        raise ValueError('Do not patch vendor submodule')
    def git(*args):
        return subprocess.check_output(['git','-C',str(checkout),*args],text=True).strip()
    if git('rev-parse','HEAD') != PIN or git('status','--porcelain'):
        raise ValueError('Expected clean pinned checkout')
    if (checkout / 'DK').exists():
        raise ValueError('DK already exists')
    changes = {}
    def edit(name, old, new):
        p=checkout/name
        data=changes.get(p,p.read_bytes())
        changes[p]=replace_once(data,old,new)
    edit('src/MainFrm.cpp','#include "DatabaseUtilities.h"','#include "DatabaseUtilities.h"\n#include "../DK/App/EmbeddedHistory.h"')
    edit('src/MainFrm.cpp','        //If they still have the shift/ctrl keys down','        if(dk_native::show(m_hWnd)) return 0;\n        //If they still have the shift/ctrl keys down')
    edit('src/MainFrm.cpp','void CMainFrame::OnDestroy()\n{','void CMainFrame::OnDestroy()\n{\n    dk_native::close();')
    edit('src/ExternalWindowTracker.h','void SendPaste(bool activateTarget);','void SendPaste(bool activateTarget, HWND expectedTarget = NULL, HWND expectedFocus = NULL);')
    edit('src/ExternalWindowTracker.cpp','void ExternalWindowTracker::SendPaste(bool activateTarget)\n{','void ExternalWindowTracker::SendPaste(bool activateTarget, HWND expectedTarget, HWND expectedFocus)\n{\n    auto stillFocused = [&]() {\n        if(!expectedTarget) return true;\n        GUITHREADINFO info = {}; info.cbSize = sizeof(info);\n        return IsWindow(expectedTarget) && IsWindow(expectedFocus) && ::GetForegroundWindow()==expectedTarget && GetGUIThreadInfo(GetWindowThreadProcessId(expectedTarget,NULL), &info) && info.hwndFocus==expectedFocus;\n    };\n    if(!stillFocused()) return;')
    edit('src/ExternalWindowTracker.cpp',"//can't run an elevated app when running windows app\n\tif(CGetSetOptions::GetIsWindowsApp() == FALSE &&\n\t\tpasteAsAdmin &&\n\t\ttheApp.UACThreadRunning() == false)\n\t{\n\t\tLog(StrF(_T(\"Passing paste off to uac aware app\")));","if(expectedTarget && pasteAsAdmin) return;\n\t//can't run an elevated app when running windows app\n\tif(CGetSetOptions::GetIsWindowsApp() == FALSE &&\n\t\tpasteAsAdmin &&\n\t\ttheApp.UACThreadRunning() == false)\n\t{\n\t\tLog(StrF(_T(\"Passing paste off to uac aware app\")));")
    edit('src/ExternalWindowTracker.cpp','send.SetKeyDownDelay(sendKeysDelay);\n\t\tsend.SendKeys(csPasteString, true);','if(!stillFocused()) return;\n\t\tsend.SetKeyDownDelay(sendKeysDelay);\n\t\tsend.SendKeys(csPasteString, true);')
    # Upstream projects may use older language modes. Set C++20 for CP_Main.
    project=checkout/'CP_Main.vcxproj'
    data=project.read_bytes()
    import re
    data,n=re.subn(rb'<LanguageStandard>[^<]+</LanguageStandard>',b'<LanguageStandard>stdcpp20</LanguageStandard>',data)
    if not n:
        data=replace_once(data,'</Project>','  <ItemDefinitionGroup><ClCompile><LanguageStandard>stdcpp20</LanguageStandard></ClCompile></ItemDefinitionGroup>\n</Project>')
    # Explicit link libraries via pragma in header, no project references added.
    changes[project]=data
    shutil.copytree(ROOT/'DK',checkout/'DK')
    for path,data in changes.items():
        path.write_bytes(data)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout')
    stage(parser.parse_args().checkout)
