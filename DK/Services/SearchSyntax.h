#pragma once
#include "../Adapters/AdvancedSearch.h"

namespace dk {
enum class SearchToggle { body, glob, regex, reset };
struct SearchSyntax {
 bool literal=false,body=false,regex=false,glob=false;
 std::string_view prefix,term;
 explicit SearchSyntax(std::string_view input):term(input){
  auto consume=[&](std::string_view token){
   if(!term.starts_with(token))return false;
   term.remove_prefix(token.size());return true;
  };
  literal=consume(":text ");
  body=!literal&&consume(":body ");
  regex=!literal&&consume(":re ");
  glob=!literal&&!regex&&consume(":glob ");
  prefix=input.substr(0,input.size()-term.size());
 }
 std::string toggle(SearchToggle selection)const{
  std::string next;
  if(selection!=SearchToggle::reset){
   if(body!=(selection==SearchToggle::body))next=":body ";
   if(selection!=SearchToggle::regex&&glob!=(selection==SearchToggle::glob))next+=":glob ";
   if(selection!=SearchToggle::glob&&regex!=(selection==SearchToggle::regex))next+=":re ";
  }
  next+=term;
  return next;
 }
};
inline bool nativeVisualSearch(std::string_view input,int command,std::string_view app,std::string& next){
 const SearchSyntax parsed(input);
 if(parsed.literal)return false;
 std::string result;
 if(!visualSearchQuery(parsed.term,command,app,result))return false;
 next=std::string(parsed.prefix)+result;
 return next.size()<=4096;
}
}
