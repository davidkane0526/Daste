#pragma once
#include "WindowsCertificateStore.h"
#include "../Core/DeviceIdentity.h"
#include <vector>
#include <stdexcept>
#include <string>
#include <memory>
namespace dk::sync::win {
// SQLite API is provided by the Ditto PCH or standalone test.
class LocalCertificateStore {
 sqlite3* db_;
 struct Finalize{void operator()(sqlite3_stmt* p)const noexcept{sqlite3_finalize(p);}};
 using Stmt=std::unique_ptr<sqlite3_stmt,Finalize>;
 static void check(int r){if(r!=SQLITE_OK)throw std::runtime_error("Certificate SQLite error");}
 static void crypto(SECURITY_STATUS r){if(r!=ERROR_SUCCESS)throw std::runtime_error("Windows CNG key provisioning failed");}
 void exec(const char* sql){check(sqlite3_exec(db_,sql,nullptr,nullptr,nullptr));}
 Stmt prepare(const char* sql){sqlite3_stmt* p=nullptr;int r=sqlite3_prepare_v2(db_,sql,-1,&p,nullptr);Stmt s(p);check(r);return s;}
 static bool row(Stmt& s){int r=sqlite3_step(s.get());if(r==SQLITE_ROW)return true;if(r==SQLITE_DONE)return false;throw std::runtime_error("Certificate query failed");}
 static std::string field(Stmt& s,int i){const auto* p=sqlite3_column_text(s.get(),i);int n=sqlite3_column_bytes(s.get(),i);if(!p||n<1||n>128)throw std::runtime_error("Invalid stored certificate");return {reinterpret_cast<const char*>(p),static_cast<std::size_t>(n)};}
 static void bind(Stmt& s,int i,const std::string& v){check(sqlite3_bind_text(s.get(),i,v.data(),static_cast<int>(v.size()),SQLITE_TRANSIENT));}
 struct Tx{LocalCertificateStore& s;bool done=false;explicit Tx(LocalCertificateStore& x):s(x){s.exec("BEGIN IMMEDIATE");}~Tx(){if(!done)sqlite3_exec(s.db_,"ROLLBACK",nullptr,nullptr,nullptr);}void commit(){s.exec("COMMIT");done=true;}};
 struct Provider{NCRYPT_PROV_HANDLE h=0;~Provider(){if(h)NCryptFreeObject(h);}};
 struct Key{NCRYPT_KEY_HANDLE h=0;bool keep=false;~Key(){if(h){if(keep)NCryptFreeObject(h);else if(NCryptDeleteKey(h,0)!=ERROR_SUCCESS)NCryptFreeObject(h);}}};
 struct Store{HCERTSTORE h=nullptr;~Store(){if(h)CertCloseStore(h,0);}};
 struct Installed{PCCERT_CONTEXT p=nullptr;bool keep=false;~Installed(){if(p){if(keep)CertFreeCertificateContext(p);else CertDeleteCertificateFromStore(p);}}};
 static bool expectedKey(PCCERT_CONTEXT cert,const std::wstring& name){
  DWORD n=0;if(!CertGetCertificateContextProperty(cert,CERT_KEY_PROV_INFO_PROP_ID,nullptr,&n)||!n||n>65536)return false;
  std::vector<BYTE> bytes(n);if(!CertGetCertificateContextProperty(cert,CERT_KEY_PROV_INFO_PROP_ID,bytes.data(),&n))return false;
  const auto* p=reinterpret_cast<const CRYPT_KEY_PROV_INFO*>(bytes.data());
  return p->pwszContainerName&&p->pwszProvName&&name==p->pwszContainerName&&std::wstring(MS_KEY_STORAGE_PROVIDER)==p->pwszProvName&&p->dwProvType==0&&(p->dwKeySpec==0||p->dwKeySpec==CERT_NCRYPT_KEY_SPEC)&&!(p->dwFlags&CRYPT_MACHINE_KEYSET);
 }
public:
 explicit LocalCertificateStore(sqlite3* db):db_(db){if(!db_||!sqlite3_get_autocommit(db_))throw std::invalid_argument("Expected idle sync database");}
 std::string loadOrCreate(const std::string& id){
  if(!core::validWireId(id))throw std::invalid_argument("Invalid device ID");
  Tx tx(*this);
  {auto q=prepare("SELECT device_uuid FROM dk_local_identity WHERE singleton=1");if(!row(q)||field(q,0)!=id)throw std::runtime_error("Local identity mismatch");}
  std::string pin;
  {auto q=prepare("SELECT device_uuid,pin FROM dk_local_certificate WHERE singleton=1");if(row(q)){if(field(q,0)!=id)throw std::runtime_error("Certificate device mismatch");pin=field(q,1);if(!core::validPin(pin))throw std::runtime_error("Invalid certificate pin");}}
  const auto name=L"Daste-Sync-"+std::wstring(id.begin(),id.end());
  if(!pin.empty()){
   auto cert=findLocalCertificate(pin);
   if(!cert||!expectedKey(cert.get(),name))throw std::runtime_error("Stored certificate unavailable; explicit repair required");
   tx.commit();return pin;
  }
  Provider provider;crypto(NCryptOpenStorageProvider(&provider.h,MS_KEY_STORAGE_PROVIDER,0));
  // Never overwrite a previously provisioned or stranded private key.
  Key key;NCRYPT_KEY_HANDLE created=0;crypto(NCryptCreatePersistedKey(provider.h,&created,NCRYPT_RSA_ALGORITHM,name.c_str(),0,0));key.h=created;
  DWORD length=2048,policy=0,usage=NCRYPT_ALLOW_SIGNING_FLAG|NCRYPT_ALLOW_DECRYPT_FLAG;
  crypto(NCryptSetProperty(key.h,NCRYPT_LENGTH_PROPERTY,reinterpret_cast<PBYTE>(&length),sizeof(length),0));
  crypto(NCryptSetProperty(key.h,NCRYPT_EXPORT_POLICY_PROPERTY,reinterpret_cast<PBYTE>(&policy),sizeof(policy),0));
  crypto(NCryptSetProperty(key.h,NCRYPT_KEY_USAGE_PROPERTY,reinterpret_cast<PBYTE>(&usage),sizeof(usage),0));
  crypto(NCryptFinalizeKey(key.h,0));
  const auto subject=L"CN=Daste-"+std::wstring(id.begin(),id.end());
  DWORD n=0;if(!CertStrToNameW(X509_ASN_ENCODING,subject.c_str(),CERT_X500_NAME_STR,nullptr,nullptr,&n,nullptr))throw std::runtime_error("Certificate subject invalid");
  std::vector<BYTE> subjectBytes(n);
  if(!CertStrToNameW(X509_ASN_ENCODING,subject.c_str(),CERT_X500_NAME_STR,nullptr,subjectBytes.data(),&n,nullptr))throw std::runtime_error("Certificate subject invalid");
  CERT_NAME_BLOB subjectBlob{n,subjectBytes.data()};
  CRYPT_KEY_PROV_INFO info{};info.pwszContainerName=const_cast<LPWSTR>(name.c_str());info.pwszProvName=const_cast<LPWSTR>(MS_KEY_STORAGE_PROVIDER);// NCryptOpenKey expects the legacy spec used when creating this CNG key (0).
  info.dwKeySpec=0;
  CRYPT_ALGORITHM_IDENTIFIER algorithm{};algorithm.pszObjId=const_cast<LPSTR>(szOID_RSA_SHA256RSA);
  LPSTR usageOids[]={const_cast<LPSTR>(szOID_PKIX_KP_SERVER_AUTH),const_cast<LPSTR>(szOID_PKIX_KP_CLIENT_AUTH)};
  CERT_ENHKEY_USAGE eku{2,usageOids};
  DWORD size=0;if(!CryptEncodeObjectEx(X509_ASN_ENCODING,X509_ENHANCED_KEY_USAGE,&eku,0,nullptr,nullptr,&size))throw std::runtime_error("Certificate usage encoding failed");
  std::vector<BYTE> usageBytes(size);
  if(!CryptEncodeObjectEx(X509_ASN_ENCODING,X509_ENHANCED_KEY_USAGE,&eku,0,nullptr,usageBytes.data(),&size))throw std::runtime_error("Certificate usage encoding failed");
  // Schannel RSA credentials need an unambiguous signing/encipherment profile.
  // Match the existing New-SelfSignedCertificate TLS fixture's key usage.
  BYTE bits=CERT_DIGITAL_SIGNATURE_KEY_USAGE|CERT_KEY_ENCIPHERMENT_KEY_USAGE;
  CRYPT_BIT_BLOB keyUsage{1,&bits,5};
  DWORD keyUsageSize=0;
  if(!CryptEncodeObjectEx(X509_ASN_ENCODING,X509_KEY_USAGE,&keyUsage,0,nullptr,nullptr,&keyUsageSize))
   throw std::runtime_error("Certificate key usage encoding failed");
  std::vector<BYTE> keyUsageBytes(keyUsageSize);
  if(!CryptEncodeObjectEx(X509_ASN_ENCODING,X509_KEY_USAGE,&keyUsage,0,nullptr,keyUsageBytes.data(),&keyUsageSize))
   throw std::runtime_error("Certificate key usage encoding failed");
  CERT_EXTENSION extensions[]{
   {const_cast<LPSTR>(szOID_ENHANCED_KEY_USAGE),FALSE,{size,usageBytes.data()}},
   {const_cast<LPSTR>(szOID_KEY_USAGE),TRUE,{keyUsageSize,keyUsageBytes.data()}}
  };
  CERT_EXTENSIONS exts{2,extensions};
  SYSTEMTIME start{},end{};GetSystemTime(&start);end=start;end.wYear=static_cast<WORD>(end.wYear+2);if(end.wMonth==2&&end.wDay==29)end.wDay=28;
  Certificate cert(CertCreateSelfSignCertificate(key.h,&subjectBlob,0,&info,&algorithm,&start,&end,&exts));
  if(!cert||!CertSetCertificateContextProperty(cert.get(),CERT_KEY_PROV_INFO_PROP_ID,0,&info))throw std::runtime_error("Local certificate creation failed");
  auto digest=certificatePin(cert.get());if(!digest)throw std::runtime_error("Certificate hash failed");
  Store store{CertOpenStore(CERT_STORE_PROV_SYSTEM_W,0,0,CERT_SYSTEM_STORE_CURRENT_USER,L"MY")};
  Installed installed;
  if(!store.h||!CertAddCertificateContextToStore(store.h,cert.get(),CERT_STORE_ADD_NEW,&installed.p))throw std::runtime_error("Certificate installation failed");
  auto verified=findLocalCertificate(*digest);if(!verified||!expectedKey(verified.get(),name))throw std::runtime_error("Certificate key validation failed");
  auto insert=prepare("INSERT INTO dk_local_certificate(singleton,device_uuid,pin,created_at) VALUES(1,?1,?2,CAST(strftime('%s','now') AS INTEGER))");
  bind(insert,1,id);bind(insert,2,*digest);row(insert);
  tx.commit();installed.keep=true;key.keep=true;return *digest;
 }
};
}
