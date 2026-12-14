#pragma once
#include "McpJson.h"
#include "McpTools.h"
#include <string>
#include <string_view>

namespace dk::mcp {
class Protocol {
 using V=json::Value;
 enum class Legacy { fresh, announced, ready };
 Legacy legacy_=Legacy::fresh;
 static constexpr auto modern="2026-07-28";
 static constexpr auto preferred="2025-11-25";
 static constexpr auto prior="2025-06-18";
 static constexpr auto versions=R"(["2026-07-28","2025-11-25","2025-06-18"])";
 static constexpr auto identity=R"({"name":"daste-diagnostics","version":"1.0.0"})";
 static constexpr auto features=R"("capabilities":{"tools":{"listChanged":false}})";
 static constexpr auto cache=R"("ttlMs":0,"cacheScope":"private",)";
 static bool versionDate(std::string_view s) {
  if(s.size()!=10)return false;
  for(std::size_t i=0;i<s.size();++i) {
   if(i==4||i==7){if(s[i]!='-')return false;}
   else if(s[i]<'0'||s[i]>'9')return false;
  }
  return true;
 }
 static bool clientInfo(const V& v) {
  return v.is(V::object)&&v["name"].is(V::string)&&v["version"].is(V::string);
 }
 static std::string prefix(const std::string& id) {
  return R"({"jsonrpc":"2.0","id":)"+id+",";
 }
 static std::string fail(const std::string& id,int code,std::string_view msg,const std::string& extra={}) {
  return prefix(id)+R"("error":{"code":)"+std::to_string(code)+R"(,"message":)"+json::quote(msg)+extra+"}}";
 }
 static std::string response(const std::string& id,bool current,const std::string& fields) {
  std::string out=prefix(id)+R"("result":{)";
  if(current) {
   out+=R"("resultType":"complete")";
   if(!fields.empty())out+=",";
  }
  return out+fields+"}}";
 }
 static std::string invalid() {return fail("null",-32600,"Invalid Request");}
 static bool accepts(const V& p,std::initializer_list<std::string_view> keys) {
  for(const auto& [key,v]:p.fields) {
   if(key=="_meta")continue;
   bool ok=false;for(auto k:keys)if(key==k)ok=true;
   if(!ok)return false;
  }
  return true;
 }
public:
 static std::string malformed() {return fail("null",-32700,"Parse error");}
 // All metadata is request-local. Only clients using the legacy handshake
 // have a lifecycle, scoped to one stdio process, not the desktop session.
 std::string message(std::string_view line,ReadSnapshot read) {
  V root;
  if(!json::Decoder(line).decode(root))return malformed();
  const auto& method=root["method"];const auto& idValue=root["id"];
  if(!root.is(V::object)||!root["jsonrpc"].is("2.0")||!method.is(V::string)||
     !root["error"].is(V::missing)||!root["result"].is(V::missing))return invalid();
  const auto& p=root["params"];
  const auto& meta=p["_meta"];
  const bool validParams=(p.is(V::missing)||p.is(V::object))&&(meta.is(V::missing)||meta.is(V::object));
  if(idValue.is(V::missing)) {
   if(method.is("notifications/initialized")&&legacy_==Legacy::announced&&validParams&&
      accepts(p,{})&&meta["io.modelcontextprotocol/protocolVersion"].is(V::missing))
    legacy_=Legacy::ready;
   return {}; // notifications never call a tool or receive a reply
  }
  if((!idValue.is(V::integer)&&!idValue.is(V::string))||idValue.text.size()>256)return invalid();
  const auto id=idValue.is(V::integer)?idValue.text:json::quote(idValue.text);
  auto bad=[&]{return fail(id,-32602,"Invalid params");};
  auto unknown=[&]{return fail(id,-32601,"Method not found");};
  if(!validParams)return bad();
  const auto& revision=meta["io.modelcontextprotocol/protocolVersion"];
  const auto& capabilities=meta["io.modelcontextprotocol/clientCapabilities"];
  const auto& client=meta["io.modelcontextprotocol/clientInfo"];
  const bool current=!revision.is(V::missing);
  if(current) {
   if(!revision.is(V::string)||!versionDate(revision.text))return bad();
   if(!revision.is(modern))
    return fail(id,-32022,"Unsupported protocol version",
     std::string(R"(,"data":{"supported":)")+versions+R"(,"requested":)"+json::quote(revision.text)+"}");
   if(!capabilities.is(V::object)||(!client.is(V::missing)&&!clientInfo(client)))return bad();
  } else if(!capabilities.is(V::missing)||!client.is(V::missing))return bad();
  const auto ok=[&](const std::string& fields){return response(id,current,fields);};
  if(method.is("ping"))return accepts(p,{})?ok(""):bad();
  if(current&&method.is("server/discover")) {
   if(!accepts(p,{}))return bad();
   return ok(std::string(cache)+R"("supportedVersions":)"+versions+","+features+
             R"(,"_meta":{"io.modelcontextprotocol/serverInfo":)"+identity+"}");
  }
  if(!current&&method.is("initialize")) {
   if(legacy_!=Legacy::fresh)return fail(id,-32600,"Already initialized");
   const auto& requested=p["protocolVersion"];
   if(!requested.is(V::string)||!versionDate(requested.text)||!p["capabilities"].is(V::object)||
      !clientInfo(p["clientInfo"]))return bad();
   legacy_=Legacy::announced;
   return ok(R"("protocolVersion":)"+json::quote(requested.is(prior)?prior:preferred)+","+
             features+R"(,"serverInfo":)"+identity);
  }
  if(!current&&legacy_!=Legacy::ready)return fail(id,-32600,"Initialize first");
  if(method.is("tools/list")) {
   // Exactly one page. No cursor has been issued.
   if(!accepts(p,{}))return bad();
   return ok(std::string(current?cache:"")+R"("tools":)"+toolList());
  }
  if(method.is("tools/call")) {
   if(!accepts(p,{"name","arguments"})||!p["name"].is(V::string))return bad();
   const auto* tool=findTool(p["name"].text);
   if(!tool)return fail(id,-32602,"Unknown tool");
   const auto& args=p["arguments"];
   if(!args.is(V::missing)&&!args.is(V::object))return bad();
   if(!args.fields.empty())return ok(toolError("This read-only tool accepts no arguments."));
   return ok(call(*tool,read));
  }
  return unknown();
 }
};

// A single serial consumer per subprocess. Discard an oversized frame once,
// up to its delimiter; never process an untrusted suffix as another request.
class Framer {
 Protocol protocol_;
 std::string line_;
 bool overflow_=false;
public:
 template<class Send>bool feed(std::string_view bytes,ReadSnapshot read,Send&& send) {
  for(char c:bytes) {
   if(c=='\n') {
    if(!line_.empty()&&line_.back()=='\r')line_.pop_back();
    auto out=overflow_?Protocol::malformed():protocol_.message(line_,read);
    line_.clear();overflow_=false;
    if(!out.empty()){out+='\n';if(!send(out))return false;}
   } else if(!overflow_) {
    if(line_.size()==json::maxFrame)overflow_=true;
    else line_+=c;
   }
  }
  return true;
 }
};
}
