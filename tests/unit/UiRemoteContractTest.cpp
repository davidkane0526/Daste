#include "UiRemoteContract.h"
#include <cassert>
int main(){
 dk::UiManifest m;
 const std::string hash(64,'a');
 auto valid=std::string("{\"version\":1,\"native\":14,\"revision\":2,\"size\":200,\"sha256\":\"")+hash+"\"}";
 assert(dk::parseUiManifest(valid,m)&&m.revision==2&&m.size==200);
 assert(dk::newerUi(m,1)&&!dk::newerUi(m,2)&&!dk::newerUi(m,3));
 assert(dk::remoteAssetPath(2)==L"/davidkane0526/Daste/releases/download/v0.1.0-alpha.14-a0002/Daste-UI-bundle.json");
 assert(dk::remoteAssetPath(0).empty()&&dk::remoteAssetPath(10000).empty());
 auto wrong=valid;wrong.replace(wrong.find("14"),2,"15");assert(!dk::parseUiManifest(wrong,m)&&m.revision==2);
 assert(!dk::parseUiManifest(valid+"x",m));assert(!dk::parseUiManifest("{\"native\":14}",m));
 wrong=valid;wrong.replace(wrong.find("\"size\""),6,"\"native\"");assert(!dk::parseUiManifest(wrong,m));
 wrong=valid;wrong.replace(wrong.find(hash),64,"not a digest");assert(!dk::parseUiManifest(wrong,m));
 wrong=valid;wrong.replace(wrong.find("200"),3,"9999");assert(!dk::parseUiManifest(wrong,m));
 auto empty=std::string("{\"version\":1,\"native\":14,\"revision\":0,\"size\":0,\"sha256\":\"")+std::string(64,'0')+"\"}";
 assert(dk::parseUiManifest(empty,m)&&!dk::newerUi(m,0));
}
