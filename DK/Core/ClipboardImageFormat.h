#pragma once
#include <string_view>
namespace dk {
// Win32 registered clipboard names are case-insensitive. Match only the exact
// ASCII tokens below for presentation; never rewrite stored or pasted names.
enum class ClipboardImageCodec { none,png,jpegXr,heif };
struct ClipboardImageName{std::string_view name;ClipboardImageCodec codec;};
inline constexpr ClipboardImageName clipboardImageNames[]={
 {"png",ClipboardImageCodec::png},{"image/png",ClipboardImageCodec::png},
 {"jpeg xr",ClipboardImageCodec::jpegXr},{"jxr",ClipboardImageCodec::jpegXr},
 {"image/jxr",ClipboardImageCodec::jpegXr},{"image/vnd.ms-photo",ClipboardImageCodec::jpegXr},
 {"avif",ClipboardImageCodec::heif},{"image/avif",ClipboardImageCodec::heif},
 {"heif",ClipboardImageCodec::heif},{"image/heif",ClipboardImageCodec::heif},
 {"heic",ClipboardImageCodec::heif},{"image/heic",ClipboardImageCodec::heif}
};
inline constexpr ClipboardImageCodec clipboardImageCodec(std::string_view name)noexcept{
 for(const auto& item:clipboardImageNames){
  if(name.size()!=item.name.size())continue;
  std::size_t i=0;
  for(;i<name.size();++i){
   const auto c=name[i];
   if((c>='A'&&c<='Z'?c+('a'-'A'):c)!=item.name[i])break;
  }
  if(i==name.size())return item.codec;
 }
 return ClipboardImageCodec::none;
}
inline constexpr bool extendedHdrName(std::string_view name)noexcept{
 const auto codec=clipboardImageCodec(name);
 return codec==ClipboardImageCodec::jpegXr||codec==ClipboardImageCodec::heif;
}
}
