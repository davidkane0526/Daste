#pragma once
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include "WindowsIdentity.h"
#include <security.h>
#include <schannel.h>
#include <utility>
#pragma comment(lib,"secur32.lib")
namespace dk::sync::win {
// Token-level TLS 1.2 mutual-certificate handshake candidate. No socket or app-data API.
// Caller owns transport deadlines, token buffering and sending the final token.
// A completed handshake still requires a current PeerStore trust check before app data.
class SchannelHandshake {
 CredHandle cred_{}; CtxtHandle ctx_{}; PCCERT_CONTEXT cert_=nullptr;
 bool server_,started_=false,done_=false,failed_=false;
 std::string pin_;
 bool verify(){
  SecPkgContext_ConnectionInfo info{};
  if(QueryContextAttributesW(&ctx_,SECPKG_ATTR_CONNECTION_INFO,&info)!=SEC_E_OK || info.dwProtocol!=(server_?SP_PROT_TLS1_2_SERVER:SP_PROT_TLS1_2_CLIENT) || info.dwCipherStrength<128)return false;
  PCCERT_CONTEXT remote=nullptr,local=nullptr;
  struct FreeCert{PCCERT_CONTEXT& p;~FreeCert(){if(p)CertFreeCertificateContext(p);}} r{remote},l{local};
  if(QueryContextAttributesW(&ctx_,SECPKG_ATTR_REMOTE_CERT_CONTEXT,&remote)!=SEC_E_OK||!remote||!remote->pCertInfo)return false;
  if(QueryContextAttributesW(&ctx_,SECPKG_ATTR_LOCAL_CERT_CONTEXT,&local)!=SEC_E_OK||!local)return false;
  auto actual=certificatePin(remote);auto own=certificatePin(local);auto expectedOwn=certificatePin(cert_);
  return CertVerifyTimeValidity(nullptr,remote->pCertInfo)==0&&actual&&*actual==pin_&&own&&expectedOwn&&*own==*expectedOwn;
 }
public:
 enum class State{NeedInput,Continue,Complete,Failed};
 struct Step{State state;std::size_t consumed=0;std::vector<std::uint8_t> token;};
 SchannelHandshake(bool server,PCCERT_CONTEXT cert,std::string expectedPin):server_(server),pin_(std::move(expectedPin)){
  SecInvalidateHandle(&cred_);SecInvalidateHandle(&ctx_);
  if(!cert||pin_.size()!=64||pin_.find_first_not_of("0123456789abcdef")!=std::string::npos){failed_=true;return;}
  cert_=CertDuplicateCertificateContext(cert);if(!cert_){failed_=true;return;}
  SCHANNEL_CRED c{};c.dwVersion=SCHANNEL_CRED_VERSION;c.cCreds=1;c.paCred=&cert_;
  c.grbitEnabledProtocols=server_?SP_PROT_TLS1_2_SERVER:SP_PROT_TLS1_2_CLIENT;
  if(!server_)c.dwFlags=SCH_CRED_NO_DEFAULT_CREDS|SCH_CRED_MANUAL_CRED_VALIDATION;
  TimeStamp expiry{};
  if(AcquireCredentialsHandleW(nullptr,const_cast<wchar_t*>(UNISP_NAME_W),server_?SECPKG_CRED_INBOUND:SECPKG_CRED_OUTBOUND,nullptr,&c,nullptr,nullptr,&cred_,&expiry)!=SEC_E_OK)failed_=true;
 }
 SchannelHandshake(const SchannelHandshake&)=delete;
 SchannelHandshake& operator=(const SchannelHandshake&)=delete;
 ~SchannelHandshake(){if(SecIsValidHandle(&ctx_))DeleteSecurityContext(&ctx_);if(SecIsValidHandle(&cred_))FreeCredentialsHandle(&cred_);if(cert_)CertFreeCertificateContext(cert_);}
 Step advance(std::span<const std::uint8_t> input){
  if(failed_||done_||input.size()>256*1024){failed_=true;return {State::Failed,0,{}};}
  if((server_||started_)&&input.empty())return {State::NeedInput,0,{}};
  if(!server_&&!started_&&!input.empty()){failed_=true;return {State::Failed,0,{}};}
  SecBuffer in[2]{{static_cast<ULONG>(input.size()),SECBUFFER_TOKEN,const_cast<std::uint8_t*>(input.data())},{0,SECBUFFER_EMPTY,nullptr}};
  SecBufferDesc ib{SECBUFFER_VERSION,2,in};SecBuffer out{0,SECBUFFER_TOKEN,nullptr};SecBufferDesc ob{SECBUFFER_VERSION,1,&out};
  struct Free{SecBuffer& b;~Free(){if(b.pvBuffer)FreeContextBuffer(b.pvBuffer);}} free{out};
  ULONG attrs=0;TimeStamp expiry{};SECURITY_STATUS rc;
  auto old=started_?&ctx_:nullptr;
  if(server_)rc=AcceptSecurityContext(&cred_,old,&ib,ASC_REQ_ALLOCATE_MEMORY|ASC_REQ_STREAM|ASC_REQ_CONFIDENTIALITY|ASC_REQ_MUTUAL_AUTH,SECURITY_NATIVE_DREP,&ctx_,&ob,&attrs,&expiry);
  else rc=InitializeSecurityContextW(&cred_,old,nullptr,ISC_REQ_ALLOCATE_MEMORY|ISC_REQ_STREAM|ISC_REQ_CONFIDENTIALITY|ISC_REQ_MUTUAL_AUTH|ISC_REQ_MANUAL_CRED_VALIDATION,0,SECURITY_NATIVE_DREP,started_?&ib:nullptr,0,&ctx_,&ob,&attrs,&expiry);
  if(rc==SEC_E_INCOMPLETE_MESSAGE)return {State::NeedInput,0,{}};
  if(rc!=SEC_E_OK&&rc!=SEC_I_CONTINUE_NEEDED){failed_=true;return {State::Failed,0,{}};}
  started_=true;std::size_t consumed=input.size();
  if(in[1].BufferType==SECBUFFER_EXTRA){if(in[1].cbBuffer>consumed){failed_=true;return {State::Failed,0,{}};}consumed-=in[1].cbBuffer;}
  if(out.cbBuffer>256*1024||(out.cbBuffer&&!out.pvBuffer)){failed_=true;return {State::Failed,0,{}};}
  if(rc==SEC_E_OK){ULONG required=server_?(ASC_RET_CONFIDENTIALITY|ASC_RET_STREAM|ASC_RET_MUTUAL_AUTH):(ISC_RET_CONFIDENTIALITY|ISC_RET_STREAM|ISC_RET_MUTUAL_AUTH);if((attrs&required)!=required||!verify()){failed_=true;return {State::Failed,0,{}};}done_=true;}
  Step result{done_?State::Complete:State::Continue,consumed,{}};
  if(out.cbBuffer){auto p=static_cast<const std::uint8_t*>(out.pvBuffer);result.token.assign(p,p+out.cbBuffer);}return result;
 }
 // Intentionally no access to raw context or application data until record layer is implemented.
};
}
