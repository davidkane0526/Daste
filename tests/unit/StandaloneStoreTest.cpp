#include "../../DK/Standalone/DasteStore.h"
#include <cassert>
#include "../../DK/Standalone/PanelSettings.h"
int main(){
 using namespace dk::standalone;
 const PanelSettings custom{PanelColorMode::light,360,false,PanelMaterial::mica};
 const auto decoded=decodePanelSettings(encodePanelSettings(custom));
 assert(decoded.color==PanelColorMode::light&&decoded.width==360&&!decoded.hideOnDeactivate);
 assert(decoded.material==PanelMaterial::mica);
 const auto legacy=decodePanelSettings(std::array<std::uint32_t,4>{1,1,360,0});
 assert(legacy.color==PanelColorMode::light&&legacy.width==360&&!legacy.hideOnDeactivate);
 assert(legacy.material==PanelMaterial::solid);
 assert(decodePanelSettings(PanelSettingsRecord{2,1,360,0,99}).width==460);
 assert(decodePanelSettings(PanelSettingsRecord{2,9,360,0,1}).color==PanelColorMode::dark);
 assert(decodePanelSettings(PanelSettingsRecord{2,1,999,0,1}).width==460);
 assert(decodePanelSettings(PanelSettingsRecord{2,1,360,2,1}).hideOnDeactivate);

 using namespace dk;using namespace dk::standalone;DasteStore store;assert(store.open(":memory:"));assert(store.ready());
 ClipboardPayload text;const std::uint8_t bytes[]={0x44,0x00,0x61,0x00,0x73,0x00,0x74,0x00,0x65,0x00,0x00,0x00};
 assert(text.addCopy(ClipboardFormatId::unicodeText,bytes,sizeof(bytes))==ClipboardPayloadStatus::ok);
 auto first=store.save(text,"test.exe");assert(first&&*first>0);auto saved=store.load(*first);assert(saved&&*saved==text);
 auto rows=store.list();assert(rows.size()==1&&rows[0].id==*first&&rows[0].preview=="Daste");
 assert(store.setPinned(*first,true));assert(store.setFavorite(*first,true));rows=store.list("ast");assert(rows.size()==1&&rows[0].pinned&&rows[0].favorite);
 auto duplicate=store.save(text,"test.exe");assert(duplicate&&*duplicate==*first);assert(store.list().size()==1);
 ClipboardPayload image;assert(image.add(ClipboardFormatId::png,std::vector<std::uint8_t>{1,2,3,4})==ClipboardPayloadStatus::ok);
 auto second=store.save(image,"paint.exe");assert(second&&*second!=*first);auto imageData=store.load(*second);assert(imageData&&*imageData==image);
 const auto pinned=store.list({},1,true),recent=store.list({},1,false);
 assert(pinned.size()==1&&pinned.front().id==*first);
 assert(recent.size()==1&&recent.front().id==*second);
 assert(store.list("Daste",1,false).empty());
 const auto favorites=store.list({},10,{},true);
 assert(favorites.size()==1&&favorites.front().id==*first);
 assert(store.list({},10,false,true).empty());
 assert(store.remove(*first));assert(store.list().size()==1);assert(store.integrityCheck());store.close();assert(!store.ready());
}
