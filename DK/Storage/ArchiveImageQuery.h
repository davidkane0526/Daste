#pragma once
#include "../Adapters/SqliteWrite.h"
#include "../Core/ClipboardImageFormat.h"
#include <string>
namespace dk::archive_image {
// Only constant tokens from the decoder allowlist go into these SQL literals.
// Names from a clipboard or database are always values, never SQL.
inline std::string namesSql(bool extended){
 std::string names="(";
 for(const auto& item:clipboardImageNames){
  if(extendedHdrName(item.name)!=extended)continue;
  if(names.size()>1)names+=',';
  names+='\'';names+=item.name;names+='\'';
 }
 return names+")";
}
inline const std::string& importedKindSql(){
 static const std::string sql=
  "CASE WHEN EXISTS(SELECT 1 FROM imported_formats f WHERE f.clip_id=clips.id AND f.format_name IN('CF_HDROP','Daste.Media.V1/FileGroupW','Daste.Media.V1/FileGroupA','Ditto File Data')) THEN 4 "
  "WHEN EXISTS(SELECT 1 FROM imported_formats f WHERE f.clip_id=clips.id AND ((f.format_name='CF_UNICODETEXT' AND length(f.bytes)>=2 AND substr(f.bytes,1,2)<>x'0000') OR (f.format_name IN('CF_TEXT','CF_OEMTEXT') AND length(f.bytes)>=1 AND substr(f.bytes,1,1)<>x'00'))) THEN "
  "CASE WHEN lower(title) LIKE 'https://%' OR lower(title) LIKE 'http://%' THEN 3 "
  "WHEN EXISTS(SELECT 1 FROM imported_formats f WHERE f.clip_id=clips.id AND f.format_name IN('HTML Format','Rich Text Format')) THEN 5 ELSE 1 END "
  "WHEN EXISTS(SELECT 1 FROM imported_formats f WHERE f.clip_id=clips.id AND "
  "(f.format_name IN('CF_DIB','CF_DIBV5','CF_BITMAP','CF_TIFF','Daste.Media.V1/Bitmap','Daste.Media.V1/DisplayBitmap','Daste.Media.V1/EnhancedMetafile','Daste.Media.V1/DisplayEnhancedMetafile','Daste.Media.V1/Metafile','Daste.Media.V1/DisplayMetafile') OR f.format_name COLLATE NOCASE IN "+namesSql(false)+
  " OR f.format_name COLLATE NOCASE IN "+namesSql(true)+")) THEN 2 "
  "WHEN lower(title) LIKE 'https://%' OR lower(title) LIKE 'http://%' THEN 3 "
  "WHEN EXISTS(SELECT 1 FROM imported_formats f WHERE f.clip_id=clips.id AND f.format_name IN('HTML Format','Rich Text Format')) THEN 5 "
  "WHEN EXISTS(SELECT 1 FROM imported_formats f WHERE f.clip_id=clips.id AND f.format_name IN('CF_UNICODETEXT','CF_TEXT')) THEN 1 ELSE 6 END";
 return sql;
}
// Reject lengths the corresponding decoder cannot accept before fetching blobs.
// LIMIT/OFFSET keeps the sort metadata-only; the outer query loads one candidate
// at a time so a successful HDR decode never reads a lower-priority bitmap.
inline sqlite_write::Statement candidates(sqlite3* db,std::int64_t id){
 static const std::string sql=
  "SELECT format_name,(SELECT bytes FROM imported_formats WHERE clip_id=?1 AND ordinal=candidate.ordinal),"
  "CASE WHEN priority=1 THEN EXISTS(SELECT 1 FROM imported_formats p WHERE p.clip_id=?1 AND p.ordinal>candidate.ordinal "
  "AND p.format_name COLLATE NOCASE IN "+namesSql(false)+" AND typeof(p.bytes)='blob' AND length(p.bytes) BETWEEN 33 AND 8388608) ELSE 0 END "
  "FROM (SELECT format_name,ordinal,CASE "
  "WHEN format_name COLLATE NOCASE IN "+namesSql(true)+" AND length(bytes) BETWEEN 16 AND 8388608 THEN 0 "
  "WHEN format_name COLLATE NOCASE IN "+namesSql(false)+" AND length(bytes) BETWEEN 33 AND 8388608 THEN 1 "
  "WHEN format_name='CF_DIB' AND length(bytes) BETWEEN 40 AND 67108864 THEN 2 "
  "WHEN format_name='CF_DIBV5' AND length(bytes) BETWEEN 40 AND 67108864 THEN 3 "
  "WHEN format_name IN ('Daste.Media.V1/Bitmap','Daste.Media.V1/DisplayBitmap') AND length(bytes) BETWEEN 40 AND 67108864 THEN 4 "
  "WHEN format_name IN ('Daste.Media.V1/EnhancedMetafile','Daste.Media.V1/DisplayEnhancedMetafile') AND length(bytes) BETWEEN 88 AND 16777216 THEN 4 "
  "ELSE 5 END AS priority FROM imported_formats WHERE clip_id=?1 AND typeof(bytes)='blob' "
  "ORDER BY priority,ordinal LIMIT 12 OFFSET 0) candidate WHERE priority<5";
 auto query=sqlite_write::prepare(db,sql.c_str());
 sqlite_write::integer(query.get(),1,id);
 return query;
}
}
