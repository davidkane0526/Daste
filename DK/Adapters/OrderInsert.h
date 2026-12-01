#pragma once
#include <string>
namespace dk {
// Insert relative to the current target, preserving every other order.
// Both observed ranks must still match; ties and exhausted precision fail closed.
inline std::string insertOrderSql(bool group){
 const char* order=group?"clipGroupOrder":"clipOrder";
 const char* sticky=group?"stickyClipGroupOrder":"stickyClipOrder";
 std::string sql="WITH scope AS MATERIALIZED (SELECT lID AS id,"+std::string(order)+" AS rank FROM Main WHERE bIsGroup=0 AND coalesce("+sticky+",-2147483647)=-2147483647 AND "+(group?"lParentID=?5":"?5=0")+" AND "+order+" IS NOT NULL), ";
 sql+=R"SQL(anchor AS MATERIALIZED (
 SELECT rank AS target FROM scope WHERE id=?2 AND rank=?4
 AND abs(rank)<1e15 AND ?1<>?2 AND ?6 IN (0,1)
 AND EXISTS(SELECT 1 FROM scope WHERE id=?1 AND rank=?3 AND abs(rank)<1e15)
 AND (SELECT count(*) FROM scope WHERE id<>?1 AND rank=?4)=1),
 bounds AS MATERIALIZED (
 SELECT target,CASE WHEN ?6=1 THEN
 (SELECT min(rank) FROM scope WHERE id<>?1 AND rank>target)
 ELSE (SELECT max(rank) FROM scope WHERE id<>?1 AND rank<target) END AS neighbor FROM anchor),
 candidate AS MATERIALIZED (
 SELECT target,neighbor,CASE WHEN neighbor IS NULL THEN target+CASE WHEN ?6=1 THEN 1.0 ELSE -1.0 END
 ELSE target+(neighbor-target)/2.0 END AS proposed FROM bounds)
 UPDATE Main SET )SQL";
 sql+=std::string(order)+R"SQL(=(SELECT proposed FROM candidate)
 WHERE lID=?1 AND bIsGroup=0 AND EXISTS(SELECT 1 FROM candidate
 WHERE abs(proposed)<1e15 AND ((?6=1 AND proposed>target AND (neighbor IS NULL OR proposed<neighbor))
 OR (?6=0 AND proposed<target AND (neighbor IS NULL OR proposed>neighbor))))
 AND EXISTS(SELECT 1 FROM scope WHERE id=?1 AND rank=?3))SQL";
 return sql;
}
}
