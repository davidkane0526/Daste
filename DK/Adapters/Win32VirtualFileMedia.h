#pragma once
#include <windows.h>
#include <shlobj.h>
#include <objidl.h>
#include <cstring>
#include <optional>
#include <string_view>
#include <type_traits>
#include "../Core/LocalNamedClipboard.h"
namespace dk::win32 {
// ANSI and Unicode DROPFILES both use offset-based, terminated lists.
// Validate the list without following any path or converting its bytes.
inline bool validNamedFileDrop(const std::vector<std::uint8_t>& bytes)noexcept{
 DROPFILES d{};if(bytes.size()<sizeof(d))return false;std::memcpy(&d,bytes.data(),sizeof(d));
 if(d.pFiles<sizeof(d)||d.pFiles>=bytes.size())return false;
 const std::size_t unit=d.fWide?2:1;if((d.fWide&&d.pFiles%2)||((bytes.size()-d.pFiles)%unit))return false;
 bool previousZero=false,hasName=false;std::size_t entries=0;
 for(std::size_t i=d.pFiles;i<bytes.size();i+=unit){
  const bool zero=bytes[i]==0&&(unit==1||bytes[i+1]==0);
  if(zero){if(!hasName)return false;if(previousZero)return entries>0;previousZero=true;++entries;}
  else{if(entries>=4096)return false;previousZero=false;hasName=true;}
 }
 return false;
}
inline constexpr unsigned virtualFileLimit=256;
inline constexpr std::string_view virtualDescriptorW="Daste.Media.V1/FileGroupW",virtualDescriptorA="Daste.Media.V1/FileGroupA",virtualContentPrefix="Daste.Media.V1/FileContents/";
inline CLIPFORMAT virtualW()noexcept{return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"FileGroupDescriptorW"));}
inline CLIPFORMAT virtualA()noexcept{return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"FileGroupDescriptor"));}
inline CLIPFORMAT virtualContent()noexcept{return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(L"FileContents"));}
inline std::optional<LONG> virtualIndex(std::string_view name)noexcept{
 if(name.substr(0,virtualContentPrefix.size())!=virtualContentPrefix)return {};
 name.remove_prefix(virtualContentPrefix.size());if(name.empty()||name.size()>3||(name.size()>1&&name.front()=='0'))return {};
 LONG n=0;for(auto c:name){if(c<'0'||c>'9')return {};n=n*10+c-'0';}if(n>=virtualFileLimit)return {};return n;
}
inline std::string virtualContentName(LONG i){return std::string(virtualContentPrefix)+std::to_string(i);}
template<class D> bool virtualSizes(const std::vector<std::uint8_t>& bytes,std::vector<std::optional<std::uint64_t>>& sizes){
 UINT count=0;if(bytes.size()<sizeof(count))return false;std::memcpy(&count,bytes.data(),sizeof(count));
 if(!count||count>virtualFileLimit||bytes.size()<sizeof(count)+count*sizeof(D))return false;
 sizes.clear();sizes.reserve(count);
 for(UINT i=0;i<count;++i){
  D d{};std::memcpy(&d,bytes.data()+sizeof(count)+i*sizeof(D),sizeof(D));
  // No filesystem writes here. Restrict this initial implementation to
  // regular basename-only virtual files, not directory trees or devices.
  if((d.dwFlags&FD_ATTRIBUTES)&&(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))return false;
  std::size_t n=0;for(;n<MAX_PATH&&d.cFileName[n];++n){const auto c=static_cast<std::make_unsigned_t<std::remove_reference_t<decltype(d.cFileName[n])>>>(d.cFileName[n]);if(c<32||c=='\\'||c=='/'||c==':'||c=='*'||c=='?'||c=='<'||c=='>'||c=='|'||c=='"')return false;}
  if(!n||n==MAX_PATH||d.cFileName[n-1]=='.'||d.cFileName[n-1]==' ')return false;
  if(d.dwFlags&FD_FILESIZE)sizes.push_back((static_cast<std::uint64_t>(d.nFileSizeHigh)<<32)|d.nFileSizeLow);
  else sizes.push_back(std::nullopt);
 }
 return true;
}
inline bool validateVirtualFiles(const LocalNamedFormats& formats){
 std::vector<std::optional<std::uint64_t>> sizes,other;
 const LocalNamedFormat* wide=nullptr,*ansi=nullptr;
 unsigned streams=0;for(const auto& f:formats){
  if(f.name==virtualDescriptorW){if(wide)return false;wide=&f;}
  else if(f.name==virtualDescriptorA){if(ansi)return false;ansi=&f;}
  else if(virtualIndex(f.name))++streams;
 }
 if(!wide&&!ansi)return streams==0;
 if(wide&&!virtualSizes<FILEDESCRIPTORW>(wide->bytes,sizes))return false;
 if(ansi){if(!virtualSizes<FILEDESCRIPTORA>(ansi->bytes,other))return false;if(wide&&sizes.size()!=other.size())return false;if(!wide)sizes=other;}
 if(streams!=sizes.size())return false;
 std::vector<bool> seen(sizes.size());
 for(const auto& f:formats)if(auto i=virtualIndex(f.name)){
  const auto index=static_cast<std::size_t>(*i);
  if(index>=sizes.size()||seen[index]||f.bytes.empty()||f.bytes[0]!=1)return false;seen[index]=true;
  const auto n=f.bytes.size()-1;if((sizes[index]&&*sizes[index]!=n)||(wide&&ansi&&other[index]&&*other[index]!=n))return false;
 }
 return true;
}
// Byte marker supports a zero-length virtual file without weakening the
// generic nonempty format contract. Output is always an owned IStream.
inline bool restoreNamedStream(const std::vector<std::uint8_t>& bytes,STGMEDIUM& m,bool indexed)noexcept{
 if(bytes.empty()||(indexed&&bytes[0]!=1)||bytes.size()>localNamedByteLimit)return false;
 IStream* stream=nullptr;if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream))||!stream)return false;
 ULONG n=0;const auto offset=indexed?1u:0u;const auto size=static_cast<ULONG>(bytes.size()-offset);
 if(size&&(FAILED(stream->Write(bytes.data()+offset,size,&n))||n!=size)){stream->Release();return false;}
 LARGE_INTEGER zero{};if(FAILED(stream->Seek(zero,STREAM_SEEK_SET,nullptr))){stream->Release();return false;}
 m={};m.tymed=TYMED_ISTREAM;m.pstm=stream;return true;
}
inline bool restoreVirtualStream(const std::vector<std::uint8_t>& bytes,STGMEDIUM& m)noexcept{return restoreNamedStream(bytes,m,true);}
}
