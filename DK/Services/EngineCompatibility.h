#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace dk {
// These settings are engine-specific capabilities, not portable clipboard
// formats. A replacement can implement them without the legacy schema.
class IEngineCompatibility{
public:
 virtual ~IEngineCompatibility()=default;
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
};
}
