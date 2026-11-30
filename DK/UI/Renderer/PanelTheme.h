#pragma once
#include <cstdint>
namespace dk {
struct PanelTheme {
 std::uint32_t bg,toolbar,active,foreground,muted,line,card,ink,cardMuted,selection,search;
};
inline constexpr PanelTheme darkPanel{0x20242c,0x2e3541,0x43536c,0xf3f5fa,0xb9c5d6,0x414b5b,0xf7f8fb,0x202735,0x637083,0x75a9ff,0x2a303a};
inline constexpr PanelTheme lightPanel{0xf1f3f7,0xe3e8f0,0xd2e1ff,0x263248,0x516176,0xcbd3df,0xffffff,0x202735,0x56657a,0x3065c5,0xffffff};
}
