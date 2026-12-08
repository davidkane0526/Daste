#pragma once
#include "WindowsCertificatePin.h"
#include <ncrypt.h>
#include <memory>
#pragma comment(lib,"ncrypt.lib")
namespace dk::sync::win {
struct CertRelease{void operator()(const CERT_CONTEXT* c)const noexcept{if(c)CertFreeCertificateContext(c);}};
using Certificate=std::unique_ptr<const CERT_CONTEXT,CertRelease>;
// Exact SHA-256 DER pin lookup in CurrentUser/My. No automatic certificate enrollment,
// root trust insertion, private-key export or fallback to another certificate.
inline Certificate findLocalCertificate(const std::string& pin){
 if(pin.size()!=64||pin.find_first_not_of("0123456789abcdef")!=std::string::npos)return {};
 HCERTSTORE store=CertOpenStore(CERT_STORE_PROV_SYSTEM_W,0,0,CERT_SYSTEM_STORE_CURRENT_USER|CERT_STORE_OPEN_EXISTING_FLAG|CERT_STORE_READONLY_FLAG,L"MY");
 if(!store)return {};
 struct Store{HCERTSTORE s;~Store(){CertCloseStore(s,0);}} close{store};
 PCCERT_CONTEXT cert=nullptr;
 while((cert=CertEnumCertificatesInStore(store,cert))!=nullptr){
  auto actual=certificatePin(cert);if(!actual||*actual!=pin||!cert->pCertInfo||CertVerifyTimeValidity(nullptr,cert->pCertInfo)!=0)continue;
  HCRYPTPROV_OR_NCRYPT_KEY_HANDLE key=0;DWORD spec=0;BOOL release=FALSE;
  if(!CryptAcquireCertificatePrivateKey(cert,CRYPT_ACQUIRE_ONLY_NCRYPT_KEY_FLAG|CRYPT_ACQUIRE_SILENT_FLAG|CRYPT_ACQUIRE_COMPARE_KEY_FLAG,nullptr,&key,&spec,&release))continue;
  bool valid=spec==CERT_NCRYPT_KEY_SPEC;
  if(release&&valid)NCryptFreeObject(key);
  Certificate result(valid?CertDuplicateCertificateContext(cert):nullptr);
  CertFreeCertificateContext(cert);return result;
 }
 return {};
}
}
