#pragma once
#include <cstdint>
namespace dk {
struct PanelTheme {
 std::uint32_t bg,toolbar,active,foreground,muted,line,card,ink,cardMuted,selection,search;
};
inline constexpr PanelTheme darkPanel{0x242831,0x313640,0x3a3e46,0xf5f6fa,0xb9c4d2,0x414957,0x2d333d,0xf2f4f8,0xaebac9,0x8eb4ff,0x303640};
inline constexpr PanelTheme lightPanel{0xf1f3f6,0xe8ebef,0xe2e5e9,0x273244,0x566579,0xd4dbe4,0xfdfefe,0x242c39,0x627184,0x4778d2,0xfafbfd};
}
