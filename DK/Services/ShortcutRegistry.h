#pragma once
#include "ShortcutPolicy.h"
#include <string>
#include <optional>
#include <vector>
namespace dk {
// Logical slots are stable; encoded chords are backend-specific. Never
// persist a native handle or a list index into a vendor hotkey collection.
enum class ShortcutGroup { primary, activation, position, save, buffer, textOnly, positionPlain };
struct ShortcutSlot{ShortcutGroup group=ShortcutGroup::primary;unsigned index=0;};
inline unsigned shortcutSlotCount(ShortcutGroup g)noexcept{
 switch(g){case ShortcutGroup::primary:case ShortcutGroup::textOnly:return 1;
 case ShortcutGroup::activation:case ShortcutGroup::save:return 2;
 case ShortcutGroup::position:case ShortcutGroup::positionPlain:return 10;
 case ShortcutGroup::buffer:return 15;}return 0;
}
inline bool validShortcutSlot(ShortcutSlot s)noexcept{return s.index<shortcutSlotCount(s.group);}
enum class HistoryShortcutAction{pasteOrOpen,copyToGroup};
struct HistoryShortcut{std::int64_t id=0;HistoryShortcutAction action=HistoryShortcutAction::pasteOrOpen;std::uint32_t code=0;bool global=false,group=false;};
inline bool validHistoryShortcutCode(std::uint32_t code){return !code||(code<=65535&&(code&255)&&!((code>>8)&~15u));}
struct ShortcutBinding{
 bool available=false;
 std::uint32_t code=0;
 std::u16string display;
 ShortcutReport report;
 bool global=true;
};
enum class ShortcutEditStatus{applied,unchanged,conflict,unavailable,failed};
struct ShortcutEditResult{ShortcutEditStatus status=ShortcutEditStatus::failed;std::uint32_t nativeError=0;};
struct ShortcutDiagnostic{
 std::u16string name,chord;
 ShortcutReport report;
 bool disabled=false;
};
class IShortcutRegistry{
public:
 virtual ~IShortcutRegistry()=default;
 virtual ShortcutBinding binding(ShortcutSlot)=0;
 virtual std::u16string describe(std::uint32_t code)=0;
 virtual ShortcutEditResult change(ShortcutSlot,std::uint32_t code)=0;
 virtual std::vector<ShortcutDiagnostic> diagnostics(bool chinese)=0;
 virtual ShortcutBinding historyBinding(std::int64_t,HistoryShortcutAction){return {};}
 virtual ShortcutEditResult changeHistory(std::int64_t,HistoryShortcutAction,std::uint32_t,bool global=true){return {ShortcutEditStatus::unavailable};}
 virtual std::optional<HistoryShortcut> panelHistoryCommand(std::uint32_t){return {};}
 virtual void refreshHistory()noexcept{}
};
}
