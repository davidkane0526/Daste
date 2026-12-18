#pragma once
#include "McpJson.h"
#include "McpTools.h"
#include <string>
#include <string_view>

namespace dk::mcp {
struct Envelope {
 enum class Kind { malformed,invalid,request,notification,response };
 Kind kind=Kind::malformed;
 bool initialize=false;
 std::string version,method,name;
};
class Protocol {
 using V=json::Value;
 enum class Legacy { fresh, announced, ready };
 Legacy legacy_=Legacy::fresh;
 std::string_view negotiated_;
 static constexpr auto modern="2026-07-28";
 static constexpr auto preferred="2025-11-25";
 static constexpr auto prior="2025-06-18";
 static constexpr auto versions=R"(["2026-07-28","2025-11-25","2025-06-18"])";
 static constexpr auto identity=R"({"name":"daste-diagnostics","version":"1.0.0"})";
 static constexpr auto features=R"("capabilities":{"tools":{"listChanged":false},"resources":{"subscribe":false,"listChanged":false}})";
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
   out+=R"("resultType":"complete","_meta":{"io.modelcontextprotocol/serverInfo":)";out+=identity;out+="}";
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
 bool initialized()const noexcept{return legacy_!=Legacy::fresh;}
 bool ready()const noexcept{return legacy_==Legacy::ready;}
 std::string_view version()const noexcept{return negotiated_;}
 static Envelope inspect(std::string_view line) {
  using K=Envelope::Kind;
  Envelope e;V root;
  if(!json::Decoder(line).decode(root))return e;
  e.kind=K::invalid;
  if(!root.is(V::object)||!root["jsonrpc"].is("2.0"))return e;
  const auto& id=root["id"];const auto& method=root["method"];
  const bool request=id.is(V::integer)||id.is(V::string);
  const bool error=!root["error"].is(V::missing),result=!root["result"].is(V::missing);
  if(!method.is(V::string)){
   if(method.is(V::missing)&&request&&(error!=result))e.kind=K::response;
   return e;
  }
  if(result||error||(!request&&!id.is(V::missing))||id.text.size()>256)return e;
  e.kind=request?K::request:K::notification;
  e.method=method.text;e.initialize=request&&method.is("initialize");
  const auto& p=root["params"];
  const auto& v=p["_meta"]["io.modelcontextprotocol/protocolVersion"];
  if(v.is(V::string))e.version=v.text;
  const auto& name=p[method.is("resources/read")?"uri":"name"];
  if(name.is(V::string))e.name=name.text;
  return e;
 }
 static std::string malformed() {return fail("null",-32700,"Parse error");}
 // All metadata is request-local. Only clients using the legacy handshake
 // have a lifecycle scoped to one STDIO process or HTTP session.
 std::string message(std::string_view line,const ReadSnapshot& read,const ReadSelection& selected={},const ReadImage& image={},const KernelInvoke& kernel={}) {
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
  if(method.is("ping"))return current?unknown():accepts(p,{})?ok(""):bad();
  if(current&&method.is("server/discover")) {
   if(!accepts(p,{}))return bad();
   return ok(std::string(cache)+R"("supportedVersions":)"+versions+","+features);
  }
  if(!current&&method.is("initialize")) {
   if(legacy_!=Legacy::fresh)return fail(id,-32600,"Already initialized");
   const auto& requested=p["protocolVersion"];
   if(!requested.is(V::string)||!versionDate(requested.text)||!p["capabilities"].is(V::object)||
      !clientInfo(p["clientInfo"]))return bad();
   legacy_=Legacy::announced;
   negotiated_=requested.is(prior)?prior:preferred;
   return ok(R"("protocolVersion":)"+json::quote(negotiated_)+","+
             features+R"(,"serverInfo":)"+identity);
  }
  if(!current&&legacy_!=Legacy::ready)return fail(id,-32600,"Initialize first");
  const bool hasKernel=static_cast<bool>(kernel);
  if(method.is("tools/list")) {
   // Exactly one page. No cursor has been issued.
   if(!accepts(p,{}))return bad();
   return ok(std::string(current?cache:"")+R"("tools":)"+toolList(hasKernel));
  }
  if(method.is("resources/list")||method.is("resources/templates/list")) {
   if(!accepts(p,{}))return bad();
   return ok(std::string(current?cache:"")+(method.is("resources/list")?
      R"("resources":)"+resourceList(hasKernel):std::string{R"("resourceTemplates":[])" }));
  }
  if(method.is("resources/read")) {
   if(!accepts(p,{"uri"})||!p["uri"].is(V::string))return bad();
   const auto* tool=findResource(p["uri"].text,hasKernel);
   if(!tool)return fail(id,-32002,"Resource not found");
   auto value=evaluate(*tool,read,selected,image,kernel);
   if(!value.success)return fail(id,-32002,"Resource unavailable");
   if(!value.image.empty())return ok(std::string(current?cache:"")+R"("contents":[{"uri":)"+json::quote(tool->uri)+
      R"(,"mimeType":"image/png","blob":")"+value.image+R"("}])");
   return ok(std::string(current?cache:"")+R"("contents":[{"uri":)"+json::quote(tool->uri)+
      R"(,"mimeType":"application/json","text":)"+json::quote(value.data)+"}]");
  }
  if(method.is("tools/call")) {
   if(!accepts(p,{"name","arguments"})||!p["name"].is(V::string))return bad();
   const auto* tool=findTool(p["name"].text,hasKernel);
   if(!tool)return fail(id,-32602,"Unknown tool");
   const auto& args=p["arguments"];
   if(!args.is(V::missing)&&!args.is(V::object))return bad();
   if(tool->inputProperties.empty()&&!args.fields.empty())return ok(toolError("This read-only tool accepts no arguments."));
   return ok(call(*tool,read,selected,image,kernel,args));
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
 template<class Send>bool feed(std::string_view bytes,const ReadSnapshot& read,Send&& send,const ReadSelection& selected={},const ReadImage& image={},const KernelInvoke& kernel={}) {
  for(char c:bytes) {
   if(c=='\n') {
    if(!line_.empty()&&line_.back()=='\r')line_.pop_back();
    auto out=overflow_?Protocol::malformed():protocol_.message(line_,read,selected,image,kernel);
    line_.clear();overflow_=false;
    if(!out.empty()){out+='\n';const bool sent=send(out);app::selected_text::erase(out.data(),out.size());if(!sent)return false;}
   } else if(!overflow_) {
    if(line_.size()==json::maxFrame)overflow_=true;
    else line_+=c;
   }
  }
  return true;
 }
};
}
