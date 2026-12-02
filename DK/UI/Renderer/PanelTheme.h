#pragma once
#include <cstdint>
namespace dk {
struct PanelTheme { std::uint32_t bg,toolbar,active,foreground,muted,line,card,ink,cardMuted,selection,search; };
inline constexpr PanelTheme darkPanel{0x151a22,0x202936,0x303b4b,0xf3f6fa,0xb4c0cf,0x3c4858,0x242d39,0xf4f7fb,0xb0bdcc,0xff9f0a,0x242d39};
inline constexpr PanelTheme lightPanel{0xe9eef4,0xf7f9fc,0xffffff,0x1d2938,0x536273,0xcdd6e0,0xffffff,0x1c2735,0x5b6b7d,0xff9f0a,0xf8fafc};
}
