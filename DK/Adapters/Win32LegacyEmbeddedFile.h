#pragma once
#include "Win32VirtualFileMedia.h"
#include <bcrypt.h>
#include <algorithm>
namespace dk::win32 {
// Pinned Ditto AddFileDataToData: UTF-8 original path NUL, 32 hex MD5
// NUL, then file bytes. Convert only on explicitly requested local paste.
// Never open the source path, contact an old peer or write to disk.
inline bool legacyFileDigest(const std::uint8_t* data,std::size_t n,const std::uint8_t* hex)noexcept{
 BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
 struct Guard{BCRYPT_ALG_HANDLE& a;BCRYPT_HASH_HANDLE& h;~Guard(){if(h)BCryptDestroyHash(h);if(a)BCryptCloseAlgorithmProvider(a,0);}} guard{alg,hash};
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_MD5_ALGORITHM,nullptr,0)<0)return false;
 if(BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)<0)return false;
 if(n&&BCryptHashData(hash,const_cast<PUCHAR>(data),static_cast<ULONG>(n),0)<0)return false;
 UCHAR result[16]{};if(BCryptFinishHash(hash,result,sizeof(result),0)<0)return false;
 auto digit=[](unsigned char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;};
 for(unsigned i=0;i<16;++i){const int a=digit(hex[2*i]),b=digit(hex[2*i+1]);if(a<0||b<0||result[i]!=(a*16+b))return false;}return true;
}
inline bool projectLegacyEmbeddedFiles(const LocalNamedFormats& input,LocalNamedFormats& out){
 if(!validLocalNamedFormats(input))return false;
 bool embedded=false;for(const auto& f:input)if(f.name=="Ditto File Data")embedded=true;
 if(!embedded){out=input;return true;}
 // Do not replace or combine a remote path or an unrelated data object.
 std::vector<FILEDESCRIPTORW> descriptors;LocalNamedFormats streams;
 for(const auto& f:input){
  if(f.name!="Ditto File Data"||descriptors.size()>=virtualFileLimit)return false;
  const auto& b=f.bytes;auto pathEnd=std::find(b.begin(),b.end(),0);
  const auto pathSize=static_cast<std::size_t>(pathEnd-b.begin());
  if(!pathSize||pathSize>32768||pathSize+34>b.size()||b[pathSize+33]!=0)return false;
  const auto offset=pathSize+34,size=b.size()-offset;
  if(!legacyFileDigest(b.data()+offset,size,b.data()+pathSize+1))return false;
  std::string_view path(reinterpret_cast<const char*>(b.data()),pathSize);
  auto slash=path.find_last_of("\\/");auto base=slash==path.npos?path:path.substr(slash+1);
  if(base.empty()||base.size()>1024)return false;
  FILEDESCRIPTORW d{};const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,base.data(),static_cast<int>(base.size()),d.cFileName,MAX_PATH-1);
  if(count<=0)return false;
  d.dwFlags=FD_FILESIZE|FD_ATTRIBUTES;d.dwFileAttributes=FILE_ATTRIBUTE_NORMAL;
  d.nFileSizeLow=static_cast<DWORD>(size);d.nFileSizeHigh=0;
  for(const auto& previous:descriptors)if(_wcsicmp(previous.cFileName,d.cFileName)==0)return false;
  std::vector<std::uint8_t> stream{1};stream.insert(stream.end(),b.begin()+offset,b.end());
  streams.push_back({virtualContentName(static_cast<LONG>(descriptors.size())),std::move(stream)});descriptors.push_back(d);
 }
 if(descriptors.empty())return false;
 const auto count=static_cast<UINT>(descriptors.size());std::vector<std::uint8_t> group(sizeof(count)+count*sizeof(FILEDESCRIPTORW));
 std::memcpy(group.data(),&count,sizeof(count));std::memcpy(group.data()+sizeof(count),descriptors.data(),count*sizeof(FILEDESCRIPTORW));
 out={{std::string(virtualDescriptorW),std::move(group)}};
 for(auto& f:streams)out.push_back(std::move(f));
 return validLocalNamedFormats(out)&&validateVirtualFiles(out);
}
}
