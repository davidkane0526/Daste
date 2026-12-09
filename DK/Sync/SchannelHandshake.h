#pragma once
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include "WindowsIdentity.h"
#include "WindowsCertificateStore.h"
#include "../Core/PairingSession.h"
#include <security.h>
#include <schannel.h>
#include <utility>
#include <algorithm>
#include <cstring>
#ifdef DASTE_TLS_TEST_DIAGNOSTICS
#include <cstdio>
#endif
#pragma comment(lib,"secur32.lib")
namespace dk::sync::win {
// Experimental TLS 1.2 handshake and record primitives. No socket ownership.
// Caller owns transport deadlines, token buffering and sending the final token.
// A completed handshake still requires a current PeerStore trust check before app data.
class SchannelHandshake {
 CredHandle cred_{}; CtxtHandle ctx_{}; PCCERT_CONTEXT cert_=nullptr;
 bool server_,started_=false,done_=false,failed_=false;
 std::string pin_,enrollmentRemotePin_;
 bool enrollmentOnly_=false;
 SecPkgContext_StreamSizes sizes_{};
 bool records_=false;
 // Test-only status codes, never certificates, pins, tokens or clipboard content.
 void diagnostic(const char* stage,SECURITY_STATUS status=SEC_E_OK,ULONG detail=0)const noexcept{
#ifdef DASTE_TLS_TEST_DIAGNOSTICS
  std::fprintf(stderr,"Schannel %s %s status=0x%08lx detail=0x%08lx\n",
    server_?"server":"client",stage,static_cast<unsigned long>(status),static_cast<unsigned long>(detail));
  std::fflush(stderr);
#else
  (void)stage;(void)status;(void)detail;
#endif
 }
 bool verify(){
  SecPkgContext_ConnectionInfo info{};
  auto rc=QueryContextAttributesW(&ctx_,SECPKG_ATTR_CONNECTION_INFO,&info);
  if(rc!=SEC_E_OK||info.dwProtocol!=(server_?SP_PROT_TLS1_2_SERVER:SP_PROT_TLS1_2_CLIENT)||info.dwCipherStrength<128){diagnostic("connection-info",rc,info.dwProtocol);return false;}
  PCCERT_CONTEXT remote=nullptr,local=nullptr;
  struct FreeCert{PCCERT_CONTEXT& p;~FreeCert(){if(p)CertFreeCertificateContext(p);}} r{remote},l{local};
  rc=QueryContextAttributesW(&ctx_,SECPKG_ATTR_REMOTE_CERT_CONTEXT,&remote);
  if(rc!=SEC_E_OK||!remote||!remote->pCertInfo){diagnostic("remote-certificate",rc);return false;}
  rc=QueryContextAttributesW(&ctx_,SECPKG_ATTR_LOCAL_CERT_CONTEXT,&local);
  if(rc!=SEC_E_OK||!local||!local->pCertInfo){diagnostic("local-certificate",rc);return false;}
  if(CertVerifyTimeValidity(nullptr,remote->pCertInfo)!=0||CertVerifyTimeValidity(nullptr,local->pCertInfo)!=0){diagnostic("certificate-validity");return false;}
  auto actual=certificatePin(remote);auto own=certificatePin(local);auto expectedOwn=certificatePin(cert_);
  if(!actual||!core::validPin(*actual)||(!enrollmentOnly_&&*actual!=pin_)||!own||!expectedOwn||*own!=*expectedOwn){diagnostic("certificate-pin-mismatch");return false;}
  if(enrollmentOnly_)enrollmentRemotePin_=*actual;
  return true;
 }
public:
 enum class State{NeedInput,Continue,Complete,Failed};
 struct Step{State state;std::size_t consumed=0;std::vector<std::uint8_t> token;};
private:
 SchannelHandshake(bool server,PCCERT_CONTEXT cert,std::string expectedPin,bool enrollment):server_(server),pin_(std::move(expectedPin)),enrollmentOnly_(enrollment){
  SecInvalidateHandle(&cred_);SecInvalidateHandle(&ctx_);
  if(!cert||!cert->pCertInfo||CertVerifyTimeValidity(nullptr,cert->pCertInfo)!=0||(!enrollmentOnly_&&!core::validPin(pin_))||(enrollmentOnly_&&!server_)){failed_=true;return;}
  auto credential=credentialContext(cert);if(!credential){diagnostic("credential-context");failed_=true;return;}
  cert_=credential.release();
  SCHANNEL_CRED c{};c.dwVersion=SCHANNEL_CRED_VERSION;c.cCreds=1;c.paCred=&cert_;
  c.grbitEnabledProtocols=server_?SP_PROT_TLS1_2_SERVER:SP_PROT_TLS1_2_CLIENT;
  // Device certificates identify Daste peers, not Windows/domain accounts.
  c.dwFlags=server_?SCH_CRED_NO_SYSTEM_MAPPER:(SCH_CRED_NO_DEFAULT_CREDS|SCH_CRED_MANUAL_CRED_VALIDATION);
#ifdef SCH_CRED_DISABLE_RECONNECTS
  if(server_)c.dwFlags|=SCH_CRED_DISABLE_RECONNECTS;
#endif
  TimeStamp expiry{};
  auto rc=AcquireCredentialsHandleW(nullptr,const_cast<wchar_t*>(UNISP_NAME_W),server_?SECPKG_CRED_INBOUND:SECPKG_CRED_OUTBOUND,nullptr,&c,nullptr,nullptr,&cred_,&expiry);
  if(rc!=SEC_E_OK){diagnostic("acquire-credentials",rc);failed_=true;}
 }
public:
 // The ordinary constructor always requires an exact peer pin. Only the
 // isolated invitation server uses the enrollment tag; no clipboard protocol.
 struct EnrollmentServerTag{};
 SchannelHandshake(bool server,PCCERT_CONTEXT cert,std::string expectedPin):SchannelHandshake(server,cert,std::move(expectedPin),false){}
 SchannelHandshake(EnrollmentServerTag,PCCERT_CONTEXT cert):SchannelHandshake(true,cert,{},true){}
 std::string enrollmentRemotePin()const{return enrollmentOnly_&&done_&&!failed_?enrollmentRemotePin_:std::string{};}
 SchannelHandshake(const SchannelHandshake&)=delete;
 SchannelHandshake& operator=(const SchannelHandshake&)=delete;
 ~SchannelHandshake(){if(SecIsValidHandle(&ctx_))DeleteSecurityContext(&ctx_);if(SecIsValidHandle(&cred_))FreeCredentialsHandle(&cred_);if(cert_)CertFreeCertificateContext(cert_);}
 Step advance(std::span<const std::uint8_t> input){
  if(failed_||done_||input.size()>256*1024){failed_=true;return {State::Failed,0,{}};}
  if((server_||started_)&&input.empty())return {State::NeedInput,0,{}};
  if(!server_&&!started_&&!input.empty()){failed_=true;return {State::Failed,0,{}};}
  SecBuffer in[2]{{static_cast<ULONG>(input.size()),SECBUFFER_TOKEN,const_cast<std::uint8_t*>(input.data())},{0,SECBUFFER_EMPTY,nullptr}};
  SecBufferDesc ib{SECBUFFER_VERSION,2,in};
  // Schannel requires an ALERT output buffer in addition to TOKEN when
  // requesting allocated output, on both client and server (MS Learn).
  SecBuffer outputs[2]{{0,SECBUFFER_TOKEN,nullptr},{0,SECBUFFER_ALERT,nullptr}};
  SecBufferDesc ob{SECBUFFER_VERSION,2,outputs};
  struct Free {
   SecBuffer (&b)[2];
   ~Free(){
    if(b[1].pvBuffer&&b[1].pvBuffer!=b[0].pvBuffer)FreeContextBuffer(b[1].pvBuffer);
    if(b[0].pvBuffer)FreeContextBuffer(b[0].pvBuffer);
   }
  } free{outputs};
  auto& out=outputs[0];
  ULONG attrs=0;TimeStamp expiry{};SECURITY_STATUS rc;
  auto old=started_?&ctx_:nullptr;
  if(server_)rc=AcceptSecurityContext(&cred_,old,&ib,ASC_REQ_ALLOCATE_MEMORY|ASC_REQ_STREAM|ASC_REQ_CONFIDENTIALITY|ASC_REQ_MUTUAL_AUTH,0,&ctx_,&ob,&attrs,&expiry);
  else {
   // The server's ASC_REQ_MUTUAL_AUTH requests the client certificate.
   // Client ISC_REQ_MUTUAL_AUTH is not required for TLS certificate exchange.
   // Manual validation is configured on SCHANNEL_CRED and verify() is mandatory.
   // The fixed SNI label is not an identity or routing address; trust is the DER pin.
   constexpr ULONG flags=ISC_REQ_SEQUENCE_DETECT|ISC_REQ_REPLAY_DETECT|
     ISC_REQ_CONFIDENTIALITY|ISC_REQ_ALLOCATE_MEMORY|ISC_REQ_STREAM|ISC_REQ_USE_SUPPLIED_CREDS;
   wchar_t target[]=L"daste-peer.invalid";
   rc=InitializeSecurityContextW(&cred_,old,target,flags,0,0,started_?&ib:nullptr,0,&ctx_,&ob,&attrs,nullptr);
  }
  diagnostic(started_?"handshake-continue":"handshake-initial",rc,attrs);
  if(rc==SEC_E_INCOMPLETE_MESSAGE)return {State::NeedInput,0,{}};
  if(rc!=SEC_E_OK&&rc!=SEC_I_CONTINUE_NEEDED){failed_=true;return {State::Failed,0,{}};}
  started_=true;std::size_t consumed=input.size();
  if(in[1].BufferType==SECBUFFER_EXTRA){if(in[1].cbBuffer>consumed){failed_=true;return {State::Failed,0,{}};}consumed-=in[1].cbBuffer;}
  if(out.BufferType!=SECBUFFER_TOKEN||out.cbBuffer>256*1024||(out.cbBuffer&&!out.pvBuffer)){failed_=true;return {State::Failed,0,{}};}
  if(rc==SEC_E_OK){
   // ASC_REQ_MUTUAL_AUTH remains mandatory. ASC_RET_MUTUAL_AUTH may depend
   // on Windows account mapping; the actual negotiated certificates are
   // independently required and checked on both endpoints instead.
   ULONG required=server_?(ASC_RET_CONFIDENTIALITY|ASC_RET_STREAM):(ISC_RET_CONFIDENTIALITY|ISC_RET_STREAM);
   if((attrs&required)!=required){diagnostic("required-context-flags",rc,attrs);failed_=true;return {State::Failed,0,{}};}
   if(!verify()){failed_=true;return {State::Failed,0,{}};}
   done_=true;
  }
  Step result{done_?State::Complete:State::Continue,consumed,{}};
  if(out.cbBuffer){auto p=static_cast<const std::uint8_t*>(out.pvBuffer);result.token.assign(p,p+out.cbBuffer);}return result;
 }
 // Call only after final handshake token has been sent and current peer trust checked.
 // The caller must revalidate consent and peer trust for each operation; false permanently closes this context.
 bool beginRecords(bool authorized){
  if(!authorized||!done_||failed_||records_){failed_=true;return false;}
  auto rc=QueryContextAttributesW(&ctx_,SECPKG_ATTR_STREAM_SIZES,&sizes_);
  if(rc!=SEC_E_OK||
     !sizes_.cbMaximumMessage||sizes_.cbMaximumMessage>16384||
     sizes_.cbHeader>65536||sizes_.cbTrailer>65536){diagnostic("stream-sizes",rc);failed_=true;return false;}
  records_=true;return true;
 }
 std::size_t maxPlaintext() const noexcept {return records_&&!failed_?sizes_.cbMaximumMessage:0;}
 std::optional<std::vector<std::uint8_t>> seal(std::span<const std::uint8_t> plain,bool authorized){
  if(!authorized||!records_||failed_||plain.empty()||plain.size()>sizes_.cbMaximumMessage){failed_=true;return {};}
  std::vector<std::uint8_t> buf(sizes_.cbHeader+plain.size()+sizes_.cbTrailer);
  std::memcpy(buf.data()+sizes_.cbHeader,plain.data(),plain.size());
  SecBuffer b[4]{{sizes_.cbHeader,SECBUFFER_STREAM_HEADER,buf.data()},
    {static_cast<ULONG>(plain.size()),SECBUFFER_DATA,buf.data()+sizes_.cbHeader},
    {sizes_.cbTrailer,SECBUFFER_STREAM_TRAILER,buf.data()+sizes_.cbHeader+plain.size()},
    {0,SECBUFFER_EMPTY,nullptr}};
  SecBufferDesc desc{SECBUFFER_VERSION,4,b};
  if(EncryptMessage(&ctx_,0,&desc,0)!=SEC_E_OK){SecureZeroMemory(buf.data(),buf.size());failed_=true;return {};}
  std::vector<std::uint8_t> result;
  for(int i=0;i<3;++i){
   if(b[i].cbBuffer){
    auto p=static_cast<const std::uint8_t*>(b[i].pvBuffer);
    if(!p){failed_=true;return {};}
    result.insert(result.end(),p,p+b[i].cbBuffer);
   }
  }
  return result;
 }
 enum class RecordState{NeedInput,Plaintext,Closed,Failed};
 struct Record{RecordState state;std::size_t consumed;std::vector<std::uint8_t> plain;};
 Record open(std::span<const std::uint8_t> encrypted,bool authorized){
  if(!authorized||!records_||failed_||encrypted.size()>256*1024){failed_=true;return {RecordState::Failed,0,{}};}
  if(encrypted.empty())return {RecordState::NeedInput,0,{}};
  std::vector<std::uint8_t> buf(encrypted.begin(),encrypted.end());
  struct Wipe{std::vector<std::uint8_t>& v;~Wipe(){if(!v.empty())SecureZeroMemory(v.data(),v.size());}} wipe{buf};
  SecBuffer b[4]{{static_cast<ULONG>(buf.size()),SECBUFFER_DATA,buf.data()},
    {0,SECBUFFER_EMPTY,nullptr},{0,SECBUFFER_EMPTY,nullptr},{0,SECBUFFER_EMPTY,nullptr}};
  SecBufferDesc desc{SECBUFFER_VERSION,4,b};
  auto rc=DecryptMessage(&ctx_,&desc,0,nullptr);
  if(rc==SEC_E_INCOMPLETE_MESSAGE)return {RecordState::NeedInput,0,{}};
  if(rc==SEC_I_CONTEXT_EXPIRED){failed_=true;return {RecordState::Closed,0,{}};}
  // Reject renegotiation and all unexpected statuses.
  if(rc!=SEC_E_OK){failed_=true;return {RecordState::Failed,0,{}};}
  std::size_t extra=0;bool seenExtra=false,seenData=false;
  std::vector<std::uint8_t> plain;
  for(const auto& v:b){
   if(v.BufferType==SECBUFFER_EXTRA){
    if(seenExtra||v.cbBuffer>=buf.size()){failed_=true;return {RecordState::Failed,0,{}};}
    seenExtra=true;extra=v.cbBuffer;
   }else if(v.BufferType==SECBUFFER_DATA){
    if(seenData||v.cbBuffer>sizes_.cbMaximumMessage||(v.cbBuffer&&!v.pvBuffer)){failed_=true;return {RecordState::Failed,0,{}};}
    seenData=true;
    if(v.cbBuffer){auto p=static_cast<const std::uint8_t*>(v.pvBuffer);plain.assign(p,p+v.cbBuffer);}
   }
  }
  if(!seenData){failed_=true;return {RecordState::Failed,0,{}};}
  return {RecordState::Plaintext,buf.size()-extra,std::move(plain)};
 }
};
}
