#pragma once
#include <string_view>
namespace dk {
// Permit a deliberately small text/paragraph/font/color RTF subset. Never
// stream objects, fields, pictures, binary data, unknown destinations or URLs.
inline bool safeTextRtf(std::string_view s){
 if(s.size()<7||s.size()>65536||s.substr(0,6)!="{\\rtf1"||s.back()!='}')return false;
 auto alpha=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');};
 auto digit=[](char c){return c>='0'&&c<='9';};
 auto hex=[&](char c){return digit(c)||(c>='a'&&c<='f')||(c>='A'&&c<='F');};
 constexpr std::string_view words=" rtf ansi ansicpg deff deflang deflangfe fonttbl colortbl f fnil froman fswiss fmodern fscript fdecor ftech fbidi fcharset fprq red green blue viewkind uc u pard plain lang langfe fs b i ul ulnone strike cf highlight par line tab ql qr qc qj li ri fi sb sa sl slmult super sub nosupersub ltrch rtlch ltrpar rtlpar ";
 int depth=0;
 for(std::size_t i=0;i<s.size();){
   char c=s[i++];
   if(c=='{'){if(++depth>32)return false;continue;}
   if(c=='}'){if(--depth<0||(depth==0&&i!=s.size()))return false;continue;}
   if(!depth)return false;
   if(c!='\\'){if(static_cast<unsigned char>(c)<32&&c!='\r'&&c!='\n'&&c!='\t')return false;continue;}
   if(i==s.size())return false;
   c=s[i++];
   if(c=='\\'||c=='{'||c=='}'||c=='~'||c=='-'||c=='_')continue;
   if(c=='\''){if(i+2>s.size()||!hex(s[i])||!hex(s[i+1]))return false;i+=2;continue;}
   if(!alpha(c))return false;
   auto begin=i-1;while(i<s.size()&&alpha(s[i]))++i;
   auto w=s.substr(begin,i-begin);
   auto pos=words.find(w);
   if(pos==words.npos||!pos||words[pos-1]!=' '||pos+w.size()>=words.size()||words[pos+w.size()]!=' '){
     // find() can first match a prefix of another permitted word.
     bool found=false;
     for(std::size_t p=1;p<words.size();){auto e=words.find(' ',p);if(e==words.npos)break;if(words.substr(p,e-p)==w){found=true;break;}p=e+1;}
     if(!found)return false;
   }
   bool neg=i<s.size()&&s[i]=='-';if(neg)++i;
   unsigned n=0;auto first=i;
   while(i<s.size()&&digit(s[i])){if(i-first>=6)return false;n=n*10+unsigned(s[i++]-'0');}
   if(neg&&i==first)return false;
   if(i!=first){
     if(n>65535)return false;
     if(w=="fs"&&(neg||n<2||n>144))return false;
     if((w=="red"||w=="green"||w=="blue")&&(neg||n>255))return false;
     if(w=="uc"&&(neg||n>4))return false;
     if(w=="u"&&n>32768&&neg)return false;
     if((w=="li"||w=="ri"||w=="fi"||w=="sb"||w=="sa"||w=="sl")&&n>14400)return false;
   }
   if(i<s.size()&&s[i]==' ')++i;
 }
 return depth==0;
}
}
