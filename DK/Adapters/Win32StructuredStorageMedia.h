#pragma once
#include <windows.h>
#include <objidl.h>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "../Core/LocalNamedClipboard.h"

namespace dk::win32 {
// In-memory OLE Compound Document serialization for TYMED_ISTORAGE formats
// (such as Embedded Object, Embed Source, Link Source from Word, Excel, and OriginLab).
// Stored exclusively under "Daste.Media.V1/Storage/<registeredFormatName>" so
// raw byte formats and compound storage mediums can never be confused.
inline constexpr std::string_view storageMediaPrefix = "Daste.Media.V1/Storage/";

inline bool validRegisteredStorageRawName(std::string_view name, std::wstring* wideOut = nullptr) {
 if (name.empty() || name.size() > 768 || name.find('\0') != name.npos) return false;
 if (name.rfind("Daste.Media.V1/", 0) == 0) return false;
 const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), static_cast<int>(name.size()), nullptr, 0);
 if (n <= 0 || n > 255) return false;
 std::wstring wide(static_cast<std::size_t>(n), L'\0');
 if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), static_cast<int>(name.size()), wide.data(), n) != n) return false;
 for (auto c : wide) if (c < 32 || c == 127) return false;
 for (auto standard : {L"CF_TEXT", L"CF_OEMTEXT", L"CF_UNICODETEXT", L"CF_SYLK", L"CF_DIF", L"CF_TIFF",
                       L"CF_DIB", L"CF_DIBV5", L"CF_PENDATA", L"CF_RIFF", L"CF_WAVE", L"CF_HDROP",
                       L"CF_LOCALE", L"CF_DSPTEXT", L"CF_BITMAP", L"CF_PALETTE", L"CF_METAFILEPICT",
                       L"CF_ENHMETAFILE", L"CF_DSPBITMAP", L"CF_DSPMETAFILEPICT", L"CF_DSPENHMETAFILE",
                       L"CF_OWNERDISPLAY"}) {
  if (_wcsicmp(wide.c_str(), standard) == 0) return false;
 }
 for (auto blocked : {L"DataObject", L"Ole Private Data", L"ERROR", L"Ditto File Data",
                      L"Ditto Ignore Clipboard", L"DittoIgnoreClipboard", L"Clipboard Viewer Ignore",
                      L"Ditto Ping Format", L"Ditto Delay Saving Data", L"Ditto Remote CF_HDROP",
                      L"CanIncludeInClipboardHistory", L"CanUploadToCloudClipboard",
                      L"ExcludeClipboardContentFromMonitorProcessing",
                      L"FileContents", L"FileGroupDescriptor", L"FileGroupDescriptorW"}) {
  if (_wcsicmp(wide.c_str(), blocked) == 0) return false;
 }
 if (wideOut) *wideOut = std::move(wide);
 return true;
}

inline std::string storageStoredName(std::string_view rawFormatName) {
 if (!validRegisteredStorageRawName(rawFormatName)) return {};
 std::string stored(storageMediaPrefix);
 stored.append(rawFormatName);
 return stored;
}

inline std::optional<std::string_view> storageRawName(std::string_view storedName) {
 if (storedName.rfind(storageMediaPrefix, 0) != 0) return std::nullopt;
 const auto raw = storedName.substr(storageMediaPrefix.size());
 if (!validRegisteredStorageRawName(raw)) return std::nullopt;
 return raw;
}

inline CLIPFORMAT storageWriteFormat(std::string_view storedName) {
 if (storedName.rfind(storageMediaPrefix, 0) != 0) return 0;
 std::wstring wide;
 if (!validRegisteredStorageRawName(storedName.substr(storageMediaPrefix.size()), &wide)) return 0;
 return static_cast<CLIPFORMAT>(RegisterClipboardFormatW(wide.c_str()));
}

inline bool validCompoundDocumentBytes(const std::vector<std::uint8_t>& bytes) noexcept {
 static constexpr std::uint8_t signature[8] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
 return bytes.size() >= 512 && bytes.size() <= localNamedByteLimit &&
        std::memcmp(bytes.data(), signature, sizeof(signature)) == 0;
}

inline HRESULT captureStorageFromObject(IDataObject* object, CLIPFORMAT cfFormat, std::size_t budget, std::vector<std::uint8_t>& out) noexcept {
 out.clear();
 if (!object || cfFormat < 0xc000) return DV_E_FORMATETC;
 if (budget < 512) return STG_E_MEDIUMFULL;
 struct ReleaseCom {
  void operator()(IUnknown* p) const noexcept { if (p) p->Release(); }
 };
 auto createDocfile = [](std::unique_ptr<ILockBytes, ReleaseCom>& lbOut,
                         std::unique_ptr<IStorage, ReleaseCom>& stgOut) noexcept -> HRESULT {
  lbOut.reset();
  stgOut.reset();
  ILockBytes* lb = nullptr;
  HRESULT hr = CreateILockBytesOnHGlobal(nullptr, TRUE, &lb);
  if (FAILED(hr) || !lb) return FAILED(hr) ? hr : E_OUTOFMEMORY;
  lbOut.reset(lb);
  IStorage* stg = nullptr;
  hr = StgCreateDocfileOnILockBytes(lb, STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, &stg);
  if (FAILED(hr) || !stg) {
   lbOut.reset();
   return FAILED(hr) ? hr : E_FAIL;
  }
  stgOut.reset(stg);
  return S_OK;
 };

 std::unique_ptr<ILockBytes, ReleaseCom> lockBytes;
 std::unique_ptr<IStorage, ReleaseCom> dest;
 HRESULT hr = createDocfile(lockBytes, dest);
 if (FAILED(hr)) return hr;

 FORMATETC req{cfFormat, nullptr, DVASPECT_CONTENT, -1, TYMED_ISTORAGE};
 STGMEDIUM here{};
 here.tymed = TYMED_ISTORAGE;
 here.pstg = dest.get();
 hr = object->GetDataHere(&req, &here);
 if (FAILED(hr) && hr != E_ACCESSDENIED) {
  hr = createDocfile(lockBytes, dest);
  if (FAILED(hr)) return hr;
  STGMEDIUM got{};
  hr = object->GetData(&req, &got);
  if (SUCCEEDED(hr)) {
   struct MediumGuard {
    STGMEDIUM& m;
    ~MediumGuard() { ReleaseStgMedium(&m); }
   } guard{got};
   if (got.tymed != TYMED_ISTORAGE || !got.pstg) return DV_E_TYMED;
   STATSTG stat{};
   if (SUCCEEDED(got.pstg->Stat(&stat, STATFLAG_NONAME)) && stat.clsid != CLSID_NULL) {
    (void)dest->SetClass(stat.clsid);
   }
   hr = got.pstg->CopyTo(0, nullptr, nullptr, dest.get());
  }
 }
 if (FAILED(hr)) return hr;

 hr = dest->Commit(STGC_DEFAULT);
 if (FAILED(hr)) return hr;
 hr = lockBytes->Flush();
 if (FAILED(hr)) return hr;

 STATSTG lbStat{};
 hr = lockBytes->Stat(&lbStat, STATFLAG_NONAME);
 if (FAILED(hr)) return hr;
 const auto cb = lbStat.cbSize.QuadPart;
 if (cb < 512) return E_FAIL;
 if (cb > budget) return STG_E_MEDIUMFULL;

 HGLOBAL hGlobal = nullptr;
 hr = GetHGlobalFromILockBytes(lockBytes.get(), &hGlobal);
 if (FAILED(hr) || !hGlobal || GlobalSize(hGlobal) < static_cast<SIZE_T>(cb)) return E_FAIL;
 const auto* ptr = static_cast<const std::uint8_t*>(GlobalLock(hGlobal));
 if (!ptr) return E_FAIL;
 try {
  out.assign(ptr, ptr + static_cast<std::size_t>(cb));
 } catch (...) {
  GlobalUnlock(hGlobal);
  out.clear();
  return E_OUTOFMEMORY;
 }
 GlobalUnlock(hGlobal);
 if (!validCompoundDocumentBytes(out)) {
  out.clear();
  return E_FAIL;
 }
 return S_OK;
}

inline bool restoreStorageBytes(const std::vector<std::uint8_t>& bytes, STGMEDIUM& out) noexcept {
 out = {};
 if (!validCompoundDocumentBytes(bytes)) return false;
 HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
 if (!h) return false;
 void* dst = GlobalLock(h);
 if (!dst) {
  GlobalFree(h);
  return false;
 }
 std::memcpy(dst, bytes.data(), bytes.size());
 GlobalUnlock(h);
 ILockBytes* lb = nullptr;
 if (FAILED(CreateILockBytesOnHGlobal(h, TRUE, &lb)) || !lb) {
  GlobalFree(h);
  return false;
 }
 IStorage* stg = nullptr;
 const HRESULT hr = StgOpenStorageOnILockBytes(lb, nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, nullptr, 0, &stg);
 lb->Release();
 if (FAILED(hr) || !stg) return false;
 out.tymed = TYMED_ISTORAGE;
 out.pstg = stg;
 out.pUnkForRelease = nullptr;
 return true;
}

inline bool copyStorageBytesTo(const std::vector<std::uint8_t>& bytes, IStorage* destination) noexcept {
 if (!destination || !validCompoundDocumentBytes(bytes)) return false;
 HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
 if (!h) return false;
 void* dst = GlobalLock(h);
 if (!dst) {
  GlobalFree(h);
  return false;
 }
 std::memcpy(dst, bytes.data(), bytes.size());
 GlobalUnlock(h);
 ILockBytes* lb = nullptr;
 if (FAILED(CreateILockBytesOnHGlobal(h, TRUE, &lb)) || !lb) {
  GlobalFree(h);
  return false;
 }
 IStorage* src = nullptr;
 HRESULT hr = StgOpenStorageOnILockBytes(lb, nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, nullptr, 0, &src);
 lb->Release();
 if (FAILED(hr) || !src) return false;
 STATSTG stat{};
 if (SUCCEEDED(src->Stat(&stat, STATFLAG_NONAME)) && stat.clsid != CLSID_NULL) {
  (void)destination->SetClass(stat.clsid);
 }
 hr = src->CopyTo(0, nullptr, nullptr, destination);
 src->Release();
 if (FAILED(hr)) return false;
 return SUCCEEDED(destination->Commit(STGC_DEFAULT));
}
}
