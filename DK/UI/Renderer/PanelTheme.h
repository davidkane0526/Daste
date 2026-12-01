#pragma once
#include <cstdint>
namespace dk {
struct PanelTheme {
 std::uint32_t bg,toolbar,active,foreground,muted,line,card,ink,cardMuted,selection,search;
};
inline constexpr PanelTheme darkPanel{0x20252e,0x303746,0x405673,0xf3f5fa,0xb9c5d6,0x414b5b,0xf7f8fb,0x202735,0x637083,0x75a9ff,0x2a303a};
inline constexpr PanelTheme lightPanel{0xf3f5f8,0xe7ebf2,0xdce8fa,0x263248,0x516176,0xcbd3df,0xffffff,0x202735,0x56657a,0x3065c5,0xffffff};
}
