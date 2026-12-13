#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace dk {
// These settings are engine-specific capabilities, not portable clipboard
// formats. A replacement can implement them without the legacy schema.
enum class PanelBehavior { confirmDelete, pasteAfterSelection };
class IEngineCompatibility{
public:
 virtual ~IEngineCompatibility()=default;
 virtual bool panelBehavior(PanelBehavior) {return true;}
 virtual bool setPanelBehavior(PanelBehavior,bool) {return false;}
 virtual bool historyContains(std::int64_t id)=0;
 virtual void previewCreated(std::int64_t id,std::int32_t crc)=0;
 virtual void setLanguage(bool chinese)=0;
 virtual std::vector<std::u16string> captureFormats()=0;
 virtual void replaceCaptureFormats(const std::vector<std::u16string>& formats)=0;
 virtual void reloadCaptureFormats()=0;
 virtual std::int64_t clipCount()=0;
 virtual std::int64_t legacyReceivedCount()=0;
 virtual std::int64_t legacySentCount()=0;
 virtual void stopLegacyNetwork()=0;
 virtual bool protectedBoard(std::int64_t id)=0;
 virtual void pasteDispatched(const std::vector<std::int64_t>&){}
 virtual void pasteDispatchedWithOrder(const std::vector<std::int64_t>& ids,int updateOrderOverride){
  (void)updateOrderOverride;pasteDispatched(ids);
 }
 virtual std::size_t cleanupNativeHistory(){return 0;}
 virtual std::size_t deleteUnprotectedNativeHistory(){return 0;}
 virtual std::int64_t historyPosition(unsigned){return 0;}
 virtual std::int64_t historyPositionInGroup(unsigned offset,std::int64_t group){
  return group<=0?historyPosition(offset):0;
 }
 virtual std::int64_t copyBuffer(unsigned){return 0;}
 virtual bool backupNativeHistory(const std::string&){return false;}
 virtual std::int64_t nativeSyncReceivedCount(){return 0;}
 virtual std::int64_t nativeSyncSentCount(){return 0;}
};
}
