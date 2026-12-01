#pragma once
namespace dk {
inline const char* swapOrderSql(bool group){
 return group?R"SQL(WITH eligible AS MATERIALIZED (
 SELECT lID FROM Main WHERE bIsGroup=0 AND lParentID=?5 AND coalesce(stickyClipGroupOrder,-2147483647)=-2147483647
 AND ((lID=?1 AND clipGroupOrder=?3) OR (lID=?2 AND clipGroupOrder=?4)))
 UPDATE Main SET clipGroupOrder=CASE lID WHEN ?1 THEN ?4 ELSE ?3 END
 WHERE lID IN (SELECT lID FROM eligible) AND (SELECT count(*) FROM eligible)=2 AND ?1<>?2 AND ?3<>?4)SQL":
 R"SQL(WITH eligible AS MATERIALIZED (
 SELECT lID FROM Main WHERE bIsGroup=0 AND coalesce(stickyClipOrder,-2147483647)=-2147483647
 AND ((lID=?1 AND clipOrder=?3) OR (lID=?2 AND clipOrder=?4)))
 UPDATE Main SET clipOrder=CASE lID WHEN ?1 THEN ?4 ELSE ?3 END
 WHERE lID IN (SELECT lID FROM eligible) AND (SELECT count(*) FROM eligible)=2 AND ?1<>?2 AND ?3<>?4 AND ?5=0)SQL";
}
}
