#pragma once
#include "../Storage/HistoryRepository.h"
namespace dk {
// Shared UI mutation envelope. Neither SQLite nor a concrete provider is
// needed to translate an action into the repository's mutation contract.
using ClipMutationKind = HistoryMutationKind;
struct ClipMutationRequest {
 std::string path;
 ClipMutationKind kind=ClipMutationKind::favorite;
 std::vector<std::int64_t> ids;
 std::int64_t group=0;
 bool enabled=false;
 std::u16string name;
 double sourceRank=0,targetRank=0;
};
struct ClipMutationResult { bool committed=false; std::size_t count=0; std::int64_t createdId=0; };
inline HistoryMutationRequest historyMutation(const ClipMutationRequest& request){
 return {request.kind,request.ids,request.group,request.enabled,request.name,request.sourceRank,request.targetRank};
}
}
