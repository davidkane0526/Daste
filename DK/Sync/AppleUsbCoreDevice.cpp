#include <winsock2.h>
#include <ws2tcpip.h>
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include <windows.h>
#include <wincrypt.h>
#include <ncrypt.h>
#include <bcrypt.h>
#include <security.h>
#include <schannel.h>
#include "AppleUsbCoreDevice.h"
#include "AppleCryptexDdi.h"
#include "AppleCrypto.h"
#include "AppleJson.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <limits>
#include <utility>

#ifndef CERT_NCRYPT_KEY_HANDLE_PROP_ID
#define CERT_NCRYPT_KEY_HANDLE_PROP_ID 78
#endif
#ifndef SCH_CRED_NO_SERVERNAME_CHECK
#define SCH_CRED_NO_SERVERNAME_CHECK 0x00000004
#endif

namespace dk::sync::apple {
namespace {

constexpr std::uint32_t kUsbmuxdVersion1 = 1;
constexpr std::uint32_t kUsbmuxdMsgPlist = 8;
constexpr std::size_t kUsbmuxdHeaderBytes = 16;
constexpr std::size_t kMaxFrameBytes = 4 * 1024 * 1024;
constexpr std::array<std::uint8_t, 8> kCdTunnelMagic{'C', 'D', 'T', 'u', 'n', 'n', 'e', 'l'};
constexpr std::uint16_t kDefaultMtu = 16000;

void pushLe32(Bytes& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

std::uint32_t readLe32(std::span<const std::uint8_t, 4> p) noexcept {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) |
           (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

void pushBe32(Bytes& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

std::uint32_t readBe32(std::span<const std::uint8_t, 4> p) noexcept {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
           (std::uint32_t(p[2]) << 8) | std::uint32_t(p[3]);
}

void pushBe16(Bytes& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

bool ensureWinsockInitialized() noexcept {
    static const bool ok = [] {
        WSADATA wsa{};
        return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    }();
    return ok;
}

class LocalWinsockStream final : public IByteStream {
public:
    explicit LocalWinsockStream(SOCKET s) noexcept : s_(s) {}
    ~LocalWinsockStream() override { close(); }

    bool writeAll(std::span<const std::uint8_t> data, int timeoutMs) override {
        if (s_ == INVALID_SOCKET) return false;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (!data.empty()) {
            if (!waitReady(true, deadline)) { close(); return false; }
            const int n = ::send(s_, reinterpret_cast<const char*>(data.data()),
                                 static_cast<int>(data.size()), 0);
            if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) continue;
            if (n <= 0) { close(); return false; }
            data = data.subspan(static_cast<std::size_t>(n));
        }
        return true;
    }

    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) override {
        if (s_ == INVALID_SOCKET || out.empty()) return std::nullopt;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (waitReady(false, deadline)) {
            const int n = ::recv(s_, reinterpret_cast<char*>(out.data()),
                                 static_cast<int>(out.size()), 0);
            if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) continue;
            if (n == SOCKET_ERROR) { close(); return std::nullopt; }
            if (n == 0) { close(); return 0; }
            return static_cast<std::size_t>(n);
        }
        return std::nullopt;
    }

    void close() noexcept override {
        if (s_ != INVALID_SOCKET) {
            ::shutdown(s_, SD_BOTH);
            ::closesocket(s_);
            s_ = INVALID_SOCKET;
        }
    }

private:
    bool waitReady(bool writing, std::chrono::steady_clock::time_point deadline) const noexcept {
        for (;;) {
            if (s_ == INVALID_SOCKET) return false;
            auto leftUs = std::chrono::duration_cast<std::chrono::microseconds>(
                deadline - std::chrono::steady_clock::now()).count();
            if (leftUs <= 0) return false;
            leftUs = (std::min<decltype(leftUs)>)(leftUs, 100000);
            timeval tv{static_cast<long>(leftUs / 1000000), static_cast<long>(leftUs % 1000000)};
            fd_set ready, errors;
            FD_ZERO(&ready);
            FD_ZERO(&errors);
            FD_SET(s_, &ready);
            FD_SET(s_, &errors);
            const int n = ::select(0, writing ? nullptr : &ready,
                                   writing ? &ready : nullptr, &errors, &tv);
            if (n == SOCKET_ERROR || FD_ISSET(s_, &errors)) return false;
            if (n > 0 && FD_ISSET(s_, &ready)) return true;
        }
    }

    SOCKET s_ = INVALID_SOCKET;
};

std::unique_ptr<IByteStream> connectLoopbackTcp(std::uint16_t port, int timeoutMs) {
    if (!ensureWinsockInitialized()) return nullptr;
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return nullptr;

    u_long nonBlock = 1;
    if (::ioctlsocket(s, FIONBIO, &nonBlock) != 0) {
        ::closesocket(s);
        return nullptr;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);

    const int rc = ::connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
    if (rc == SOCKET_ERROR) {
        const int err = WSAGetLastError();
        if (err != WSAEWOULDBLOCK) {
            ::closesocket(s);
            return nullptr;
        }
        const auto waitMs = (std::max)(1, timeoutMs);
        timeval tv{waitMs / 1000, (waitMs % 1000) * 1000};
        fd_set wr, ex;
        FD_ZERO(&wr);
        FD_ZERO(&ex);
        FD_SET(s, &wr);
        FD_SET(s, &ex);
        if (::select(0, nullptr, &wr, &ex, &tv) <= 0 || !FD_ISSET(s, &wr) || FD_ISSET(s, &ex)) {
            ::closesocket(s);
            return nullptr;
        }
        int soErr = 0;
        int soLen = sizeof(soErr);
        if (::getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &soLen) != 0 ||
            soErr != 0) {
            ::closesocket(s);
            return nullptr;
        }
    }
    return std::make_unique<LocalWinsockStream>(s);
}

std::string bytesToString(const PlistNode& node) {
    if (const auto* s = node.asString()) return *s;
    if (const auto* d = node.asData()) {
        return std::string(reinterpret_cast<const char*>(d->data()), d->size());
    }
    return {};
}

std::wstring makeTempKeyContainerName() {
    std::array<std::uint8_t, 12> rnd{};
    (void)crypto::randomBytes(rnd);
    static constexpr wchar_t hex[] = L"0123456789abcdef";
    std::wstring name = L"Daste-UsbTls-";
    for (std::uint8_t b : rnd) {
        name.push_back(hex[b >> 4]);
        name.push_back(hex[b & 0x0Fu]);
    }
    return name;
}

void pushDerLength(Bytes& out, std::size_t len) {
    if (len < 0x80) {
        out.push_back(static_cast<std::uint8_t>(len));
        return;
    }
    std::array<std::uint8_t, sizeof(std::size_t)> buf{};
    std::size_t count = 0;
    while (len > 0) {
        buf[count++] = static_cast<std::uint8_t>(len & 0xFFu);
        len >>= 8;
    }
    out.push_back(static_cast<std::uint8_t>(0x80u | count));
    while (count > 0) {
        out.push_back(buf[--count]);
    }
}

// Wraps PKCS#1 RSAPrivateKey DER bytes inside a RFC 5208 PKCS#8 PrivateKeyInfo envelope.
Bytes wrapPkcs1RsaInPkcs8(std::span<const std::uint8_t> pkcs1Der) {
    static constexpr std::array<std::uint8_t, 18> kRsaAlgAndVersion{
        0x02, 0x01, 0x00,                                           // INTEGER 0
        0x30, 0x0D,                                                 // SEQUENCE AlgorithmIdentifier
        0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, // OID 1.2.840.113549.1.1.1 (rsaEncryption)
        0x01,                                                       // (rest of OID)
        0x05, 0x00                                                  // NULL
    };
    Bytes octetHeader{0x04};
    pushDerLength(octetHeader, pkcs1Der.size());

    const std::size_t innerSize = kRsaAlgAndVersion.size() + octetHeader.size() + pkcs1Der.size();
    Bytes pkcs8{0x30};
    pushDerLength(pkcs8, innerSize);
    pkcs8.insert(pkcs8.end(), kRsaAlgAndVersion.begin(), kRsaAlgAndVersion.end());
    pkcs8.insert(pkcs8.end(), octetHeader.begin(), octetHeader.end());
    pkcs8.insert(pkcs8.end(), pkcs1Der.begin(), pkcs1Der.end());
    return pkcs8;
}

bool importHostPrivateKeyFromPem(
    std::string_view keyPem,
    NCRYPT_PROV_HANDLE& outProv,
    NCRYPT_KEY_HANDLE& outKey,
    std::wstring& outContainerName) {
    outProv = 0;
    outKey = 0;
    outContainerName.clear();
    auto keyDer = decodePemBlock(keyPem, "PRIVATE KEY");
    if (!keyDer || keyDer->empty()) return false;

    const bool isPkcs1Rsa = keyPem.find("BEGIN RSA PRIVATE KEY") != std::string_view::npos;
    Bytes pkcs8Der;
    if (isPkcs1Rsa) {
        pkcs8Der = wrapPkcs1RsaInPkcs8(*keyDer);
        crypto::secureZero(*keyDer);
    } else {
        pkcs8Der = std::move(*keyDer);
    }

    const SECURITY_STATUS provRc = NCryptOpenStorageProvider(&outProv, MS_KEY_STORAGE_PROVIDER, 0);
    if (FAILED(provRc) || !outProv) {
        crypto::secureZero(pkcs8Der);
        return false;
    }

    outContainerName = makeTempKeyContainerName();
    NCryptBuffer nameBuf{};
    nameBuf.BufferType = NCRYPTBUFFER_PKCS_KEY_NAME;
    nameBuf.pvBuffer = outContainerName.data();
    nameBuf.cbBuffer = static_cast<ULONG>((outContainerName.size() + 1) * sizeof(wchar_t));

    NCryptBufferDesc paramDesc{};
    paramDesc.ulVersion = NCRYPTBUFFER_VERSION;
    paramDesc.cBuffers = 1;
    paramDesc.pBuffers = &nameBuf;

    const SECURITY_STATUS rc = NCryptImportKey(
        outProv,
        0,
        NCRYPT_PKCS8_PRIVATE_KEY_BLOB,
        &paramDesc,
        &outKey,
        pkcs8Der.data(),
        static_cast<DWORD>(pkcs8Der.size()),
        NCRYPT_SILENT_FLAG | NCRYPT_OVERWRITE_KEY_FLAG);
    crypto::secureZero(pkcs8Der);
    if (FAILED(rc) || !outKey) {
        outContainerName.clear();
        if (outKey) { NCryptFreeObject(outKey); outKey = 0; }
        if (outProv) { NCryptFreeObject(outProv); outProv = 0; }
        return false;
    }
    return true;
}

bool verifyRemoteCertMatchesPairRecord(
    PCCERT_CONTEXT remoteCert,
    const std::optional<Bytes>& expectedDeviceDer,
    const std::optional<Bytes>& expectedRootDer) noexcept {
    if (!remoteCert || !remoteCert->pbCertEncoded || remoteCert->cbCertEncoded == 0) return false;
    const std::span<const std::uint8_t> remoteSpan(remoteCert->pbCertEncoded, remoteCert->cbCertEncoded);

    if (expectedDeviceDer && !expectedDeviceDer->empty()) {
        if (remoteSpan.size() == expectedDeviceDer->size() &&
            crypto::constantTimeEqual(remoteSpan, *expectedDeviceDer)) {
            return true;
        }
    }
    if (expectedRootDer && !expectedRootDer->empty()) {
        PCCERT_CONTEXT rootCert = CertCreateCertificateContext(
            X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
            expectedRootDer->data(),
            static_cast<DWORD>(expectedRootDer->size()));
        if (rootCert) {
            const BOOL signedByRoot = CryptVerifyCertificateSignatureEx(
                0,
                X509_ASN_ENCODING,
                CRYPT_VERIFY_CERT_SIGN_SUBJECT_CERT,
                const_cast<PCERT_CONTEXT>(remoteCert),
                CRYPT_VERIFY_CERT_SIGN_ISSUER_CERT,
                const_cast<PCERT_CONTEXT>(rootCert),
                0,
                nullptr);
            CertFreeCertificateContext(rootCert);
            if (signedByRoot) return true;
        }
    }
    return false;
}

} // namespace

UsbPairRecord::~UsbPairRecord() {
    if (!hostPrivateKeyPem.empty()) {
        crypto::secureZero(std::span<std::uint8_t>(
            reinterpret_cast<std::uint8_t*>(hostPrivateKeyPem.data()),
            hostPrivateKeyPem.size()));
    }
}

std::optional<Bytes> decodePemBlock(std::string_view pem, std::string_view labelHint) {
    std::string_view slice = pem;
    if (!labelHint.empty()) {
        const std::string marker = "-----BEGIN " + std::string(labelHint);
        const auto pos = pem.find(marker);
        if (pos != std::string_view::npos) {
            slice = pem.substr(pos);
        }
    }
    if (slice.empty() || slice.size() > static_cast<std::size_t>(std::numeric_limits<DWORD>::max())) {
        return std::nullopt;
    }
    DWORD derLen = 0;
    if (!CryptStringToBinaryA(
            slice.data(), static_cast<DWORD>(slice.size()),
            CRYPT_STRING_BASE64HEADER, nullptr, &derLen, nullptr, nullptr) || derLen == 0) {
        return std::nullopt;
    }
    Bytes der(derLen);
    if (!CryptStringToBinaryA(
            slice.data(), static_cast<DWORD>(slice.size()),
            CRYPT_STRING_BASE64HEADER, der.data(), &derLen, nullptr, nullptr)) {
        crypto::secureZero(der);
        return std::nullopt;
    }
    der.resize(derLen);
    return der;
}

std::optional<UsbPairRecord> parseUsbPairRecordPlist(std::string_view xml) {
    const auto doc = parseXmlPlistDoc(xml);
    if (!doc) return std::nullopt;
    const auto* hostId = doc->find("HostID");
    const auto* sysBuid = doc->find("SystemBUID");
    const auto* hostCert = doc->find("HostCertificate");
    const auto* hostKey = doc->find("HostPrivateKey");
    if (!hostId || !sysBuid || !hostCert || !hostKey) return std::nullopt;

    UsbPairRecord rec;
    rec.hostId = bytesToString(*hostId);
    rec.systemBuid = bytesToString(*sysBuid);
    rec.hostCertificatePem = bytesToString(*hostCert);
    rec.hostPrivateKeyPem = bytesToString(*hostKey);
    if (const auto* devCert = doc->find("DeviceCertificate")) {
        rec.deviceCertificatePem = bytesToString(*devCert);
    }
    if (const auto* rootCert = doc->find("RootCertificate")) {
        rec.rootCertificatePem = bytesToString(*rootCert);
    }
    if (rec.hostId.empty() || rec.systemBuid.empty() ||
        rec.hostCertificatePem.empty() || rec.hostPrivateKeyPem.empty()) {
        return std::nullopt;
    }
    return rec;
}

std::vector<std::uint8_t> encodeUsbmuxdFrame(
    std::uint32_t message, std::uint32_t tag, std::string_view xmlBody) {
    Bytes pkt;
    pkt.reserve(kUsbmuxdHeaderBytes + xmlBody.size());
    pushLe32(pkt, static_cast<std::uint32_t>(kUsbmuxdHeaderBytes + xmlBody.size()));
    pushLe32(pkt, kUsbmuxdVersion1);
    pushLe32(pkt, message);
    pushLe32(pkt, tag);
    pkt.insert(pkt.end(), xmlBody.begin(), xmlBody.end());
    return pkt;
}

std::uint16_t encodeUsbmuxdConnectPort(std::uint16_t hostOrderPort) noexcept {
    return htons(hostOrderPort);
}

std::vector<std::uint8_t> encodeLockdowndFrame(std::string_view xmlBody) {
    Bytes pkt;
    pkt.reserve(4 + xmlBody.size());
    pushBe32(pkt, static_cast<std::uint32_t>(xmlBody.size()));
    pkt.insert(pkt.end(), xmlBody.begin(), xmlBody.end());
    return pkt;
}

// ---------------- SchannelTlsStream ----------------

struct SchannelTlsStream::State {
    std::unique_ptr<IByteStream> raw;
    NCRYPT_PROV_HANDLE hProv = 0;
    NCRYPT_KEY_HANDLE hKey = 0;
    std::wstring containerName;
    PCCERT_CONTEXT cert = nullptr;
    CredHandle cred{};
    CtxtHandle ctx{};
    SecPkgContext_StreamSizes sizes{};
    Bytes encRecvBuf;
    Bytes decRecvBuf;
    bool handshakeDone = false;
    bool closed = false;

    State() {
        SecInvalidateHandle(&cred);
        SecInvalidateHandle(&ctx);
    }

    ~State() {
        close();
    }

    void close() noexcept {
        closed = true;
        if (raw) {
            raw->close();
            raw.reset();
        }
        if (SecIsValidHandle(&ctx)) {
            DeleteSecurityContext(&ctx);
            SecInvalidateHandle(&ctx);
        }
        if (SecIsValidHandle(&cred)) {
            FreeCredentialsHandle(&cred);
            SecInvalidateHandle(&cred);
        }
        if (cert) {
            CertSetCertificateContextProperty(cert, CERT_KEY_PROV_INFO_PROP_ID, 0, nullptr);
            CertFreeCertificateContext(cert);
            cert = nullptr;
        }
        if (hKey) {
            if (NCryptDeleteKey(hKey, 0) != ERROR_SUCCESS) {
                NCryptFreeObject(hKey);
            }
            hKey = 0;
        }
        if (hProv) {
            NCryptFreeObject(hProv);
            hProv = 0;
        }
        containerName.clear();
        crypto::secureZero(decRecvBuf);
        decRecvBuf.clear();
        encRecvBuf.clear();
    }
};

SchannelTlsStream::SchannelTlsStream(std::unique_ptr<State> state) noexcept
    : state_(std::move(state)) {}

SchannelTlsStream::~SchannelTlsStream() = default;

std::unique_ptr<SchannelTlsStream> SchannelTlsStream::connect(
    std::unique_ptr<IByteStream> underlying,
    std::string_view hostCertPem,
    std::string_view hostPrivateKeyPem,
    std::string_view expectedDeviceCertPem,
    std::string_view expectedRootCertPem,
    int timeoutMs) {
    if (!underlying) return nullptr;
    auto certDer = decodePemBlock(hostCertPem, "CERTIFICATE");
    if (!certDer || certDer->empty()) return nullptr;

    std::optional<Bytes> deviceDer;
    if (!expectedDeviceCertPem.empty()) {
        deviceDer = decodePemBlock(expectedDeviceCertPem, "CERTIFICATE");
        if (!deviceDer) return nullptr;
    }
    std::optional<Bytes> rootDer;
    if (!expectedRootCertPem.empty()) {
        rootDer = decodePemBlock(expectedRootCertPem, "CERTIFICATE");
        if (!rootDer) return nullptr;
    }
    if (!deviceDer && !rootDer) return nullptr;

    auto st = std::make_unique<State>();
    st->raw = std::move(underlying);
    st->cert = CertCreateCertificateContext(
        X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
        certDer->data(), static_cast<DWORD>(certDer->size()));
    if (!st->cert) return nullptr;

    if (!importHostPrivateKeyFromPem(hostPrivateKeyPem, st->hProv, st->hKey, st->containerName)) {
        return nullptr;
    }
    CRYPT_KEY_PROV_INFO provInfo{};
    provInfo.pwszContainerName = st->containerName.data();
    provInfo.pwszProvName = const_cast<LPWSTR>(MS_KEY_STORAGE_PROVIDER);
    provInfo.dwProvType = 0;
    provInfo.dwKeySpec = 0;
    if (!CertSetCertificateContextProperty(st->cert, CERT_KEY_PROV_INFO_PROP_ID, 0, &provInfo)) {
        return nullptr;
    }

    SCHANNEL_CRED credData{};
    credData.dwVersion = SCHANNEL_CRED_VERSION;
    credData.cCreds = 1;
    credData.paCred = &st->cert;
    credData.grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT;
    credData.dwFlags =
        SCH_CRED_NO_DEFAULT_CREDS | SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_SERVERNAME_CHECK;

    TimeStamp expiry{};
    SECURITY_STATUS rc = AcquireCredentialsHandleW(
        nullptr, const_cast<wchar_t*>(UNISP_NAME_W), SECPKG_CRED_OUTBOUND,
        nullptr, &credData, nullptr, nullptr, &st->cred, &expiry);
    if (rc != SEC_E_OK) return nullptr;

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    constexpr ULONG flags =
        ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY |
        ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM | ISC_REQ_USE_SUPPLIED_CREDS;

    bool started = false;
    for (;;) {
        const auto leftMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (leftMs <= 0) return nullptr;

        SecBuffer inBuf[2]{
            {static_cast<ULONG>(st->encRecvBuf.size()), SECBUFFER_TOKEN,
             st->encRecvBuf.empty() ? nullptr : st->encRecvBuf.data()},
            {0, SECBUFFER_EMPTY, nullptr}
        };
        SecBufferDesc inDesc{SECBUFFER_VERSION, 2, inBuf};
        SecBuffer outBuf[2]{{0, SECBUFFER_TOKEN, nullptr}, {0, SECBUFFER_ALERT, nullptr}};
        SecBufferDesc outDesc{SECBUFFER_VERSION, 2, outBuf};

        struct FreeOut {
            SecBuffer (&b)[2];
            ~FreeOut() {
                if (b[1].pvBuffer && b[1].pvBuffer != b[0].pvBuffer) FreeContextBuffer(b[1].pvBuffer);
                if (b[0].pvBuffer) FreeContextBuffer(b[0].pvBuffer);
            }
        } freeOut{outBuf};

        ULONG attrs = 0;
        TimeStamp ts{};
        rc = InitializeSecurityContextW(
            &st->cred,
            started ? &st->ctx : nullptr,
            nullptr,
            flags,
            0,
            0,
            started ? &inDesc : nullptr,
            0,
            &st->ctx,
            &outDesc,
            &attrs,
            &ts);

        if (rc == SEC_E_INCOMPLETE_MESSAGE) {
            std::array<std::uint8_t, 8192> chunk{};
            const auto got = st->raw->readSome(chunk, static_cast<int>(leftMs));
            if (!got || *got == 0) return nullptr;
            st->encRecvBuf.insert(st->encRecvBuf.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(*got));
            continue;
        }

        if (rc != SEC_E_OK && rc != SEC_I_CONTINUE_NEEDED) {
            return nullptr;
        }
        started = true;

        if (inBuf[1].BufferType == SECBUFFER_EXTRA && inBuf[1].cbBuffer <= st->encRecvBuf.size()) {
            const std::size_t extra = inBuf[1].cbBuffer;
            const std::size_t consumed = st->encRecvBuf.size() - extra;
            st->encRecvBuf.erase(st->encRecvBuf.begin(), st->encRecvBuf.begin() + static_cast<std::ptrdiff_t>(consumed));
        } else {
            st->encRecvBuf.clear();
        }

        if (outBuf[0].BufferType == SECBUFFER_TOKEN && outBuf[0].cbBuffer > 0 && outBuf[0].pvBuffer) {
            const auto* ptr = static_cast<const std::uint8_t*>(outBuf[0].pvBuffer);
            if (!st->raw->writeAll(std::span<const std::uint8_t>(ptr, outBuf[0].cbBuffer), static_cast<int>(leftMs))) {
                return nullptr;
            }
        }

        if (rc == SEC_E_OK) {
            break;
        }

        if (st->encRecvBuf.empty()) {
            std::array<std::uint8_t, 8192> chunk{};
            const auto remMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now()).count();
            if (remMs <= 0) return nullptr;
            const auto got = st->raw->readSome(chunk, static_cast<int>(remMs));
            if (!got || *got == 0) return nullptr;
            st->encRecvBuf.insert(st->encRecvBuf.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(*got));
        }
    }

    PCCERT_CONTEXT remoteCert = nullptr;
    if (QueryContextAttributesW(&st->ctx, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &remoteCert) != SEC_E_OK || !remoteCert) {
        return nullptr;
    }
    const bool pinned = verifyRemoteCertMatchesPairRecord(remoteCert, deviceDer, rootDer);
    CertFreeCertificateContext(remoteCert);
    if (!pinned) return nullptr;

    if (QueryContextAttributesW(&st->ctx, SECPKG_ATTR_STREAM_SIZES, &st->sizes) != SEC_E_OK ||
        st->sizes.cbMaximumMessage == 0) {
        return nullptr;
    }
    st->handshakeDone = true;
    return std::unique_ptr<SchannelTlsStream>(new SchannelTlsStream(std::move(st)));
}

bool SchannelTlsStream::writeAll(std::span<const std::uint8_t> data, int timeoutMs) {
    if (!state_ || state_->closed || !state_->handshakeDone || !state_->raw) return false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    std::size_t off = 0;
    while (off < data.size()) {
        const std::size_t chunkLen = (std::min)(data.size() - off, static_cast<std::size_t>(state_->sizes.cbMaximumMessage));
        Bytes msgBuf(state_->sizes.cbHeader + chunkLen + state_->sizes.cbTrailer);
        std::memcpy(msgBuf.data() + state_->sizes.cbHeader, data.data() + off, chunkLen);

        SecBuffer bufs[4]{
            {state_->sizes.cbHeader, SECBUFFER_STREAM_HEADER, msgBuf.data()},
            {static_cast<ULONG>(chunkLen), SECBUFFER_DATA, msgBuf.data() + state_->sizes.cbHeader},
            {state_->sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, msgBuf.data() + state_->sizes.cbHeader + chunkLen},
            {0, SECBUFFER_EMPTY, nullptr}
        };
        SecBufferDesc desc{SECBUFFER_VERSION, 4, bufs};
        if (EncryptMessage(&state_->ctx, 0, &desc, 0) != SEC_E_OK) {
            crypto::secureZero(msgBuf);
            close();
            return false;
        }
        const std::size_t totalOut = bufs[0].cbBuffer + bufs[1].cbBuffer + bufs[2].cbBuffer;
        const auto leftMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (leftMs <= 0 || !state_->raw->writeAll(std::span<const std::uint8_t>(msgBuf.data(), totalOut), static_cast<int>(leftMs))) {
            crypto::secureZero(msgBuf);
            close();
            return false;
        }
        crypto::secureZero(msgBuf);
        off += chunkLen;
    }
    return true;
}

std::optional<std::size_t> SchannelTlsStream::readSome(std::span<std::uint8_t> out, int timeoutMs) {
    if (!state_ || state_->closed || !state_->handshakeDone || !state_->raw || out.empty()) {
        return std::nullopt;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    for (;;) {
        if (!state_->decRecvBuf.empty()) {
            const std::size_t n = (std::min)(out.size(), state_->decRecvBuf.size());
            std::copy_n(state_->decRecvBuf.begin(), n, out.begin());
            state_->decRecvBuf.erase(state_->decRecvBuf.begin(),
                                     state_->decRecvBuf.begin() + static_cast<std::ptrdiff_t>(n));
            return n;
        }

        if (!state_->encRecvBuf.empty()) {
            SecBuffer bufs[4]{
                {static_cast<ULONG>(state_->encRecvBuf.size()), SECBUFFER_DATA, state_->encRecvBuf.data()},
                {0, SECBUFFER_EMPTY, nullptr},
                {0, SECBUFFER_EMPTY, nullptr},
                {0, SECBUFFER_EMPTY, nullptr}
            };
            SecBufferDesc desc{SECBUFFER_VERSION, 4, bufs};
            const SECURITY_STATUS rc = DecryptMessage(&state_->ctx, &desc, 0, nullptr);
            if (rc == SEC_E_OK || rc == SEC_I_CONTEXT_EXPIRED) {
                const std::uint8_t* extraPtr = nullptr;
                ULONG extraLen = 0;
                for (const auto& b : bufs) {
                    if (b.BufferType == SECBUFFER_DATA && b.cbBuffer > 0 && b.pvBuffer) {
                        const auto* p = static_cast<const std::uint8_t*>(b.pvBuffer);
                        state_->decRecvBuf.insert(state_->decRecvBuf.end(), p, p + b.cbBuffer);
                    } else if (b.BufferType == SECBUFFER_EXTRA && b.cbBuffer > 0 && b.pvBuffer) {
                        extraPtr = static_cast<const std::uint8_t*>(b.pvBuffer);
                        extraLen = b.cbBuffer;
                    }
                }
                if (extraPtr && extraLen <= state_->encRecvBuf.size()) {
                    Bytes rem(extraPtr, extraPtr + extraLen);
                    state_->encRecvBuf = std::move(rem);
                } else {
                    state_->encRecvBuf.clear();
                }
                if (!state_->decRecvBuf.empty()) continue;
                if (rc == SEC_I_CONTEXT_EXPIRED) {
                    close();
                    return 0;
                }
                continue;
            }
            if (rc != SEC_E_INCOMPLETE_MESSAGE) {
                close();
                return std::nullopt;
            }
        }

        const auto leftMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (leftMs <= 0) return std::nullopt;

        std::array<std::uint8_t, 16384> chunk{};
        const auto got = state_->raw->readSome(chunk, static_cast<int>(leftMs));
        if (!got) return std::nullopt;
        if (*got == 0) {
            close();
            return 0;
        }
        state_->encRecvBuf.insert(state_->encRecvBuf.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(*got));
    }
}

void SchannelTlsStream::close() noexcept {
    if (state_) state_->close();
}

// ---------------- UsbmuxdClient ----------------

UsbmuxdClient::UsbmuxdClient(std::uint16_t port, StreamFactory customDialer) noexcept
    : port_(port), dialer_(std::move(customDialer)) {}

std::unique_ptr<IByteStream> UsbmuxdClient::dialMux(int timeoutMs) const {
    if (dialer_) return dialer_(port_, timeoutMs);
    return connectLoopbackTcp(port_, timeoutMs);
}

namespace {

std::optional<PlistNode> sendUsbmuxdPlistRequest(
    IByteStream& stream, std::uint32_t tag, const PlistNode& body, int timeoutMs) {
    const std::string xml = serializeXmlPlistDoc(body);
    const Bytes frame = encodeUsbmuxdFrame(kUsbmuxdMsgPlist, tag, xml);
    if (!stream.writeAll(frame, timeoutMs)) return std::nullopt;

    std::array<std::uint8_t, kUsbmuxdHeaderBytes> hdr{};
    if (!stream.readExact(hdr, timeoutMs)) return std::nullopt;
    const std::uint32_t length = readLe32(std::span<const std::uint8_t, 4>(hdr.data(), 4));
    const std::uint32_t version = readLe32(std::span<const std::uint8_t, 4>(hdr.data() + 4, 4));
    const std::uint32_t message = readLe32(std::span<const std::uint8_t, 4>(hdr.data() + 8, 4));
    const std::uint32_t respTag = readLe32(std::span<const std::uint8_t, 4>(hdr.data() + 12, 4));
    if (length < kUsbmuxdHeaderBytes || length > kMaxFrameBytes ||
        version != kUsbmuxdVersion1 || message != kUsbmuxdMsgPlist || respTag != tag) {
        return std::nullopt;
    }
    const std::size_t bodyLen = length - kUsbmuxdHeaderBytes;
    Bytes respBody(bodyLen);
    if (bodyLen > 0 && !stream.readExact(respBody, timeoutMs)) return std::nullopt;
    return parseXmlPlistDoc(std::string_view(reinterpret_cast<const char*>(respBody.data()), respBody.size()));
}

PlistNode::Dict makeClientMetaDict(std::string_view messageType) {
    PlistNode::Dict d;
    d.emplace_back("MessageType", PlistNode(std::string(messageType)));
    d.emplace_back("ClientVersionString", PlistNode("Daste"));
    d.emplace_back("ProgName", PlistNode("Daste"));
    d.emplace_back("kLibUSBMuxVersion", PlistNode(std::int64_t(3)));
    return d;
}

} // namespace

std::optional<std::vector<UsbDeviceInfo>> UsbmuxdClient::listUsbDevices(
    UsbCoreDeviceStatus& outStatus, int timeoutMs) const {
    auto stream = dialMux(timeoutMs);
    if (!stream) {
        outStatus = UsbCoreDeviceStatus::serviceUnavailable;
        return std::nullopt;
    }
    const auto reply = sendUsbmuxdPlistRequest(
        *stream, 1, PlistNode(makeClientMetaDict("ListDevices")), timeoutMs);
    stream->close();
    if (!reply) {
        outStatus = UsbCoreDeviceStatus::serviceUnavailable;
        return std::nullopt;
    }

    const auto* listNode = reply->find("DeviceList");
    const auto* listArr = listNode ? listNode->asArray() : nullptr;
    if (!listArr) {
        outStatus = UsbCoreDeviceStatus::serviceUnavailable;
        return std::nullopt;
    }

    std::vector<UsbDeviceInfo> result;
    for (const auto& entry : *listArr) {
        const auto* props = entry.find("Properties");
        if (!props) continue;
        const auto* connType = props->find("ConnectionType");
        const auto* connTypeStr = connType ? connType->asString() : nullptr;
        if (!connTypeStr || *connTypeStr != "USB") continue;

        const auto* devIdNode = props->find("DeviceID");
        const auto* udidNode = props->find("SerialNumber");
        const auto devId = devIdNode ? devIdNode->asUnsigned() : std::nullopt;
        const auto* udidStr = udidNode ? udidNode->asString() : nullptr;
        if (!devId || !udidStr || udidStr->empty()) continue;
        result.push_back(UsbDeviceInfo{static_cast<std::uint32_t>(*devId), *udidStr});
    }
    outStatus = UsbCoreDeviceStatus::ok;
    return result;
}

std::optional<UsbPairRecord> UsbmuxdClient::readPairRecord(
    std::string_view udid, UsbCoreDeviceStatus& outStatus, int timeoutMs) const {
    auto stream = dialMux(timeoutMs);
    if (!stream) {
        outStatus = UsbCoreDeviceStatus::serviceUnavailable;
        return std::nullopt;
    }
    auto req = makeClientMetaDict("ReadPairRecord");
    req.emplace_back("PairRecordID", PlistNode(std::string(udid)));
    const auto reply = sendUsbmuxdPlistRequest(*stream, 2, PlistNode(std::move(req)), timeoutMs);
    stream->close();
    if (!reply) {
        outStatus = UsbCoreDeviceStatus::missingTrust;
        return std::nullopt;
    }

    const auto* dataNode = reply->find("PairRecordData");
    const auto* rawData = dataNode ? dataNode->asData() : nullptr;
    if (!rawData || rawData->empty()) {
        outStatus = UsbCoreDeviceStatus::missingTrust;
        return std::nullopt;
    }
    auto parsed = parseUsbPairRecordPlist(
        std::string_view(reinterpret_cast<const char*>(rawData->data()), rawData->size()));
    if (!parsed) {
        outStatus = UsbCoreDeviceStatus::missingTrust;
        return std::nullopt;
    }
    outStatus = UsbCoreDeviceStatus::ok;
    return parsed;
}

std::unique_ptr<IByteStream> UsbmuxdClient::connectDevicePort(
    std::uint32_t deviceId, std::uint16_t hostOrderPort,
    UsbCoreDeviceStatus& outStatus, int timeoutMs) const {
    auto stream = dialMux(timeoutMs);
    if (!stream) {
        outStatus = UsbCoreDeviceStatus::serviceUnavailable;
        return nullptr;
    }
    auto req = makeClientMetaDict("Connect");
    req.emplace_back("DeviceID", PlistNode(std::uint64_t(deviceId)));
    req.emplace_back("PortNumber", PlistNode(std::uint64_t(encodeUsbmuxdConnectPort(hostOrderPort))));

    const auto reply = sendUsbmuxdPlistRequest(*stream, 3, PlistNode(std::move(req)), timeoutMs);
    if (!reply) {
        outStatus = UsbCoreDeviceStatus::lockdownFailed;
        return nullptr;
    }
    const auto* msgType = reply->find("MessageType");
    const auto* numNode = reply->find("Number");
    const auto num = numNode ? numNode->asUnsigned() : std::nullopt;
    if (!msgType || !msgType->asString() || *msgType->asString() != "Result" || !num || *num != 0) {
        outStatus = UsbCoreDeviceStatus::lockdownFailed;
        return nullptr;
    }
    outStatus = UsbCoreDeviceStatus::ok;
    return stream;
}

// ---------------- LockdowndClient ----------------

LockdowndClient::LockdowndClient(std::unique_ptr<IByteStream> stream) noexcept
    : stream_(std::move(stream)) {}

std::optional<Bytes> LockdowndClient::exchangePlistBytes(std::string_view xml, int timeoutMs) {
    if (!stream_) return std::nullopt;
    const Bytes frame = encodeLockdowndFrame(xml);
    if (!stream_->writeAll(frame, timeoutMs)) return std::nullopt;

    std::array<std::uint8_t, 4> hdr{};
    if (!stream_->readExact(hdr, timeoutMs)) return std::nullopt;
    const std::uint32_t len = readBe32(hdr);
    if (len == 0 || len > kMaxFrameBytes) return std::nullopt;
    Bytes body(len);
    if (!stream_->readExact(body, timeoutMs)) return std::nullopt;
    return body;
}

bool LockdowndClient::startSession(const UsbPairRecord& record, int timeoutMs) {
    PlistNode::Dict req;
    req.emplace_back("Label", PlistNode("Daste"));
    req.emplace_back("Request", PlistNode("StartSession"));
    req.emplace_back("HostID", PlistNode(record.hostId));
    req.emplace_back("SystemBUID", PlistNode(record.systemBuid));

    const auto rawResp = exchangePlistBytes(serializeXmlPlistDoc(PlistNode(std::move(req))), timeoutMs);
    if (!rawResp) return false;
    const auto parsed = parseXmlPlistDoc(
        std::string_view(reinterpret_cast<const char*>(rawResp->data()), rawResp->size()));
    if (!parsed || parsed->find("Error")) return false;

    if (const auto* sid = parsed->find("SessionID"); sid && sid->asString()) {
        sessionId_ = *sid->asString();
    }
    sessionActive_ = true;

    const auto* enableSsl = parsed->find("EnableSessionSSL");
    if (enableSsl && enableSsl->asBool() && *enableSsl->asBool()) {
        auto tls = SchannelTlsStream::connect(
            std::move(stream_),
            record.hostCertificatePem,
            record.hostPrivateKeyPem,
            record.deviceCertificatePem,
            record.rootCertificatePem,
            timeoutMs);
        if (!tls) return false;
        stream_ = std::move(tls);
        sslActive_ = true;
    }
    return true;
}

bool LockdowndClient::tryEnableWifiConnections(int timeoutMs) {
    if (!sessionActive_) return false;
    PlistNode::Dict req;
    req.emplace_back("Label", PlistNode("Daste"));
    req.emplace_back("Request", PlistNode("SetValue"));
    req.emplace_back("Domain", PlistNode("com.apple.mobile.wireless_lockdown"));
    req.emplace_back("Key", PlistNode("EnableWifiConnections"));
    req.emplace_back("Value", PlistNode(true));

    const auto rawResp = exchangePlistBytes(serializeXmlPlistDoc(PlistNode(std::move(req))), timeoutMs);
    if (!rawResp) return false;
    const auto parsed = parseXmlPlistDoc(
        std::string_view(reinterpret_cast<const char*>(rawResp->data()), rawResp->size()));
    return parsed && !parsed->find("Error");
}

bool LockdowndClient::startService(
    std::string_view serviceName,
    std::uint16_t& outPort,
    bool& outEnableServiceSsl,
    int timeoutMs) {
    outPort = 0;
    outEnableServiceSsl = false;
    if (!sessionActive_) return false;

    PlistNode::Dict req;
    req.emplace_back("Label", PlistNode("Daste"));
    req.emplace_back("Request", PlistNode("StartService"));
    req.emplace_back("Service", PlistNode(std::string(serviceName)));

    const auto rawResp = exchangePlistBytes(serializeXmlPlistDoc(PlistNode(std::move(req))), timeoutMs);
    if (!rawResp) return false;
    const auto parsed = parseXmlPlistDoc(
        std::string_view(reinterpret_cast<const char*>(rawResp->data()), rawResp->size()));
    if (!parsed || parsed->find("Error")) return false;

    const auto* portNode = parsed->find("Port");
    const auto portVal = portNode ? portNode->asUnsigned() : std::nullopt;
    if (!portVal || *portVal == 0 || *portVal > 65535) return false;
    outPort = static_cast<std::uint16_t>(*portVal);

    if (const auto* sslNode = parsed->find("EnableServiceSSL"); sslNode && sslNode->asBool()) {
        outEnableServiceSsl = *sslNode->asBool();
    }
    return true;
}

// ---------------- UsbCoreDeviceProxy ----------------

UsbCoreDeviceProxy::UsbCoreDeviceProxy(std::unique_ptr<IByteStream> stream, CdTunnelInfo info) noexcept
    : stream_(std::move(stream)), info_(std::move(info)) {}

UsbCoreDeviceProxy::~UsbCoreDeviceProxy() {
    closeCarrier();
}

bool UsbCoreDeviceProxy::sendPacket(std::span<const std::uint8_t> packet, int timeoutMs) {
    if (!stream_ || packet.size() < 40) return false;
    return stream_->writeAll(packet, timeoutMs);
}

bool UsbCoreDeviceProxy::recvPacket(Bytes& outPacket, int timeoutMs, bool& timedOut) {
    timedOut = false;
    if (!stream_) return false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    for (;;) {
        if (rxBuf_.size() >= 40) {
            const std::size_t payloadLen = (std::size_t(rxBuf_[4]) << 8) | rxBuf_[5];
            const std::size_t total = 40 + payloadLen;
            if (rxBuf_.size() >= total) {
                outPacket.assign(rxBuf_.begin(), rxBuf_.begin() + static_cast<std::ptrdiff_t>(total));
                rxBuf_.erase(rxBuf_.begin(), rxBuf_.begin() + static_cast<std::ptrdiff_t>(total));
                return true;
            }
        }
        const auto leftMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        if (leftMs <= 0) {
            timedOut = true;
            return false;
        }
        std::array<std::uint8_t, 16384> chunk{};
        const auto got = stream_->readSome(chunk, static_cast<int>(leftMs));
        if (!got) {
            if (std::chrono::steady_clock::now() + std::chrono::milliseconds(5) >= deadline) {
                timedOut = true;
                return false;
            }
            return false;
        }
        if (*got == 0) return false;
        rxBuf_.insert(rxBuf_.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(*got));
    }
}

void UsbCoreDeviceProxy::closeCarrier() noexcept {
    if (stream_) stream_->close();
}

namespace {

std::optional<CdTunnelInfo> performUsbCdTunnelHandshake(IByteStream& stream, int timeoutMs) {
    JsonValue::Object req;
    req.emplace_back("type", "clientHandshakeRequest");
    req.emplace_back("mtu", static_cast<std::int64_t>(kDefaultMtu));
    const std::string body = JsonValue(std::move(req)).dump();

    Bytes pkt(kCdTunnelMagic.begin(), kCdTunnelMagic.end());
    pushBe16(pkt, static_cast<std::uint16_t>(body.size()));
    pkt.insert(pkt.end(), body.begin(), body.end());
    if (!stream.writeAll(pkt, timeoutMs)) return std::nullopt;

    std::array<std::uint8_t, 10> hdr{};
    if (!stream.readExact(hdr, timeoutMs)) return std::nullopt;
    if (!std::equal(kCdTunnelMagic.begin(), kCdTunnelMagic.end(), hdr.begin())) return std::nullopt;
    const std::size_t len = (std::size_t(hdr[8]) << 8) | hdr[9];
    if (len == 0 || len > 65535) return std::nullopt;
    Bytes resp(len);
    if (!stream.readExact(resp, timeoutMs)) return std::nullopt;

    const auto parsed = JsonValue::parse(
        std::string_view(reinterpret_cast<const char*>(resp.data()), resp.size()));
    if (!parsed) return std::nullopt;
    const auto* clientParams = parsed->find("clientParameters");
    const auto* clientAddr = clientParams ? clientParams->find("address") : nullptr;
    const auto* serverAddr = parsed->find("serverAddress");
    const auto* rsdPortNode = parsed->find("serverRSDPort");
    if (!clientAddr || !clientAddr->asString() || !serverAddr || !serverAddr->asString() ||
        !rsdPortNode || !rsdPortNode->asInt()) {
        return std::nullopt;
    }

    CdTunnelInfo info;
    info.clientAddress = *clientAddr->asString();
    info.serverAddress = *serverAddr->asString();
    if (const auto* nm = clientParams->find("netmask"); nm && nm->asString()) {
        info.netmask = *nm->asString();
    }
    if (const auto* m = clientParams->find("mtu"); m && m->asInt()) {
        info.mtu = static_cast<std::uint16_t>(std::clamp<std::int64_t>(*m->asInt(), 576, 65535));
    }
    info.serverRsdPort = static_cast<std::uint16_t>(*rsdPortNode->asInt());
    if (info.serverRsdPort == 0) return std::nullopt;
    return info;
}

} // namespace

UsbOpenResult openUsbCoreDeviceProxy(const UsbOpenOptions& opts) {
    UsbOpenResult res;
    UsbmuxdClient mux(opts.usbmuxdPort, opts.customMuxDialer);

    UsbCoreDeviceStatus st = UsbCoreDeviceStatus::serviceUnavailable;
    const auto devices = mux.listUsbDevices(st, opts.timeoutMs);
    if (!devices) {
        res.status = st;
        return res;
    }
    if (devices->empty()) {
        res.status = UsbCoreDeviceStatus::noUsbDevice;
        return res;
    }
    if (devices->size() > 1) {
        res.status = UsbCoreDeviceStatus::multipleUsbDevices;
        return res;
    }

    const UsbDeviceInfo& target = (*devices)[0];
    res.udid = target.udid;

    const auto pairRecord = mux.readPairRecord(target.udid, st, opts.timeoutMs);
    if (!pairRecord) {
        res.status = st;
        return res;
    }

    auto lockStream = mux.connectDevicePort(target.deviceId, opts.lockdowndPort, st, opts.timeoutMs);
    if (!lockStream) {
        res.status = (st == UsbCoreDeviceStatus::serviceUnavailable)
                         ? UsbCoreDeviceStatus::serviceUnavailable
                         : UsbCoreDeviceStatus::lockdownFailed;
        return res;
    }

    LockdowndClient lockdown(std::move(lockStream));
    if (!lockdown.startSession(*pairRecord, opts.timeoutMs)) {
        res.status = UsbCoreDeviceStatus::missingTrust;
        return res;
    }
    if (opts.enableWifiConnections) {
        (void)lockdown.tryEnableWifiConnections(3000);
    }

    std::uint16_t proxyPort = 0;
    bool enableProxySsl = false;
    if (!lockdown.startService(
            "com.apple.internal.devicecompute.CoreDeviceProxy",
            proxyPort, enableProxySsl, opts.timeoutMs)) {
        res.status = UsbCoreDeviceStatus::tunnelFailed;
        return res;
    }

    auto proxyStream = mux.connectDevicePort(target.deviceId, proxyPort, st, opts.timeoutMs);
    if (!proxyStream) {
        res.status = UsbCoreDeviceStatus::tunnelFailed;
        return res;
    }

    if (enableProxySsl) {
        proxyStream = SchannelTlsStream::connect(
            std::move(proxyStream),
            pairRecord->hostCertificatePem,
            pairRecord->hostPrivateKeyPem,
            pairRecord->deviceCertificatePem,
            pairRecord->rootCertificatePem,
            opts.timeoutMs);
        if (!proxyStream) {
            res.status = UsbCoreDeviceStatus::tunnelFailed;
            return res;
        }
    }

    const auto cdInfo = performUsbCdTunnelHandshake(*proxyStream, opts.timeoutMs);
    if (!cdInfo) {
        res.status = UsbCoreDeviceStatus::tunnelFailed;
        return res;
    }

    res.status = UsbCoreDeviceStatus::ok;
    res.proxy = std::make_unique<UsbCoreDeviceProxy>(std::move(proxyStream), *cdInfo);
    return res;
}

} // namespace dk::sync::apple
