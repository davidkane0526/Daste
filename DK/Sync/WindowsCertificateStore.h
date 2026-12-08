#pragma once
#include "WindowsCertificatePin.h"
#include <ncrypt.h>
#include <memory>
#include <vector>
#include <string>
#pragma comment(lib,"ncrypt.lib")
namespace dk::sync::win {
struct CertRelease{void operator()(const CERT_CONTEXT* c)const noexcept{if(c)CertFreeCertificateContext(c);}};
using Certificate=std::unique_ptr<const CERT_CONTEXT,CertRelease>;
// CNG provider metadata stores a legacy key spec, not the acquisition result
// CERT_NCRYPT_KEY_SPEC. Correct Alpha 123's persisted metadata on a detached
// context only; never write to the user store or change the certificate DER.
inline Certificate credentialContext(PCCERT_CONTEXT cert){
 if(!cert)return {};
 DWORD size=0;
 if(!CertGetCertificateContextProperty(cert,CERT_KEY_PROV_INFO_PROP_ID,nullptr,&size))
  return Certificate(CertDuplicateCertificateContext(cert));
 if(size<sizeof(CRYPT_KEY_PROV_INFO)||size>65536)return {};
 std::vector<BYTE> buffer(size);
 if(!CertGetCertificateContextProperty(cert,CERT_KEY_PROV_INFO_PROP_ID,buffer.data(),&size))return {};
 auto* info=reinterpret_cast<CRYPT_KEY_PROV_INFO*>(buffer.data());
 if(info->dwProvType!=0||info->dwKeySpec!=CERT_NCRYPT_KEY_SPEC)
  return Certificate(CertDuplicateCertificateContext(cert));
 if(!info->pwszContainerName||!info->pwszProvName||
    std::wstring(info->pwszProvName)!=MS_KEY_STORAGE_PROVIDER||
    (info->dwFlags&CRYPT_MACHINE_KEYSET)||info->cProvParam||info->rgProvParam)return {};
 info->dwKeySpec=0;
 Certificate copy(CertCreateCertificateContext(X509_ASN_ENCODING,cert->pbCertEncoded,cert->cbCertEncoded));
 if(!copy||!CertSetCertificateContextProperty(copy.get(),CERT_KEY_PROV_INFO_PROP_ID,0,info))return {};
 return copy;
}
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
  auto credential=credentialContext(cert);if(!credential)continue;
  HCRYPTPROV_OR_NCRYPT_KEY_HANDLE key=0;DWORD spec=0;BOOL release=FALSE;
  if(!CryptAcquireCertificatePrivateKey(credential.get(),CRYPT_ACQUIRE_ONLY_NCRYPT_KEY_FLAG|CRYPT_ACQUIRE_SILENT_FLAG|CRYPT_ACQUIRE_COMPARE_KEY_FLAG,nullptr,&key,&spec,&release))continue;
  bool valid=spec==CERT_NCRYPT_KEY_SPEC;
  if(release&&valid)NCryptFreeObject(key);
  Certificate result(valid?CertDuplicateCertificateContext(cert):nullptr);
  CertFreeCertificateContext(cert);return result;
 }
 return {};
}
}
