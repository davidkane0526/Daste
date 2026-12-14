#pragma once
#include "McpJson.h"
#include "NativeDiagnosticSnapshot.h"
#include <cstdint>
#include <string>
#include <string_view>

namespace dk::mcp {
using ReadSnapshot=app::NativeDiagnosticResult(*)() noexcept;

struct Tool {
 enum Kind { capabilities,status,health,performance } kind;
 std::string_view name,description,properties,required;
};
inline constexpr Tool tools[]={
 {Tool::capabilities,"daste_capabilities",
  "Inspect the broker contract, not live app state. It cannot read clips, files or identifiers, or change Daste.",
  R"("readOnly":{"const":true},"transport":{"const":"stdio"},"hostOptInRequired":{"const":true},"clipboardContent":{"const":false},"snapshotMaxAgeMs":{"const":2500})",
  R"("readOnly","transport","hostOptInRequired","clipboardContent","snapshotMaxAgeMs")"},
 {Tool::status,"daste_status",
  "Check access first. Host fields are returned only for a live opt-in diagnostic snapshot. Unavailable is not proof that Daste is stopped.",
  R"("bridge":{"enum":["live","unavailable","stale","denied","invalid"]},"host":{"enum":["running","stopping","unknown"]},"trayVisible":{"type":"boolean"},"ageMs":{"type":"integer","minimum":0,"maximum":2500},"hostVersion":{"type":"integer","minimum":0})",
  R"("bridge")"},
 {Tool::health,"daste_health",
  "Check the listener and aggregate sync workers. Unknown sync data is omitted. Online does not prove a remote delivery.",
  R"("listener":{"enum":["running","paused","stopped","unknown"]},"listenerRestarts":{"type":"integer","minimum":0,"maximum":1},"syncKnown":{"type":"boolean"},"syncActive":{"type":"boolean"},"syncFault":{"type":"boolean"},"syncWorkers":{"type":"integer","minimum":0},"syncOnline":{"type":"integer","minimum":0},"ageMs":{"type":"integer","minimum":0,"maximum":2500})",
  R"("listener","listenerRestarts","syncKnown","ageMs")"},
 {Tool::performance,"daste_performance",
  "One local host sample: uptime, diagnostic age and, when available, handle count and working set in MiB. Not latency, private memory or a leak diagnosis.",
  R"("uptimeSeconds":{"type":"integer","minimum":0},"ageMs":{"type":"integer","minimum":0,"maximum":2500},"processKnown":{"type":"boolean"},"handles":{"type":"integer","minimum":0},"workingSetMiB":{"type":"integer","minimum":0})",
  R"("uptimeSeconds","ageMs","processKnown")"}
};
inline const Tool* findTool(std::string_view name) {
 for(const auto& t:tools)if(t.name==name)return &t;
 return nullptr;
}
inline std::string toolList() {
 std::string list="[";
 for(const auto& t:tools) {
  if(list.size()>1)list+=",";
  list+=R"({"name":)"+json::quote(t.name)+R"(,"description":)"+json::quote(t.description);
  list+=R"(,"inputSchema":{"type":"object","properties":{},"additionalProperties":false})";
  list+=R"(,"outputSchema":{"type":"object","properties":{"schemaVersion":{"const":1},)";
  list+=t.properties;
  list+=R"(},"required":["schemaVersion",)";
  list+=t.required;
  list+=R"(],"additionalProperties":false})";
  list+=R"(,"annotations":{"readOnlyHint":true,"destructiveHint":false,"idempotentHint":true,"openWorldHint":false}})";
 }
 return list+"]";
}
inline std::string toolError(std::string_view message) {
 return R"("isError":true,"content":[{"type":"text","text":)"+json::quote(message)+"}]";
}
inline const char* state(app::DiagnosticStatus s) {
 using S=app::DiagnosticStatus;
 switch(s) {
 case S::live:return "live";
 case S::unavailable:return "unavailable";
 case S::denied:return "denied";
 case S::stale:return "stale";
 default:return "invalid";
 }
}
inline const char* state(app::HostState s) {
 using H=app::HostState;
 return s==H::running?"running":s==H::stopping?"stopping":"unknown";
}
inline const char* state(app::ListenerState s) {
 using L=app::ListenerState;
 return s==L::running?"running":s==L::paused?"paused":s==L::stopped?"stopped":"unknown";
}
inline std::string call(const Tool& tool,ReadSnapshot read) {
 // No serialization of a generic object, map, exception or event log: the
 // only dynamic data permitted here is the bounded scalar allowlist.
 std::string out=R"({"schemaVersion":1)";
 auto number=[&](const char* name,std::uint32_t value){out+=","+json::quote(name)+":"+std::to_string(value);};
 auto boolean=[&](const char* name,bool value){out+=","+json::quote(name)+(value?":true":":false");};
 auto label=[&](const char* name,const char* value){out+=","+json::quote(name)+":"+json::quote(value);};
 if(tool.kind==Tool::capabilities) {
  out+=R"(,"readOnly":true,"transport":"stdio","hostOptInRequired":true,"clipboardContent":false,"snapshotMaxAgeMs":2500)";
 } else {
  const auto result=read();const auto& s=result.snapshot;
  auto status=result.status;
  if(status==app::DiagnosticStatus::live&&s.ageMs>2500)status=app::DiagnosticStatus::stale;
  if(tool.kind==Tool::status)label("bridge",state(status));
  if(status!=app::DiagnosticStatus::live) {
   if(tool.kind!=Tool::status)return toolError("No live snapshot. Check daste_status and the app's session-only diagnostics opt-in.");
  } else {
   number("ageMs",s.ageMs);
   if(tool.kind==Tool::status) {
    label("host",state(s.host));boolean("trayVisible",s.trayVisible);number("hostVersion",s.version);
   } else if(tool.kind==Tool::health) {
    label("listener",state(s.listener));number("listenerRestarts",s.listenerRestarts);
    boolean("syncKnown",s.syncKnown);
    if(s.syncKnown) {
     boolean("syncActive",s.syncEnabled);boolean("syncFault",s.syncFault);
     number("syncWorkers",s.syncWorkers);number("syncOnline",s.syncOnline);
    }
   } else {
    number("uptimeSeconds",s.uptimeSeconds);boolean("processKnown",s.processKnown);
    if(s.processKnown){number("handles",s.handles);number("workingSetMiB",s.workingSetMiB);}
   }
  }
 }
 out+="}";
 return R"("isError":false,"content":[{"type":"text","text":)"+json::quote(out)+R"(}],"structuredContent":)"+out;
}
}
