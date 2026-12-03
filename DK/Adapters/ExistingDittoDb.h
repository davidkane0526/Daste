#pragma once
// Included after Ditto's PCH: the upstream SQLite API is already declared.
#include <windows.h>
#include <shlobj.h>
#include <string>
#include <vector>
namespace dk {
inline bool nativeDaste(){
 wchar_t v[4]{};return !(GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",v,4)==1&&v[0]==L'0');
}
inline bool debugSession(){
 wchar_t v[4]{};return GetEnvironmentVariableW(L"DASTE_DEBUG_SESSION",v,4)==1&&v[0]==L'1';
}
inline bool existingLocalDb(const wchar_t* path){
 if(!path||!*path)return false;
 auto attr=GetFileAttributesW(path);return attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_DIRECTORY);
}
inline bool compatibleDittoDb(const wchar_t* path){
 if(!existingLocalDb(path))return false;
 int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,nullptr,0,nullptr,nullptr);if(n<=1)return false;
 std::string u(static_cast<size_t>(n),'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,u.data(),n,nullptr,nullptr))return false;
 sqlite3* db=nullptr;int rc=sqlite3_open_v2(u.c_str(),&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);
 if(rc!=SQLITE_OK){if(db)sqlite3_close(db);return false;}
 sqlite3_busy_timeout(db,500);
 const char* statements[]={
   "SELECT lID,lDate,mText,lShortCut,lDontAutoDelete,CRC,bIsGroup,lParentID,QuickPasteText,clipOrder,clipGroupOrder,stickyClipOrder,stickyClipGroupOrder,globalShortCut FROM Main LIMIT 0",
   "SELECT lID,lParentID,strClipBoardFormat,ooData FROM Data LIMIT 0",
   "SELECT lID,TypeText FROM Types LIMIT 0",
   "SELECT lID,lClipID,lCopyBuffer FROM CopyBuffers LIMIT 0",
   "SELECT clipID,modifiedDate FROM MainDeletes LIMIT 0"
 };
 bool ok=true;for(auto sql:statements){sqlite3_stmt* st=nullptr;rc=sqlite3_prepare_v2(db,sql,-1,&st,nullptr);if(rc!=SQLITE_OK||sqlite3_step(st)!=SQLITE_DONE)ok=false;sqlite3_finalize(st);if(!ok)break;}
 sqlite3_close(db);return ok;
}
inline std::wstring expandedPath(const wchar_t* input){
 if(!input||!*input)return {};
 wchar_t b[32768]{};auto n=ExpandEnvironmentStringsW(input,b,static_cast<DWORD>(sizeof(b)/sizeof(*b)));
 return n&&n<sizeof(b)/sizeof(*b)?std::wstring(b):std::wstring{};
}
inline std::wstring environmentPath(const wchar_t* name){
 DWORD n=GetEnvironmentVariableW(name,nullptr,0);if(!n||n>32768)return {};
 std::vector<wchar_t> value(n);DWORD got=GetEnvironmentVariableW(name,value.data(),n);
 return got&&got<n?std::wstring(value.data(),got):std::wstring{};
}
inline std::wstring registryDittoDb(){
 DWORD bytes=0,type=0;
 LONG rc=RegGetValueW(HKEY_CURRENT_USER,L"Software\\Ditto",L"DBPath3",RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,&type,nullptr,&bytes);
 if(rc!=ERROR_SUCCESS||bytes<sizeof(wchar_t)||bytes>65536)return {};
 std::vector<wchar_t> value(bytes/sizeof(wchar_t)+1);
 rc=RegGetValueW(HKEY_CURRENT_USER,L"Software\\Ditto",L"DBPath3",RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,&type,value.data(),&bytes);
 if(rc!=ERROR_SUCCESS)return {};
 return expandedPath(value.data());
}
inline std::string sqliteUtf8Path(const wchar_t* path){
 if(!path||!*path)return {};
 int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,nullptr,0,nullptr,nullptr);if(n<=1)return {};
 std::string out(static_cast<std::size_t>(n),'\0');
 if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,out.data(),n,nullptr,nullptr))return {};
 out.resize(static_cast<std::size_t>(n-1));return out;
}
inline bool sameDatabasePath(const std::wstring& a,const std::wstring& b){
 if(a.empty()||b.empty())return false;
 wchar_t aa[32768]{},bb[32768]{};
 DWORD na=GetFullPathNameW(a.c_str(),32768,aa,nullptr),nb=GetFullPathNameW(b.c_str(),32768,bb,nullptr);
 if(!na||na>=32768||!nb||nb>=32768)return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
 return CompareStringOrdinal(aa,-1,bb,-1,TRUE)==CSTR_EQUAL;
}
inline std::wstring discoverDittoDb(){
 // Prefer an adjacent portable database, then the original installed Ditto database.
 wchar_t exe[32768]{};auto n=GetModuleFileNameW(nullptr,exe,32768);
 if(n&&n<32768){std::wstring dir(exe,n);auto slash=dir.find_last_of(L"\\/");if(slash!=std::wstring::npos){auto p=dir.substr(0,slash+1)+L"Ditto.db";if(compatibleDittoDb(p.c_str()))return p;}}
 if(debugSession())return {};
 auto configured=registryDittoDb();if(compatibleDittoDb(configured.c_str()))return configured;
 auto roaming=environmentPath(L"APPDATA");
 if(!roaming.empty()){auto p=roaming+L"\\Ditto\\Ditto.db";if(compatibleDittoDb(p.c_str()))return p;}
 auto local=environmentPath(L"LOCALAPPDATA");
 if(!local.empty()){
   auto p=local+L"\\Packages\\60145ScottBrogden.ditto-cp_n6b029mg40na2\\LocalCache\\Local\\Ditto_WindowsApp\\Ditto.db";
   if(compatibleDittoDb(p.c_str()))return p;
   auto packages=local+L"\\Packages\\*ditto*";
   WIN32_FIND_DATAW item{};HANDLE h=FindFirstFileW(packages.c_str(),&item);
   if(h!=INVALID_HANDLE_VALUE){
     do{if((item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!(item.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)){
       auto candidate=local+L"\\Packages\\"+item.cFileName+L"\\LocalCache\\Local\\Ditto_WindowsApp\\Ditto.db";
       if(compatibleDittoDb(candidate.c_str())){FindClose(h);return candidate;}
     }}while(FindNextFileW(h,&item));FindClose(h);
   }
 }
 return {};
}
inline std::wstring defaultDasteDatabasePath(){
 auto roaming=environmentPath(L"APPDATA");if(roaming.empty())return {};
 auto directory=roaming+L"\\Daste";auto attr=GetFileAttributesW(directory.c_str());
 if(attr==INVALID_FILE_ATTRIBUTES){if(!CreateDirectoryW(directory.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return {};attr=GetFileAttributesW(directory.c_str());}
 if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY))return {};
 return directory+L"\\Daste.db";
}
inline std::wstring importedDatabasePath(const std::wstring& current){
 auto slash=current.find_last_of(L"\\/");if(slash==std::wstring::npos)return {};
 auto dir=current.substr(0,slash+1);
 for(unsigned i=0;i<100;++i){
   std::wstring name=L"Daste-Ditto-imported";if(i)name+=L"-"+std::to_wstring(i+1);
   auto candidate=dir+name+L".db";if(GetFileAttributesW(candidate.c_str())==INVALID_FILE_ATTRIBUTES)return candidate;
 }
 return {};
}
inline bool backupDittoDb(const wchar_t* source,const wchar_t* destination){
 if(!compatibleDittoDb(source)||!destination||!*destination||GetFileAttributesW(destination)!=INVALID_FILE_ATTRIBUTES)return false;
 auto srcPath=sqliteUtf8Path(source),dstPath=sqliteUtf8Path(destination);if(srcPath.empty()||dstPath.empty())return false;
 sqlite3* src=nullptr;sqlite3* dst=nullptr;
 int rc=sqlite3_open_v2(srcPath.c_str(),&src,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr);
 if(rc!=SQLITE_OK){if(src)sqlite3_close_v2(src);return false;}
 rc=sqlite3_open_v2(dstPath.c_str(),&dst,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_NOMUTEX,nullptr);
 if(rc!=SQLITE_OK){if(dst)sqlite3_close_v2(dst);sqlite3_close_v2(src);DeleteFileW(destination);return false;}
 sqlite3_busy_timeout(src,1500);sqlite3_busy_timeout(dst,1500);
 sqlite3_backup* backup=sqlite3_backup_init(dst,"main",src,"main");bool ok=false;
 if(backup){
   for(unsigned attempt=0;attempt<2000;++attempt){
     rc=sqlite3_backup_step(backup,-1);
     if(rc==SQLITE_DONE){ok=true;break;}
     if(rc==SQLITE_OK)continue;
     if(rc==SQLITE_BUSY||rc==SQLITE_LOCKED){Sleep(50);continue;}
     break;
   }
   int finish=sqlite3_backup_finish(backup);ok=ok&&finish==SQLITE_OK;
 }
 sqlite3_close_v2(dst);sqlite3_close_v2(src);
 if(ok)ok=compatibleDittoDb(destination);
 if(!ok)DeleteFileW(destination);
 return ok;
}
inline constexpr char protectedClipFilter[]=
 "bIsGroup=0 AND (coalesce(lDontAutoDelete,0)>0 OR coalesce(stickyClipOrder,-2147483647)>-2147483647 OR coalesce(stickyClipGroupOrder,-2147483647)>-2147483647)";
inline long long dittoClipCount(const wchar_t* path,bool protectedOnly=false){
 auto utf8=sqliteUtf8Path(path);if(utf8.empty())return -1;
 sqlite3* db=nullptr;if(sqlite3_open_v2(utf8.c_str(),&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,nullptr)!=SQLITE_OK){if(db)sqlite3_close_v2(db);return -1;}
 sqlite3_stmt* st=nullptr;long long count=-1;
 const auto sql=std::string("SELECT count(*) FROM Main WHERE ")+(protectedOnly?protectedClipFilter:"bIsGroup=0");
 if(sqlite3_prepare_v2(db,sql.c_str(),-1,&st,nullptr)==SQLITE_OK&&sqlite3_step(st)==SQLITE_ROW)count=sqlite3_column_int64(st,0);
 if(st)sqlite3_finalize(st);sqlite3_close_v2(db);return count;
}

// Merge into a fresh snapshot of Daste, never into either live input.
// Only exact root duplicates (same payload multiplicity and non-order metadata)
// are collapsed; different favorites/pins/shortcuts/groups remain separate.
inline bool mergeDittoDb(const wchar_t* current,const wchar_t* source,const wchar_t* destination,bool protectedOnly=false){
 if(!current||!source||!destination||sameDatabasePath(current,source)||sameDatabasePath(current,destination)||sameDatabasePath(source,destination))return false;
 if(!compatibleDittoDb(source)||!backupDittoDb(current,destination))return false;
 auto dstPath=sqliteUtf8Path(destination),srcPath=sqliteUtf8Path(source);
 sqlite3* db=nullptr;
 bool ok=sqlite3_open_v2(dstPath.c_str(),&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_URI|SQLITE_OPEN_NOMUTEX,nullptr)==SQLITE_OK;
 auto run=[&](const std::string& sql){return sqlite3_exec(db,sql.c_str(),nullptr,nullptr,nullptr)==SQLITE_OK;};
 auto scalar=[&](const std::string& sql,long long& value){
   sqlite3_stmt* s=nullptr;bool good=sqlite3_prepare_v2(db,sql.c_str(),-1,&s,nullptr)==SQLITE_OK;
   if(good){good=sqlite3_step(s)==SQLITE_ROW;if(good)value=sqlite3_column_int64(s,0);}
   sqlite3_finalize(s);return good;
 };
 auto columns=[&](const std::string& schema,const std::string& table,std::vector<std::string>& out){
   sqlite3_stmt* s=nullptr;auto sql="PRAGMA "+schema+".table_info("+table+")";
   if(sqlite3_prepare_v2(db,sql.c_str(),-1,&s,nullptr)!=SQLITE_OK){sqlite3_finalize(s);return false;}
   int rc;while((rc=sqlite3_step(s))==SQLITE_ROW){auto name=sqlite3_column_text(s,1);if(name)out.emplace_back(reinterpret_cast<const char*>(name));}
   sqlite3_finalize(s);return rc==SQLITE_DONE&&!out.empty();
 };
 auto quote=[](const std::string& name){std::string q="\"";for(char c:name){q+=c;if(c=='"')q+='"';}return q+"\"";};
 auto join=[](const std::vector<std::string>& parts){std::string out;for(const auto& p:parts){if(!out.empty())out+=",";out+=p;}return out;};
 auto matchingColumns=[&](const std::string& table,std::vector<std::string>& out){
   std::vector<std::string> dst;if(!columns("incoming",table,out)||!columns("main",table,dst))return false;
   for(const auto& name:out){bool found=false;for(const auto& d:dst)if(d==name){found=true;break;}if(!found)return false;}return true;
 };
 if(ok){
   sqlite3_busy_timeout(db,1500);
   // URI mode=ro applies to ATTACH as well. Confirm SQLite opened it read-only.
   std::string uri="file:";const char* hex="0123456789ABCDEF";
   for(unsigned char ch:srcPath){if(ch=='\\')uri+='/';else if((ch>='A'&&ch<='Z')||(ch>='a'&&ch<='z')||(ch>='0'&&ch<='9')||ch=='/'||ch==':'||ch=='-'||ch=='_'||ch=='.')uri+=static_cast<char>(ch);else{uri+='%';uri+=hex[ch>>4];uri+=hex[ch&15];}}
   uri+="?mode=ro";
   sqlite3_stmt* st=nullptr;
   ok=sqlite3_prepare_v2(db,"ATTACH DATABASE ? AS incoming",-1,&st,nullptr)==SQLITE_OK;
   if(ok)ok=sqlite3_bind_text(st,1,uri.c_str(),-1,SQLITE_TRANSIENT)==SQLITE_OK&&sqlite3_step(st)==SQLITE_DONE;
   sqlite3_finalize(st);ok=ok&&sqlite3_db_readonly(db,"incoming")==1;
 }
 std::vector<std::string> mainCols,dataCols,typeCols,bufferCols;
 if(ok)ok=run("BEGIN")&&matchingColumns("Main",mainCols)&&matchingColumns("Data",dataCols)&&matchingColumns("Types",typeCols)&&matchingColumns("CopyBuffers",bufferCols);
 long long offset=0,maxSource=0,bad=0;
 if(ok)ok=scalar("SELECT max(0,coalesce((SELECT max(lID) FROM main.Main),0),coalesce((SELECT max(clipID) FROM main.MainDeletes),0))",offset)&&
   scalar("SELECT coalesce(max(lID),0) FROM incoming.Main",maxSource)&&offset<=2147483647LL&&maxSource<=2147483647LL-offset&&
   scalar("SELECT count(*) FROM incoming.Main s WHERE s.lID<=0 OR (s.lParentID>0 AND NOT EXISTS(SELECT 1 FROM incoming.Main p WHERE p.lID=s.lParentID AND p.bIsGroup<>0))",bad)&&bad==0&&
   scalar("SELECT count(*) FROM incoming.Data s WHERE NOT EXISTS(SELECT 1 FROM incoming.Main m WHERE m.lID=s.lParentID)",bad)&&bad==0;
 if(ok){
   std::string equality;
   for(const auto& col:mainCols){
     if(col=="lID"||col=="lDate"||col=="lastPasteDate"||col=="clipOrder"||col=="clipGroupOrder")continue;
     if(protectedOnly&&(col=="lDontAutoDelete"||col=="stickyClipOrder"||col=="stickyClipGroupOrder"))continue;
     auto q=quote(col);equality+=" AND d."+q+" IS s."+q;
   }
   const std::string selected=protectedOnly?
      std::string("WITH RECURSIVE selected(id) AS (SELECT lID FROM incoming.Main WHERE ")+protectedClipFilter+
          " UNION SELECT parent.lID FROM selected JOIN incoming.Main child ON child.lID=selected.id"
          " JOIN incoming.Main parent ON parent.lID=child.lParentID WHERE parent.bIsGroup<>0) " : "";
   ok=run("CREATE TEMP TABLE merge_ids(old_id INTEGER PRIMARY KEY,new_id INTEGER NOT NULL,duplicate INTEGER NOT NULL)")&&
      run(selected+"INSERT INTO merge_ids SELECT s.lID,s.lID+"+std::to_string(offset)+
          ",0 FROM incoming.Main s"+(protectedOnly?" JOIN selected ON selected.id=s.lID":""));
   // Exact metadata + exact set of format/payload/count tuples; CRC is only
   // a candidate filter and never sufficient to establish duplicate content.
   std::vector<std::string> payloadCols;
   for(const auto& col:dataCols)if(col!="lID"&&col!="lParentID")payloadCols.push_back(quote(col));
   const std::string payload=join(payloadCols);
   const std::string incomingPayload="SELECT "+payload+",count(*) FROM incoming.Data WHERE lParentID=s.lID GROUP BY "+payload;
   const std::string currentPayload="SELECT "+payload+",count(*) FROM main.Data WHERE lParentID=d.lID GROUP BY "+payload;
   const std::string candidate="SELECT min(d.lID) FROM main.Main d, incoming.Main s WHERE s.lID=merge_ids.old_id AND s.bIsGroup=0 AND s.lParentID<=0 AND d.bIsGroup=0 AND d.lParentID<=0 AND d.CRC=s.CRC"+equality+
    " AND EXISTS(SELECT 1 FROM incoming.Data WHERE lParentID=s.lID)"
    " AND NOT EXISTS("+incomingPayload+" EXCEPT "+currentPayload+")"
    " AND NOT EXISTS("+currentPayload+" EXCEPT "+incomingPayload+")";
   if(ok)ok=run("UPDATE merge_ids SET new_id=coalesce(("+candidate+"),new_id),duplicate=CASE WHEN ("+candidate+") IS NULL THEN 0 ELSE 1 END");
   if(ok&&protectedOnly){
     ok=run("UPDATE main.Main AS d SET "
       " lDontAutoDelete=max(coalesce(d.lDontAutoDelete,0),coalesce((SELECT max(s.lDontAutoDelete) FROM merge_ids m JOIN incoming.Main s ON s.lID=m.old_id WHERE m.duplicate=1 AND m.new_id=d.lID),0)),"
       " stickyClipOrder=max(coalesce(d.stickyClipOrder,-2147483647),coalesce((SELECT max(s.stickyClipOrder) FROM merge_ids m JOIN incoming.Main s ON s.lID=m.old_id WHERE m.duplicate=1 AND m.new_id=d.lID),-2147483647))"
       " WHERE d.lID IN (SELECT new_id FROM merge_ids WHERE duplicate=1)");
   }
   // Copy rows with all columns (including future compatible metadata).
   std::vector<std::string> names,values;
   for(const auto& col:mainCols){auto q=quote(col);names.push_back(q);values.push_back(col=="lID"?"m.new_id":col=="lParentID"?"CASE WHEN s.lParentID>0 THEN (SELECT new_id FROM merge_ids WHERE old_id=s.lParentID) ELSE s.lParentID END":"s."+q);}
   if(ok)ok=run("INSERT INTO main.Main("+join(names)+") SELECT "+join(values)+" FROM incoming.Main s JOIN merge_ids m ON m.old_id=s.lID WHERE m.duplicate=0");
   names.clear();values.clear();
   for(const auto& col:dataCols){if(col=="lID")continue;auto q=quote(col);names.push_back(q);values.push_back(col=="lParentID"?"m.new_id":"s."+q);}
   if(ok)ok=run("INSERT INTO main.Data("+join(names)+") SELECT "+join(values)+" FROM incoming.Data s JOIN merge_ids m ON m.old_id=s.lParentID WHERE m.duplicate=0");
   names.clear();values.clear();
   for(const auto& col:typeCols){if(col=="lID")continue;auto q=quote(col);names.push_back(q);values.push_back("s."+q);}
   if(ok)ok=run("INSERT INTO main.Types("+join(names)+") SELECT "+join(values)+" FROM incoming.Types s WHERE NOT EXISTS(SELECT 1 FROM main.Types d WHERE d.TypeText IS s.TypeText)");
   names.clear();values.clear();
   for(const auto& col:bufferCols){if(col=="lID")continue;auto q=quote(col);names.push_back(q);values.push_back(col=="lClipID"?"m.new_id":"s."+q);}
   // A copy-buffer slot has one active assignment. Existing Daste wins;
   // the imported clip itself is always retained.
   if(ok&&!protectedOnly)ok=run("INSERT INTO main.CopyBuffers("+join(names)+") SELECT "+join(values)+" FROM incoming.CopyBuffers s JOIN merge_ids m ON m.old_id=s.lClipID WHERE NOT EXISTS(SELECT 1 FROM main.CopyBuffers d WHERE d.lCopyBuffer IS s.lCopyBuffer)");
 }
 if(ok)ok=run("COMMIT");else if(db)run("ROLLBACK");
 if(db)sqlite3_close_v2(db);
 if(ok)ok=compatibleDittoDb(destination);
 if(!ok)DeleteFileW(destination);
 return ok;
}
}
