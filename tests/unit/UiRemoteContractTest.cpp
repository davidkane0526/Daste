#include "UiRemoteContract.h"
#include <cassert>
int main(){
 int v=-1;
 assert(std::wstring(dk::remoteManifestPath)==L"/davidkane0526/Daste/main/ui/channel-alpha34.json");
 assert(std::wstring(dk::nativeManifestPath)==L"/davidkane0526/Daste/main/ui/native-release.txt");assert(dk::parseNativeVersion("DASTE-NATIVE 1 19\n",v)&&v==19);
 assert(dk::parseNativeVersion("DASTE-NATIVE 1 18\r\n",v)&&v==18);
 for(auto s:{"DASTE-NATIVE 1 019","DASTE-NATIVE 1 -1","DASTE-NATIVE 2 19","DASTE-NATIVE 1 10000","DASTE-NATIVE 1 19-a0001","DASTE-NATIVE 1 19\nextra"})assert(!dk::parseNativeVersion(s,v)&&v==18);
 assert(dk::nativeReleaseUrl(19)==L"https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.19");assert(dk::nativeReleaseUrl(0).empty());
 assert(std::wstring(dk::standaloneManifestPath)==L"/davidkane0526/Daste/main/ui/standalone-release.txt");
 assert(dk::parseStandaloneVersion("DASTE-STANDALONE 1 0\n",v)&&v==0);
 assert(dk::parseStandaloneVersion("DASTE-STANDALONE 1 167\r\n",v)&&v==167);
 for(auto s:{"DASTE-NATIVE 1 167","DASTE-STANDALONE 1 166","DASTE-STANDALONE 1 0167","DASTE-STANDALONE 2 167","DASTE-STANDALONE 1 10000","DASTE-STANDALONE 1 167\nextra"})assert(!dk::parseStandaloneVersion(s,v)&&v==167);
 dk::UiManifest m;
 const std::string hash(64,'a');
 auto valid=std::string("{\"version\":1,\"native\":34,\"revision\":2,\"size\":200,\"sha256\":\"")+hash+"\"}";
 assert(dk::parseUiManifest(valid,m)&&m.revision==2&&m.size==200);
 assert(dk::newerUi(m,1)&&!dk::newerUi(m,2)&&!dk::newerUi(m,3));
 assert(dk::remoteAssetPath(2)==L"/davidkane0526/Daste/releases/download/v0.1.0-alpha.34-a0002/Daste-UI-bundle.json");
 assert(dk::remoteAssetPath(0).empty()&&dk::remoteAssetPath(10000).empty());
 auto wrong=valid;wrong.replace(wrong.find("34"),2,"24");assert(!dk::parseUiManifest(wrong,m)&&m.revision==2);
 assert(!dk::parseUiManifest(valid+"x",m));assert(!dk::parseUiManifest("{\"native\":34}",m));
 wrong=valid;wrong.replace(wrong.find("\"size\""),6,"\"native\"");assert(!dk::parseUiManifest(wrong,m));
 wrong=valid;wrong.replace(wrong.find(hash),64,"not a digest");assert(!dk::parseUiManifest(wrong,m));
 wrong=valid;wrong.replace(wrong.find("200"),3,"9999");assert(!dk::parseUiManifest(wrong,m));
 auto empty=std::string("{\"version\":1,\"native\":34,\"revision\":0,\"size\":0,\"sha256\":\"")+std::string(64,'0')+"\"}";
 assert(dk::parseUiManifest(empty,m)&&!dk::newerUi(m,0));
}
