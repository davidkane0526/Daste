#pragma once
#include "HistoryUsage.h"
#include "../Core/ContentPattern.h"
#include "../Sync/ClipPayload.h"
#include <atomic>
#include "../Services/SearchSyntax.h"
#include "../Services/ContentExclusions.h"

namespace dk::history_search {
using namespace sqlite_write;

// Keep filtering in the same SQL statement as pagination and pin ordering.
// The first term uses ?2. Parameters 1 and 3..6 belong to the repository.
struct Query {
 std::vector<std::string> values;
 std::string predicate;
 Query(sqlite3* db,std::string_view input,bool board=false){
  const SearchSyntax mode(input);
  const auto advanced=mode.literal?AdvancedSearch{}:parseAdvancedSearch(mode.term);
  if(!advanced.valid)throw std::invalid_argument("invalid filters");
  auto parameter=[&](std::string_view value){
   values.emplace_back(value);
   return std::string("?")+std::to_string(values.size()==1?2:values.size()+5);
  };
  const bool aliases=!mode.body&&history_usage::available(db);
  auto appendTerm=[&](std::string_view text){
   const auto bound=parameter(text);
   auto match=[&](std::string field){
    if(mode.regex)return "dk_pattern("+bound+","+field+")";
    if(mode.glob)return "dk_wildcard(lower("+bound+"),lower("+field+"))";
    return "instr(lower("+field+"),lower("+bound+"))>0";
   };
   if(!predicate.empty())predicate+=" AND ";
   if(mode.body){
    predicate+=match("coalesce((SELECT dk_body(f.bytes,0) FROM imported_formats f "
     "WHERE f.clip_id=clips.id AND f.format_name='CF_UNICODETEXT' AND length(f.bytes)<=16777216 "
     "ORDER BY f.ordinal LIMIT 1),dk_body(clips.payload,1))");
   }else{
    predicate+="("+match("title");
    if(aliases)predicate+=" OR EXISTS(SELECT 1 FROM native_clip_usage u WHERE u.clip_id=clips.id AND "+match("u.quick_paste")+")";
    predicate+=")";
   }
  };
  if(!advanced.active&&!mode.term.empty())appendTerm(mode.term);
  for(const auto& term:advanced.terms)appendTerm(term);
  if(predicate.empty())predicate="1";
  if(advanced.favorite)predicate+=" AND favorite>0";
  if(advanced.pinned)predicate+=board?" AND group_pin<>-2147483647":" AND pin<>-2147483647";
  if(advanced.kind)predicate+=" AND kind="+std::to_string(advanced.kind);
  if(!advanced.app.empty())predicate+=" AND instr(lower(dk_owner(source)),lower("+parameter(advanced.app)+"))>0";
  if(!advanced.from.empty()){
   // Clips from other PCs carry a receipt (and, by default, a "sync:" source);
   // clips from a phone an "iphone:" or "android:" source; everything else was copied here.
   const bool receipts=[&]{try{auto q=prepare(db,"SELECT 1 FROM sqlite_master WHERE type='table' AND name='native_receipts'");return sqlite3_step(q.get())==SQLITE_ROW;}catch(...){return false;}}();
   const std::string received=receipts?"EXISTS(SELECT 1 FROM native_receipts r WHERE r.clip_id=clips.id)":"0";
   if(advanced.from=="iphone")predicate+=" AND substr(source,1,7)='iphone:'";
   else if(advanced.from=="android")predicate+=" AND substr(source,1,8)='android:'";
   else if(advanced.from=="local")predicate+=" AND substr(source,1,7)<>'iphone:' AND substr(source,1,8)<>'android:' AND substr(source,1,5)<>'sync:' AND NOT "+received;
   else if(advanced.from=="sync")predicate+=" AND (substr(source,1,5)='sync:' OR "+received+")";
   else{
    const auto device=parameter(advanced.from.substr(5));
    predicate+=" AND (lower(source)='sync:'||"+device;
    if(receipts)predicate+=" OR EXISTS(SELECT 1 FROM native_receipts r WHERE r.clip_id=clips.id AND lower(substr(r.origin,1,length("+device+")))="+device+")";
    predicate+=")";
   }
  }
 }
 void bind(sqlite3_stmt* statement)const{
  for(std::size_t i=0;i<values.size();++i)
   require(sqlite3_bind_text(statement,i?static_cast<int>(i)+6:2,values[i].data(),static_cast<int>(values[i].size()),SQLITE_TRANSIENT)==SQLITE_OK);
 }
};

inline void owner(sqlite3_context* context,int,sqlite3_value** args)noexcept{
 try{
  const auto* raw=reinterpret_cast<const char*>(sqlite3_value_text(args[0]));
  if(!raw)return;
  auto name=rules::sourceBasename(raw);
  sqlite3_result_text(context,name.data(),static_cast<int>(name.size()),SQLITE_TRANSIENT);
 }catch(...){sqlite3_result_error_nomem(context);}
}

inline void body(sqlite3_context* context,int,sqlite3_value** args)noexcept{
 if(sqlite3_value_type(args[0])!=SQLITE_BLOB)return;
 const auto size=sqlite3_value_bytes(args[0]);
 if(size<=0||size>static_cast<int>(ClipboardPayload::maxBytes))return;
 const auto* data=static_cast<const std::uint8_t*>(sqlite3_value_blob(args[0]));
 if(!data)return;
 try{
  std::optional<ClipboardPayload> payload;
  std::size_t n=static_cast<std::size_t>(size);
  if(sqlite3_value_int(args[1])){
   payload=sync::decodeClip(data,n);
   if(!payload)return;
   const auto* item=payload->find(ClipboardFormatId::unicodeText);
   if(!item||item->encoding!=ClipboardDataEncoding::utf16LittleEndian)return;
   data=item->bytes.data();n=item->bytes.size();
  }
  if(n%2)return;
  for(std::size_t i=0;i<n;i+=2)if(!data[i]&&!data[i+1]){
   sqlite3_result_text16le(context,data,static_cast<int>(i),SQLITE_TRANSIENT);
   return;
  }
 }catch(...){sqlite3_result_error_nomem(context);}
}

template<bool wildcard>
inline void pattern(sqlite3_context* context,int,sqlite3_value** args)noexcept{
 if(sqlite3_value_type(args[1])==SQLITE_NULL)return;
 try{
  auto value=[](sqlite3_value* v){
   auto p=static_cast<const char16_t*>(sqlite3_value_text16(v));
   if(!p)throw std::bad_alloc();
   return std::u16string_view(p,static_cast<std::size_t>(sqlite3_value_bytes16(v))/2);
  };
  auto* cached=static_cast<ContentPattern*>(sqlite3_get_auxdata(context,0));
  std::unique_ptr<ContentPattern> fresh;
  if(!cached){
   auto compiled=wildcard?ContentPattern::wildcard(value(args[0])):ContentPattern::compile(value(args[0]));
   if(!compiled){sqlite3_result_error(context,"Invalid search pattern",-1);return;}
   fresh=std::make_unique<ContentPattern>(std::move(*compiled));
   cached=fresh.get();
  }
  std::size_t budget=64*1024*1024;
  const auto match=cached->search(value(args[1]),budget,static_cast<const std::atomic_bool*>(sqlite3_user_data(context)));
  if(!match){sqlite3_result_error_toobig(context);return;}
  sqlite3_result_int(context,*match);
  if(fresh)sqlite3_set_auxdata(context,0,fresh.release(),[](void* p){delete static_cast<ContentPattern*>(p);});
 }catch(...){sqlite3_result_error_nomem(context);}
}

inline void install(sqlite3* db,const std::atomic_bool* cancel){
 require(sqlite3_create_function_v2(db,"dk_owner",1,SQLITE_UTF8|SQLITE_DIRECTONLY,nullptr,owner,nullptr,nullptr,nullptr)==SQLITE_OK);
 require(sqlite3_create_function_v2(db,"dk_body",2,SQLITE_UTF8|SQLITE_DIRECTONLY,nullptr,body,nullptr,nullptr,nullptr)==SQLITE_OK);
 require(sqlite3_create_function_v2(db,"dk_pattern",2,SQLITE_UTF16|SQLITE_DIRECTONLY,const_cast<std::atomic_bool*>(cancel),pattern<false>,nullptr,nullptr,nullptr)==SQLITE_OK);
 require(sqlite3_create_function_v2(db,"dk_wildcard",2,SQLITE_UTF16|SQLITE_DIRECTONLY,const_cast<std::atomic_bool*>(cancel),pattern<true>,nullptr,nullptr,nullptr)==SQLITE_OK);
}
}
