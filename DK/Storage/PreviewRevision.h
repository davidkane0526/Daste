#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace dk {
// Bounded exact bytes from the same read transaction as the preview.
// CRC alone is not a revision: legacy writers can leave it unchanged.
struct PreviewFormat {std::string name;std::vector<std::uint8_t> bytes;};
struct PreviewSnapshot {
 bool complete=false;
 int crc=0;
 std::vector<PreviewFormat> formats;
 bool has(const char* name)const{
  for(const auto& f:formats)if(f.name==name)return true;
  return false;
 }
 bool overwriteAllowed(bool rich)const{
  return complete&&has("CF_UNICODETEXT")&&(!has("Rich Text Format")||rich);
 }
};
inline constexpr int previewFormatLimit=65536;
inline bool previewFormatSupported(const std::string& name){
 return name=="CF_UNICODETEXT"||name=="CF_TEXT"||name=="Rich Text Format";
}
}
