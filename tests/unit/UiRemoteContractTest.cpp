#include "UiRemoteContract.h"
#include <cassert>
int main(){
 int v=-1;
 assert(std::wstring(dk::remoteManifestPath)==L"/davidkane0526/Daste/main/ui/channel-alpha34.json");
 assert(std::wstring(dk::nativeManifestPath)==L"/davidkane0526/Daste/main/ui/native-release.txt");assert(dk::parseNativeVersion("DASTE-NATIVE 1 19\n",v)&&v==19);
 assert(dk::parseNativeVersion("DASTE-NATIVE 1 18\r\n",v)&&v==18);
 for(auto s:{"DASTE-NATIVE 1 019","DASTE-NATIVE 1 -1","DASTE-NATIVE 2 19","DASTE-NATIVE 1 10000","DASTE-NATIVE 1 19-a0001","DASTE-NATIVE 1 19\nextra"})assert(!dk::parseNativeVersion(s,v)&&v==18);
 assert(dk::nativeReleaseUrl(19)==L"https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.19");assert(dk::nativeReleaseUrl(0).empty());
 assert(std::wstring(dk::standaloneManifestPath)==L"/davidkane0526/Daste/main/ui/daste-release.txt");
 assert(dk::parseStandaloneVersion("DASTE-STANDALONE 1 0\n",v)&&v==0);
 assert(dk::parseStandaloneVersion("DASTE-STANDALONE 1 186\r\n",v)&&v==186);
 for(auto s:{"DASTE-NATIVE 1 167","DASTE-STANDALONE 1 166","DASTE-STANDALONE 1 0167","DASTE-STANDALONE 2 167","DASTE-STANDALONE 1 10000","DASTE-STANDALONE 1 167\nextra"})assert(!dk::parseStandaloneVersion(s,v)&&v==186);
 // Beta pointer: separate path and prefix, so neither file can stand in for the other.
 assert(std::wstring(dk::betaManifestPath)==L"/davidkane0526/Daste/main/ui/daste-beta.txt");
 assert(dk::parseBetaVersion("DASTE-BETA 1 0\n",v)&&v==0);assert(dk::parseBetaVersion("DASTE-BETA 1 231\r\n",v)&&v==231);
 for(auto s:{"DASTE-STANDALONE 1 232","DASTE-BETA 1 166","DASTE-BETA 1 0232","DASTE-BETA 2 232","DASTE-BETA 1 10000","DASTE-BETA 1 232\nextra","DASTE-BETA 1 "})assert(!dk::parseBetaVersion(s,v)&&v==231);
 assert(!dk::parseStandaloneVersion("DASTE-BETA 1 232",v)&&v==231);
 using dk::UpdateChannel;
 assert(dk::updateChannelFrom(0)==UpdateChannel::stable&&dk::updateChannelFrom(1)==UpdateChannel::beta&&dk::updateChannelFrom(2)==UpdateChannel::stable&&dk::updateChannelFrom(-1)==UpdateChannel::stable);
 auto target=[](UpdateChannel c,int stable,int beta,int installed,int version,bool isBeta){const auto t=dk::programTarget(c,stable,beta,installed);return t.version==version&&t.beta==isBeta;};
 assert(target(UpdateChannel::stable,229,231,229,229,false)); // stable never sees a beta
 assert(target(UpdateChannel::stable,-1,231,229,-1,false));
 assert(target(UpdateChannel::beta,229,231,229,231,true));
 assert(target(UpdateChannel::beta,232,231,231,232,false));   // stable overtook the beta
 assert(target(UpdateChannel::beta,231,231,229,231,false));   // promoted beta
 assert(target(UpdateChannel::beta,229,0,229,229,false));     // no beta published yet
 assert(target(UpdateChannel::beta,-1,231,229,231,true));
 assert(target(UpdateChannel::beta,-1,0,229,-1,false));
 assert(target(UpdateChannel::beta,230,-1,229,230,false));    // beta pointer unavailable
 assert(target(UpdateChannel::beta,229,-1,229,-1,false));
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
