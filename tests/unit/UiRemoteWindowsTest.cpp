#include "UiRemoteUpdate.h"
#include <cassert>
int main(){
 assert(dk::remoteNative==32);
 assert(dk::uiSha256("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
 std::string payload="{\"card.gap\":18}";
 dk::UiRemoteResult r;r.status=dk::UiRemoteStatus::ready;r.manifest={dk::remoteNative,1,static_cast<int>(payload.size()),dk::uiSha256(payload)};r.bytes=payload;
 assert(dk::verifyUiBundle(r.manifest,r.bytes));assert(!dk::verifyUiBundle(r.manifest,"{}"));
 auto malformed=r;malformed.bytes="{\"card.gap\":99}";malformed.manifest.size=static_cast<int>(malformed.bytes.size());malformed.manifest.hash=dk::uiSha256(malformed.bytes);assert(!dk::verifyUiBundle(malformed.manifest,malformed.bytes));
 wchar_t tmp[MAX_PATH]{};assert(GetTempPathW(MAX_PATH,tmp));
 std::wstring dir=std::wstring(tmp)+L"DasteUiTest-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L"\\";
 assert(CreateDirectoryW(dir.c_str(),nullptr));
 assert(dk::atomicUiFile(dir+L"Daste.ui.json","{}"));
 assert(dk::installUiBundle(dir,r,"{}"));std::string actual;assert(dk::readUiFile(dir+L"Daste.ui.json",actual)&&actual==payload);
 assert(!dk::installUiBundle(dir,malformed,payload));assert(dk::readUiFile(dir+L"Daste.ui.json",actual)&&actual==payload);
 assert(dk::rollbackUiBundle(dir));assert(dk::readUiFile(dir+L"Daste.ui.json",actual)&&actual=="{}");
 DeleteFileW((dir+L"Daste.ui.json").c_str());DeleteFileW((dir+L"Daste.previous.json").c_str());assert(RemoveDirectoryW(dir.c_str()));
}
