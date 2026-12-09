#pragma once
#include <cstdint>
#include <string>
#include <string_view>
namespace dk {
// Application-owned settings only. Host engine settings and database changes
// are separate capabilities. Preserve signed 32-bit legacy numeric values.
class ISettingsStore {
public:
 virtual ~ISettingsStore()=default;
 virtual std::int32_t integer(std::u16string_view key,std::int32_t fallback)=0;
 virtual bool setInteger(std::u16string_view key,std::int32_t value)=0;
 virtual std::u16string text(std::u16string_view key,std::u16string_view fallback)=0;
 virtual bool setText(std::u16string_view key,std::u16string_view value)=0;
};
inline bool appSettingKey(std::u16string_view key)noexcept{
 return key.size()>5&&key.size()<=128&&key.substr(0,5)==u"Daste"&&key.find(u'\0')==key.npos;
}
// Host-specific DB location is an opaque scope for the application; this
// read-only seam grants neither migration nor authority to replace the DB.
class IHistoryLocation {
public:
 virtual ~IHistoryLocation()=default;
 virtual std::u16string activeLocation()=0;
};
}
