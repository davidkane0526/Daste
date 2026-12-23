#include "McpHttpSocket.h"
#include "McpHttpServer.h"
#include "../Services/NativeMcpSession.h"
#include <chrono>
#include <atomic>
#include <mutex>
#include <thread>

namespace dk::app {
namespace mcp_http {
constexpr View modern="2026-07-28";
constexpr std::size_t maxReply=1024*1024;
constexpr std::size_t poolSize=8,sessionLimit=12;
using Session=std::shared_ptr<struct Peer>;
struct Peer {
 const std::string route,grant;
 mcp::Protocol protocol;
 std::mutex negotiation;
 std::atomic<bool> revoked=false,ready=false;
 Clock::time_point last=Clock::now(); // protected by the server registry
 explicit Peer(bool legacy):route(legacy?nonce():std::string{}),grant(nonce()){}
};
struct Reply {
 int status=200;
 std::string body;
 bool issue=false,live=false;
 ~Reply(){wipe(body);}
 void mismatch(const Request& req,int code=-32020){
  status=400;
  using V=mcp::json::Value;V root;
  std::string id="null";
  if(mcp::json::Decoder(req.body).decode(root)){
   const auto& v=root["id"];
   if(v.text.size()<=256){
    if(v.is(V::integer))id=v.text;
    if(v.is(V::string))id=mcp::json::quote(v.text);
   }
  }
  body=R"({"jsonrpc":"2.0","id":)"+id+R"(,"error":{"code":)"+std::to_string(code);
  if(code==-32022){
   body+=R"(,"message":"Unsupported protocol version","data":{"supported":["2026-07-28","2025-11-25","2025-06-18"],"requested":)";
   body+=mcp::json::quote(req.get("mcp-protocol-version"))+"}";
  }else body+=R"(,"message":"Header mismatch")";
  body+="}}";
 }
 void mapStatus(bool current){
  if(body.empty()){status=202;return;}
  // Never reparse a result containing selected content. JSON-RPC error
  // envelopes are small, even when normal results carry binary previews.
  if(current&&body.size()<=mcp::json::maxFrame&&body.find(R"("error":{)")!=std::string::npos){
   using V=mcp::json::Value;V root;
   if(mcp::json::Decoder(body).decode(root)){
    const auto& code=root["error"]["code"];
    if(code.is(V::integer)&&code.text=="-32601")status=404;
    if(code.is(V::integer)&&code.text=="-32022")status=400;
   }
  }
 }
 template<class Valid>bool send(const Socket& socket,const Session& peer,Valid valid){
  if(body.size()>maxReply)return false;
  std::string header="HTTP/1.1 "+std::to_string(status)+" "+std::string(reason(status))+
   "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n";
  if(status==401)header+="WWW-Authenticate: Bearer realm=\"Daste\"\r\n";
  if(status==405)header+="Allow: POST, DELETE\r\n";
  if(!body.empty())header+="Content-Type: application/json\r\n";
  if(issue&&peer)header+="Mcp-Session-Id: "+peer->route+"\r\n";
  if(status!=204)header+="Content-Length: "+std::to_string(body.size())+"\r\n";
  header+="\r\n";
  const auto until=Clock::now()+4s;
  return socket.sendAll(header,valid,until)&&socket.sendAll(body,valid,until);
 }
};
inline bool mirrored(const Request& req,const mcp::Envelope& env,bool current){
 const bool required=current&&env.kind==mcp::Envelope::Kind::request;
 if((required||req.has("mcp-method"))&&req.get("mcp-method")!=env.method)return false;
 const bool named=env.method=="tools/call"||env.method=="resources/read"||env.method=="prompts/get";
 if(named&&required&&!req.has("mcp-name"))return false;
 if(req.has("mcp-name")&&(!named||!nameMatch(req.get("mcp-name"),env.name)))return false;
 // No shared registry tool currently designates a mirrored parameter.
 for(auto& field:req.fields)if(field.first.starts_with("mcp-param-"))return false;
 return true;
}
}
using namespace mcp_http;

struct McpHttpServer::Impl {
 IMcpSession& host;
 McpHttpOptions opts;
 std::string origin,secret,preset;
 std::atomic<std::int64_t> expires=0; // unix seconds; 0 = no limit
 bool lapsed()const noexcept{
  const auto limit=expires.load();
  return limit>0&&std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count()>=limit;
 }
 Network network;Socket listener;
 std::atomic<bool> running=false;
 std::atomic<std::uint64_t> epoch=1;
 std::array<std::thread,poolSize> workers;
 std::mutex registry,acceptGate;
 Clock::time_point nextSweep{};
 std::array<Session,sessionLimit> sessions;
 std::array<Clock::time_point,64> recent{};
 unsigned next=0,active=0;
 explicit Impl(IMcpSession& owner):host(owner){}
 ~Impl(){
  running=false;
  {std::lock_guard guard(registry);revokeAll();}
  for(auto& thread:workers)if(thread.joinable())thread.join();
  wipe(secret);wipe(preset);
 }
 bool valid(std::uint64_t ticket)const noexcept{
  return running&&ticket==epoch&&host.state()==McpSharing::live;
 }
 void drop(Session& peer)noexcept{
  if(peer){peer->revoked=true;host.revokeClient(peer->grant);peer.reset();}
 }
 void revokeAll()noexcept{
  ++epoch;
  for(auto& peer:sessions)drop(peer);
  recent={};next=0;
 }
 void expire()noexcept{
  const auto now=Clock::now();
  for(auto& p:sessions)if(p&&now-p->last>(p->ready?600s:30s))drop(p);
 }
 static bool wellFormed(const std::string& value)noexcept{
  if(value.size()!=64)return false;
  for(char c:value)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
  return true;
 }
 bool rekey(){
  std::string fresh;
  if(wellFormed(preset))fresh.swap(preset);else fresh=nonce();
  wipe(preset);preset.clear();
  if(fresh.size()!=64)return false;
  std::lock_guard guard(registry);
  revokeAll();wipe(secret);secret.swap(fresh);
  return true;
 }
 bool open(){
  if(!network.ready||!listener.listenLocal(opts.port)||!rekey())return false;
  running=true;
  for(auto& t:workers)t=std::thread([this]{worker();});
  return true;
 }
 McpHttpStatus state(){
  std::lock_guard guard(registry);expire();
  McpHttpStatus result;
  result.options=opts;result.endpoint=origin+"/mcp";
  result.state=running&&host.state()==McpSharing::live?HttpState::running:HttpState::failed;
  result.activeClients=active;
  for(auto& p:sessions)if(p)++result.activeClients;
  const auto now=Clock::now();
  for(auto t:recent)if(t!=Clock::time_point{}&&now-t<30s)++result.recentClients;
  return result;
 }
 // Own only transport lifetime and routing. The shared Protocol object owns
 // all argument validation, capabilities, tools, resources and results.
 struct Call {
  Impl& server;
  const Socket& socket;
  const std::uint64_t ticket;
  Session peer{};
  bool current=false,registered=false,attempted=false;
  Call(Impl& owner,const Socket& stream):server(owner),socket(stream),ticket(owner.epoch){}
  Call(const Call&)=delete;
  ~Call(){
   if(registered){
    std::lock_guard guard(server.registry);
    --server.active;server.drop(peer);
   }
  }
  bool valid()const noexcept{return server.valid(ticket)&&(!peer||!peer->revoked);}
  template<class Read>bool selection(Read request){
   if(attempted||!valid()||!socket.peerOpen())return false;
   attempted=true;
   // Consent may outlive the TCP peer. Keep cancellation active across the
   // tiny race between checking the socket and opening the host's wait slot.
   std::atomic<bool> done=false,cancelled=false;
   std::thread monitor([&]{
    while(!done){
     if(!valid()||!socket.peerOpen()){
      cancelled=true;server.host.revokeClient(peer->grant);
     }
     std::this_thread::sleep_for(25ms);
    }
   });
   const bool ok=request();
   done=true;monitor.join();
   return ok&&!cancelled&&valid()&&socket.peerOpen();
  }
  void process(Request& req,Reply& reply){
   const View id=req.get("mcp-session-id"),rev=req.get("mcp-protocol-version");
   const bool removing=req.parser.method==HTTP_DELETE;
   const auto env=removing?mcp::Envelope{}:mcp::Protocol::inspect(req.body);
   using K=mcp::Envelope::Kind;
   if(!removing&&(env.kind==K::malformed||env.kind==K::invalid)){
    reply.status=400;
    reply.body=env.kind==K::malformed?mcp::Protocol::malformed():
      std::string{R"({"jsonrpc":"2.0","id":null,"error":{"code":-32600,"message":"Invalid Request"}})"};
    return;
   }
   current=!removing&&(!env.version.empty()||rev==modern);
   if(current){
    if(env.kind==K::response){reply.status=400;return;}
    if(rev.empty()||rev!=env.version||!mirrored(req,env,true)){reply.mismatch(req);return;}
    if(rev!=modern){reply.mismatch(req,-32022);return;}
    if(req.has("mcp-session-id")){reply.status=400;return;}
    peer=std::make_shared<Peer>(false);
    if(peer->grant.empty()){reply.status=503;return;}
    std::lock_guard guard(server.registry);
    ++server.active;registered=true;
   }else{
    if(!removing&&!mirrored(req,env,false)){reply.mismatch(req);return;}
    if(!rev.empty()&&rev!="2025-11-25"&&rev!="2025-06-18"){reply.mismatch(req,-32022);return;}
    if(env.initialize){
     if(req.has("mcp-session-id")){reply.status=400;return;}
     peer=std::make_shared<Peer>(true);
     if(peer->grant.empty()||peer->route.empty()){reply.status=503;return;}
    }else{
     if(rev.empty()){reply.mismatch(req);return;}
     if(id.empty()){reply.status=400;return;}
     std::lock_guard guard(server.registry);
     server.expire();
     for(auto& p:server.sessions)if(p&&p->route==id){
      if(p->protocol.version()!=rev){reply.mismatch(req);return;}
      if(removing){server.drop(p);reply.status=204;return;}
      p->last=Clock::now();peer=p;break;
     }
     if(!peer){reply.status=404;return;}
     if(env.kind==K::response){reply.status=202;return;}
    }
   }
   if(!valid()){reply.status=403;return;}
   auto read=[&]{
    const auto snapshot=valid()?server.host.diagnostic():NativeDiagnosticResult{};
    reply.live=snapshot.status==DiagnosticStatus::live;
    return snapshot;
   };
   auto select=[&](selected_text::Frame& frame){
    return selection([&]{return current?server.host.requestTextForCall(peer->grant,frame)
                                        :server.host.requestText(peer->grant,frame);});
   };
   auto image=[&](selected_image::Frame& frame){
    return selection([&]{return current?server.host.requestImageForCall(peer->grant,frame)
                                        :server.host.requestImage(peer->grant,frame);});
   };
   mcp::KernelInvoke kernel{};
   if(server.host.hasKernel()){
    kernel=[&](std::string_view name,const mcp::json::Value& args){
     return valid()?server.host.invokeKernelTool(name,args)
                   :mcp::ValueResult{false,"Session inactive."};
    };
   }
   // Mutate only a new legacy handshake or its initialized notification.
   // Once ready, calls copy the small protocol state, never the host.
   if(!current&&!peer->ready){
    std::lock_guard guard(peer->negotiation);
    reply.body=peer->protocol.message(req.body,read,select,image,kernel);
    peer->ready=peer->protocol.ready();
   }else{
    auto protocol=peer->protocol;
    reply.body=protocol.message(req.body,read,select,image,kernel);
   }
   reply.mapStatus(current);
   if(!current&&env.initialize&&peer->protocol.initialized()){
    std::lock_guard guard(server.registry);server.expire();
    if(valid())for(auto& slot:server.sessions)if(!slot){slot=peer;reply.issue=true;return;}
    wipe(reply.body);reply.status=429;
   }
  }
  void run(){
   Request req;Reply reply;
   auto ok=[&]{return valid();};
   int status=receive(socket,req,ok,[&](const Request& input){
    std::lock_guard guard(server.registry);
    const int status=input.check(server.opts,server.origin,server.secret);
    return status==0&&server.lapsed()?401:status;
   });
   if(status<0||!valid())return;
   if(status)reply.status=status;
   else process(req,reply);
   const bool sent=valid()&&(!attempted||socket.peerOpen())&&reply.send(socket,peer,ok);
   if(sent&&status)socket.discardRest(ok);
   if(reply.issue&&!sent){
    std::lock_guard guard(server.registry);
    for(auto& slot:server.sessions)if(slot==peer)server.drop(slot);
   }
   if(sent&&reply.live){
    std::lock_guard guard(server.registry);
    if(valid()){
     server.recent[server.next++%server.recent.size()]=Clock::now();
     server.host.noteReply(peer->grant);
    }
   }
  }
 };
 void worker()noexcept{
  while(running){
   Socket stream;
   {
    // One waiter while idle instead of waking the entire pool. Accepted
    // requests release this lock before parsing, prompting or replying.
    std::lock_guard accept(acceptGate);
    if(!running)break;
    const auto now=Clock::now();
    if(now>=nextSweep){
     std::lock_guard guard(registry);expire();nextSweep=now+1s;
    }
    if(waitSocket(listener.fd,false,125)<=0||!stream.acceptLocal(listener))continue;
   }
   try{Call(*this,stream).run();}catch(...){/* fail closed; never log content */}
  }
 }
};

McpHttpServer::McpHttpServer(IMcpSession& host)noexcept:host_(host){}
McpHttpServer::~McpHttpServer(){stop();}
McpHttpStatus McpHttpServer::status()const noexcept{
 try{if(impl_)return impl_->state();}catch(...){}
 McpHttpStatus result;result.state=impl_?HttpState::failed:last_;return result;
}
bool McpHttpServer::start(const McpHttpOptions& options,bool confirmed)noexcept{
 return start(options,confirmed,std::string{},0);
}
bool McpHttpServer::start(const McpHttpOptions& options,bool confirmed,const std::string& credential,std::int64_t expiresUnix)noexcept{
 if(impl_)return false;
 if(!confirmed||host_.state()!=McpSharing::live){last_=HttpState::denied;return false;}
 try{
  auto candidate=std::make_unique<Impl>(host_);
  candidate->opts=options;
  if(expiresUnix<0){last_=HttpState::invalid;return false;}
  candidate->expires=expiresUnix;candidate->preset=credential;
  if(!normalize(candidate->opts,candidate->origin)){last_=HttpState::invalid;return false;}
  if(!candidate->open()){last_=HttpState::unavailable;return false;}
  impl_=std::move(candidate);last_=HttpState::running;return true;
 }catch(...){last_=HttpState::failed;return false;}
}
void McpHttpServer::stop()noexcept{impl_.reset();last_=HttpState::off;}
bool McpHttpServer::rotate(bool confirmed)noexcept{
 return rotate(confirmed,impl_?impl_->expires.load():0);
}
bool McpHttpServer::rotate(bool confirmed,std::int64_t expiresUnix)noexcept{
 if(!confirmed||!impl_||host_.state()!=McpSharing::live||expiresUnix<0)return false;
 try{if(impl_->rekey()){impl_->expires=expiresUnix;return true;}}catch(...){}
 stop();last_=HttpState::failed;return false;
}
std::string McpHttpServer::credential(bool confirmed)const{
 if(!confirmed||!impl_||host_.state()!=McpSharing::live)return {};
 std::lock_guard guard(impl_->registry);
 return impl_->running?impl_->secret:std::string{};
}
std::string McpHttpServer::configuration(bool confirmed)const{
 auto token=credential(confirmed);if(token.empty())return {};
 std::string output=R"({"mcpServers":{"daste":{"type":"http","url":")"+impl_->origin+
  R"(/mcp","headers":{"Authorization":"Bearer )";
 output.reserve(output.size()+token.size()+5);output+=token;wipe(token);
 output+=R"("}}}})";
 return output;
}
}
