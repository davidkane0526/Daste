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
#include <array>
#include <atomic>
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#ifndef CERT_NCRYPT_KEY_HANDLE_PROP_ID
#define CERT_NCRYPT_KEY_HANDLE_PROP_ID 78
#endif

namespace {

using namespace dk::sync::apple;

std::string toBase64(std::span<const std::uint8_t> data) {
    DWORD len = 0;
    if (!CryptBinaryToStringA(
            data.data(), static_cast<DWORD>(data.size()),
            CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &len)) {
        return {};
    }
    std::string out(len, '\0');
    if (!CryptBinaryToStringA(
            data.data(), static_cast<DWORD>(data.size()),
            CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, out.data(), &len)) {
        return {};
    }
    while (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}

std::string wrapPem(std::string_view label, std::span<const std::uint8_t> der) {
    const std::string b64 = toBase64(der);
    std::string out = "-----BEGIN " + std::string(label) + "-----\n";
    for (std::size_t off = 0; off < b64.size(); off += 64) {
        out += b64.substr(off, 64);
        out += '\n';
    }
    out += "-----END " + std::string(label) + "-----\n";
    return out;
}

struct EphemeralIdentity {
    NCRYPT_PROV_HANDLE prov = 0;
    NCRYPT_KEY_HANDLE key = 0;
    PCCERT_CONTEXT cert = nullptr;
    std::wstring containerName;
    std::string certPem;
    std::string pkcs8KeyPem;
    std::string pkcs1KeyPem;

    ~EphemeralIdentity() {
        if (cert) {
            CertSetCertificateContextProperty(cert, CERT_KEY_PROV_INFO_PROP_ID, 0, nullptr);
            CertFreeCertificateContext(cert);
        }
        if (key) {
            if (NCryptDeleteKey(key, 0) != ERROR_SUCCESS) NCryptFreeObject(key);
        }
        if (prov) NCryptFreeObject(prov);
    }
};

std::unique_ptr<EphemeralIdentity> createEphemeralRsaIdentity(const wchar_t* cn, const wchar_t* keyTag) {
    // Create a temporary named CNG key so LSASS/Schannel can sign during tests, then delete in ~EphemeralIdentity().
    auto id = std::make_unique<EphemeralIdentity>();
    id->containerName = std::wstring(L"Daste-TestKey-") + keyTag;
    assert(SUCCEEDED(NCryptOpenStorageProvider(&id->prov, MS_KEY_STORAGE_PROVIDER, 0)));
    assert(SUCCEEDED(NCryptCreatePersistedKey(
        id->prov, &id->key, NCRYPT_RSA_ALGORITHM, id->containerName.c_str(), 0, NCRYPT_OVERWRITE_KEY_FLAG)));

    DWORD length = 2048;
    DWORD exportPolicy = NCRYPT_ALLOW_EXPORT_FLAG | NCRYPT_ALLOW_PLAINTEXT_EXPORT_FLAG;
    DWORD usage = NCRYPT_ALLOW_SIGNING_FLAG | NCRYPT_ALLOW_DECRYPT_FLAG;
    assert(SUCCEEDED(NCryptSetProperty(id->key, NCRYPT_LENGTH_PROPERTY, reinterpret_cast<PBYTE>(&length), sizeof(length), 0)));
    assert(SUCCEEDED(NCryptSetProperty(id->key, NCRYPT_EXPORT_POLICY_PROPERTY, reinterpret_cast<PBYTE>(&exportPolicy), sizeof(exportPolicy), 0)));
    assert(SUCCEEDED(NCryptSetProperty(id->key, NCRYPT_KEY_USAGE_PROPERTY, reinterpret_cast<PBYTE>(&usage), sizeof(usage), 0)));
    assert(SUCCEEDED(NCryptFinalizeKey(id->key, NCRYPT_SILENT_FLAG)));

    DWORD pkcs8Len = 0;
    assert(SUCCEEDED(NCryptExportKey(
        id->key, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, nullptr, nullptr, 0, &pkcs8Len, 0)));
    Bytes pkcs8(pkcs8Len);
    assert(SUCCEEDED(NCryptExportKey(
        id->key, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, nullptr, pkcs8.data(), pkcs8Len, &pkcs8Len, 0)));
    pkcs8.resize(pkcs8Len);
    id->pkcs8KeyPem = wrapPem("PRIVATE KEY", pkcs8);

    DWORD fullLen = 0;
    assert(SUCCEEDED(NCryptExportKey(
        id->key, 0, BCRYPT_RSAFULLPRIVATE_BLOB, nullptr, nullptr, 0, &fullLen, 0)));
    Bytes fullBlob(fullLen);
    assert(SUCCEEDED(NCryptExportKey(
        id->key, 0, BCRYPT_RSAFULLPRIVATE_BLOB, nullptr, fullBlob.data(), fullLen, &fullLen, 0)));

    // Build CAPI PRIVATEKEYBLOB (little-endian) from BCRYPT_RSAFULLPRIVATE_BLOB (big-endian) for PKCS#1 test.
    BCRYPT_RSAKEY_BLOB hdr{};
    std::memcpy(&hdr, fullBlob.data(), sizeof(hdr));
    assert(hdr.Magic == BCRYPT_RSAFULLPRIVATE_MAGIC);
    struct CapiHdr {
        BLOBHEADER b;
        RSAPUBKEY r;
    };
    Bytes capi(sizeof(CapiHdr) + hdr.cbModulus + 5 * hdr.cbPrime1 + hdr.cbModulus);
    auto* ch = reinterpret_cast<CapiHdr*>(capi.data());
    ch->b.bType = PRIVATEKEYBLOB;
    ch->b.bVersion = CUR_BLOB_VERSION;
    ch->b.reserved = 0;
    ch->b.aiKeyAlg = CALG_RSA_KEYX;
    ch->r.magic = 0x32415352u;
    ch->r.bitlen = hdr.BitLength;
    ch->r.pubexp = 0;
    for (ULONG i = 0; i < hdr.cbPublicExp; ++i) {
        ch->r.pubexp = (ch->r.pubexp << 8) | fullBlob[sizeof(hdr) + i];
    }
    std::size_t srcOff = sizeof(hdr) + hdr.cbPublicExp;
    std::size_t dstOff = sizeof(CapiHdr);
    auto revCopy = [&](ULONG len) {
        std::reverse_copy(fullBlob.data() + srcOff, fullBlob.data() + srcOff + len, capi.data() + dstOff);
        srcOff += len;
        dstOff += len;
    };
    revCopy(hdr.cbModulus);
    revCopy(hdr.cbPrime1);
    revCopy(hdr.cbPrime2);
    revCopy(hdr.cbPrime1); // dp
    revCopy(hdr.cbPrime2); // dq
    revCopy(hdr.cbPrime1); // iq
    revCopy(hdr.cbModulus); // d

    DWORD pkcs1Len = 0;
    assert(CryptEncodeObjectEx(
        X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, PKCS_RSA_PRIVATE_KEY,
        capi.data(), 0, nullptr, nullptr, &pkcs1Len));
    Bytes pkcs1(pkcs1Len);
    assert(CryptEncodeObjectEx(
        X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, PKCS_RSA_PRIVATE_KEY,
        capi.data(), 0, nullptr, pkcs1.data(), &pkcs1Len));
    pkcs1.resize(pkcs1Len);
    id->pkcs1KeyPem = wrapPem("RSA PRIVATE KEY", pkcs1);

    DWORD nameBlobLen = 0;
    assert(CertStrToNameW(X509_ASN_ENCODING, cn, CERT_X500_NAME_STR, nullptr, nullptr, &nameBlobLen, nullptr));
    Bytes nameBytes(nameBlobLen);
    assert(CertStrToNameW(X509_ASN_ENCODING, cn, CERT_X500_NAME_STR, nullptr, nameBytes.data(), &nameBlobLen, nullptr));
    CERT_NAME_BLOB subj{nameBlobLen, nameBytes.data()};

    CRYPT_KEY_PROV_INFO kpi{};
    kpi.pwszContainerName = id->containerName.data();
    kpi.pwszProvName = const_cast<LPWSTR>(MS_KEY_STORAGE_PROVIDER);
    kpi.dwProvType = 0;
    kpi.dwKeySpec = 0;

    CRYPT_ALGORITHM_IDENTIFIER sigAlg{};
    sigAlg.pszObjId = const_cast<LPSTR>(szOID_RSA_SHA256RSA);
    id->cert = CertCreateSelfSignCertificate(
        static_cast<HCRYPTPROV_OR_NCRYPT_KEY_HANDLE>(id->key),
        &subj,
        0,
        &kpi,
        &sigAlg,
        nullptr,
        nullptr,
        nullptr);
    assert(id->cert != nullptr);
    assert(CertSetCertificateContextProperty(
        id->cert, CERT_KEY_PROV_INFO_PROP_ID, 0, &kpi));
    id->certPem = wrapPem("CERTIFICATE", std::span<const std::uint8_t>(id->cert->pbCertEncoded, id->cert->cbCertEncoded));
    return id;
}

class SocketStream final : public IByteStream {
public:
    explicit SocketStream(SOCKET s) noexcept : s_(s) {}
    ~SocketStream() override { close(); }

    bool writeAll(std::span<const std::uint8_t> data, int) override {
        while (!data.empty()) {
            const int n = ::send(s_, reinterpret_cast<const char*>(data.data()), static_cast<int>(data.size()), 0);
            if (n <= 0) return false;
            data = data.subspan(static_cast<std::size_t>(n));
        }
        return true;
    }

    std::optional<std::size_t> readSome(std::span<std::uint8_t> out, int timeoutMs) override {
        const DWORD tv = static_cast<DWORD>(timeoutMs);
        setsockopt(s_, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
        const int n = ::recv(s_, reinterpret_cast<char*>(out.data()), static_cast<int>(out.size()), 0);
        if (n < 0) return std::nullopt;
        return static_cast<std::size_t>(n);
    }

    void close() noexcept override {
        if (s_ != INVALID_SOCKET) {
            ::shutdown(s_, SD_BOTH);
            ::closesocket(s_);
            s_ = INVALID_SOCKET;
        }
    }

private:
    SOCKET s_;
};

// Minimal Schannel TLS 1.2 server helper for loopback verification.
struct SchannelServerSession {
    CredHandle cred{};
    CtxtHandle ctx{};
    SecPkgContext_StreamSizes sizes{};
    Bytes encIn;
    Bytes decIn;

    SchannelServerSession() {
        SecInvalidateHandle(&cred);
        SecInvalidateHandle(&ctx);
    }
    ~SchannelServerSession() {
        if (SecIsValidHandle(&ctx)) DeleteSecurityContext(&ctx);
        if (SecIsValidHandle(&cred)) FreeCredentialsHandle(&cred);
    }

    bool handshake(IByteStream& sock, PCCERT_CONTEXT serverCert, bool requireMutualAuth, PCCERT_CONTEXT expectedClientCert = nullptr) {
        SCHANNEL_CRED sc{};
        sc.dwVersion = SCHANNEL_CRED_VERSION;
        sc.cCreds = 1;
        sc.paCred = &serverCert;
        sc.grbitEnabledProtocols = SP_PROT_TLS1_2_SERVER;
        sc.dwFlags = SCH_CRED_NO_SYSTEM_MAPPER | SCH_CRED_DISABLE_RECONNECTS;

        TimeStamp expiry{};
        const SECURITY_STATUS arc = AcquireCredentialsHandleW(
                nullptr, const_cast<wchar_t*>(UNISP_NAME_W), SECPKG_CRED_INBOUND,
                nullptr, &sc, nullptr, nullptr, &cred, &expiry);
        if (arc != SEC_E_OK) {
            std::fprintf(stderr, "[srv] AcquireCredentialsHandleW failed rc=0x%08lx\n", static_cast<unsigned long>(arc));
            return false;
        }

        const ULONG reqFlags =
            ASC_REQ_ALLOCATE_MEMORY | ASC_REQ_STREAM | ASC_REQ_CONFIDENTIALITY |
            (requireMutualAuth ? ASC_REQ_MUTUAL_AUTH : 0u);

        bool started = false;
        for (;;) {
            if (encIn.empty()) {
                std::array<std::uint8_t, 8192> buf{};
                const auto got = sock.readSome(buf, 5000);
                if (!got || *got == 0) return false;
                encIn.insert(encIn.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(*got));
            }
            SecBuffer inB[2]{
                {static_cast<ULONG>(encIn.size()), SECBUFFER_TOKEN, encIn.data()},
                {0, SECBUFFER_EMPTY, nullptr}
            };
            SecBufferDesc inD{SECBUFFER_VERSION, 2, inB};
            SecBuffer outB[2]{{0, SECBUFFER_TOKEN, nullptr}, {0, SECBUFFER_ALERT, nullptr}};
            SecBufferDesc outD{SECBUFFER_VERSION, 2, outB};
            ULONG attrs = 0;
            TimeStamp ts{};
            const SECURITY_STATUS rc = AcceptSecurityContext(
                &cred, started ? &ctx : nullptr, &inD, reqFlags, 0, &ctx, &outD, &attrs, &ts);
            if (rc == SEC_E_INCOMPLETE_MESSAGE) {
                std::array<std::uint8_t, 8192> buf{};
                const auto got = sock.readSome(buf, 5000);
                if (!got || *got == 0) return false;
                encIn.insert(encIn.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(*got));
                continue;
            }
            if (rc != SEC_E_OK && rc != SEC_I_CONTINUE_NEEDED) {
                std::fprintf(stderr, "[srv] AcceptSecurityContext failed rc=0x%08lx\n", static_cast<unsigned long>(rc));
                if (outB[0].pvBuffer) FreeContextBuffer(outB[0].pvBuffer);
                if (outB[1].pvBuffer && outB[1].pvBuffer != outB[0].pvBuffer) FreeContextBuffer(outB[1].pvBuffer);
                return false;
            }
            started = true;
            if (inB[1].BufferType == SECBUFFER_EXTRA && inB[1].cbBuffer <= encIn.size()) {
                const std::size_t keep = inB[1].cbBuffer;
                const std::size_t drop = encIn.size() - keep;
                encIn.erase(encIn.begin(), encIn.begin() + static_cast<std::ptrdiff_t>(drop));
            } else {
                encIn.clear();
            }
            if (outB[0].BufferType == SECBUFFER_TOKEN && outB[0].cbBuffer > 0 && outB[0].pvBuffer) {
                const auto* p = static_cast<const std::uint8_t*>(outB[0].pvBuffer);
                const bool sent = sock.writeAll(std::span<const std::uint8_t>(p, outB[0].cbBuffer), 5000);
                FreeContextBuffer(outB[0].pvBuffer);
                if (outB[1].pvBuffer && outB[1].pvBuffer != outB[0].pvBuffer) FreeContextBuffer(outB[1].pvBuffer);
                if (!sent) return false;
            } else {
                if (outB[0].pvBuffer) FreeContextBuffer(outB[0].pvBuffer);
                if (outB[1].pvBuffer && outB[1].pvBuffer != outB[0].pvBuffer) FreeContextBuffer(outB[1].pvBuffer);
            }
            if (rc == SEC_E_OK) break;
        }

        if (expectedClientCert) {
            PCCERT_CONTEXT client = nullptr;
            if (QueryContextAttributesW(&ctx, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &client) != SEC_E_OK || !client) {
                return false;
            }
            const bool match = client->cbCertEncoded == expectedClientCert->cbCertEncoded &&
                               std::memcmp(client->pbCertEncoded, expectedClientCert->pbCertEncoded, client->cbCertEncoded) == 0;
            CertFreeCertificateContext(client);
            if (!match) return false;
        }
        return QueryContextAttributesW(&ctx, SECPKG_ATTR_STREAM_SIZES, &sizes) == SEC_E_OK;
    }

    bool writeEncrypted(IByteStream& sock, std::span<const std::uint8_t> plain) {
        Bytes buf(sizes.cbHeader + plain.size() + sizes.cbTrailer);
        std::memcpy(buf.data() + sizes.cbHeader, plain.data(), plain.size());
        SecBuffer b[4]{
            {sizes.cbHeader, SECBUFFER_STREAM_HEADER, buf.data()},
            {static_cast<ULONG>(plain.size()), SECBUFFER_DATA, buf.data() + sizes.cbHeader},
            {sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, buf.data() + sizes.cbHeader + plain.size()},
            {0, SECBUFFER_EMPTY, nullptr}
        };
        SecBufferDesc d{SECBUFFER_VERSION, 4, b};
        if (EncryptMessage(&ctx, 0, &d, 0) != SEC_E_OK) return false;
        return sock.writeAll(std::span<const std::uint8_t>(buf.data(), b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer), 5000);
    }

    bool readEncryptedExact(IByteStream& sock, std::span<std::uint8_t> out) {
        while (decIn.size() < out.size()) {
            if (!encIn.empty()) {
                SecBuffer b[4]{
                    {static_cast<ULONG>(encIn.size()), SECBUFFER_DATA, encIn.data()},
                    {0, SECBUFFER_EMPTY, nullptr},
                    {0, SECBUFFER_EMPTY, nullptr},
                    {0, SECBUFFER_EMPTY, nullptr}
                };
                SecBufferDesc d{SECBUFFER_VERSION, 4, b};
                const SECURITY_STATUS rc = DecryptMessage(&ctx, &d, 0, nullptr);
                if (rc == SEC_E_OK) {
                    const std::uint8_t* ep = nullptr;
                    ULONG el = 0;
                    for (const auto& sec : b) {
                        if (sec.BufferType == SECBUFFER_DATA && sec.cbBuffer && sec.pvBuffer) {
                            const auto* p = static_cast<const std::uint8_t*>(sec.pvBuffer);
                            decIn.insert(decIn.end(), p, p + sec.cbBuffer);
                        } else if (sec.BufferType == SECBUFFER_EXTRA && sec.cbBuffer && sec.pvBuffer) {
                            ep = static_cast<const std::uint8_t*>(sec.pvBuffer);
                            el = sec.cbBuffer;
                        }
                    }
                    if (ep && el <= encIn.size()) encIn.assign(ep, ep + el);
                    else encIn.clear();
                    continue;
                }
                if (rc != SEC_E_INCOMPLETE_MESSAGE) return false;
            }
            std::array<std::uint8_t, 8192> buf{};
            const auto got = sock.readSome(buf, 5000);
            if (!got || *got == 0) return false;
            encIn.insert(encIn.end(), buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(*got));
        }
        std::copy_n(decIn.begin(), out.size(), out.begin());
        decIn.erase(decIn.begin(), decIn.begin() + static_cast<std::ptrdiff_t>(out.size()));
        return true;
    }
};

std::string buildSamplePairRecordXml(const EphemeralIdentity& host, const EphemeralIdentity& dev) {
    auto b64Str = [](const std::string& pem) {
        return Bytes(pem.begin(), pem.end());
    };
    PlistNode::Dict d;
    d.emplace_back("HostID", PlistNode("11111111-2222-3333-4444-555555555555"));
    d.emplace_back("SystemBUID", PlistNode("AAAAAAAA-BBBB-CCCC-DDDD-EEEEEEEEEEEE"));
    d.emplace_back("HostCertificate", PlistNode(b64Str(host.certPem)));
    d.emplace_back("HostPrivateKey", PlistNode(b64Str(host.pkcs1KeyPem)));
    d.emplace_back("DeviceCertificate", PlistNode(b64Str(dev.certPem)));
    return serializeXmlPlistDoc(PlistNode(std::move(d)));
}

void testFramingAndPairRecordParsing(const EphemeralIdentity& host, const EphemeralIdentity& dev) {
    // 1. usbmuxd Connect port must be htons-encoded network byte order stored as integer.
    assert(encodeUsbmuxdConnectPort(62078) == 32498);

    // 2. usbmuxd 16-byte LE frame header
    const auto frame = encodeUsbmuxdFrame(8, 42, "<plist/>");
    assert(frame.size() == 24);
    assert(frame[0] == 24 && frame[4] == 1 && frame[8] == 8 && frame[12] == 42);

    // 3. lockdownd 4-byte BE header
    const auto ldFrame = encodeLockdowndFrame("hello");
    assert(ldFrame.size() == 9);
    assert(ldFrame[0] == 0 && ldFrame[1] == 0 && ldFrame[2] == 0 && ldFrame[3] == 5);

    // 4. Parse XML pair record
    const auto xml = buildSamplePairRecordXml(host, dev);
    const auto parsed = parseUsbPairRecordPlist(xml);
    assert(parsed.has_value());
    assert(parsed->hostId == "11111111-2222-3333-4444-555555555555");
    assert(parsed->systemBuid == "AAAAAAAA-BBBB-CCCC-DDDD-EEEEEEEEEEEE");
    assert(parsed->hostCertificatePem == host.certPem);
    assert(parsed->hostPrivateKeyPem == host.pkcs1KeyPem);
    assert(parsed->deviceCertificatePem == dev.certPem);
}

void testSchannelLoopbackWithPkcs1AndPkcs8(
    const EphemeralIdentity& host, const EphemeralIdentity& dev, const EphemeralIdentity& rogue) {
    auto runOnce = [&](std::string_view keyPem, std::string_view expectedPeerPem, bool expectOk) {
        SOCKET srvListen = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        assert(srvListen != INVALID_SOCKET);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        assert(::bind(srvListen, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0);
        assert(::listen(srvListen, 1) == 0);
        int addrLen = sizeof(addr);
        assert(::getsockname(srvListen, reinterpret_cast<sockaddr*>(&addr), &addrLen) == 0);
        const std::uint16_t port = ntohs(addr.sin_port);

        std::atomic_bool srvOk{false};
        std::thread serverThread([&] {
            SOCKET acc = ::accept(srvListen, nullptr, nullptr);
            ::closesocket(srvListen);
            if (acc == INVALID_SOCKET) return;
            SocketStream sSock(acc);
            SchannelServerSession srv;
            if (!srv.handshake(sSock, dev.cert, true, host.cert)) return;
            std::array<std::uint8_t, 4> rx{};
            if (!srv.readEncryptedExact(sSock, rx)) return;
            if (std::memcmp(rx.data(), "PING", 4) != 0) return;
            if (!srv.writeEncrypted(sSock, std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>("PONG"), 4))) {
                return;
            }
            srvOk.store(true);
        });

        SOCKET cli = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        assert(::connect(cli, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0);
        auto rawCli = std::make_unique<SocketStream>(cli);
        auto tlsCli = SchannelTlsStream::connect(
            std::move(rawCli), host.certPem, keyPem, expectedPeerPem, {}, 5000);
        if (expectOk) {
            assert(tlsCli != nullptr);
            assert(tlsCli->writeAll(std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>("PING"), 4), 5000));
            std::array<std::uint8_t, 4> reply{};
            assert(tlsCli->readExact(reply, 5000));
            assert(std::memcmp(reply.data(), "PONG", 4) == 0);
            tlsCli->close();
        } else {
            assert(tlsCli == nullptr);
        }
        serverThread.join();
        if (expectOk) assert(srvOk.load());
        (void)port;
    };

    // PKCS#1 RSA PRIVATE KEY + pinned peer cert
    runOnce(host.pkcs1KeyPem, dev.certPem, true);
    // PKCS#8 PRIVATE KEY + pinned peer cert
    if (!host.pkcs8KeyPem.empty()) {
        runOnce(host.pkcs8KeyPem, dev.certPem, true);
    }
    // Wrong pinned peer cert MUST be rejected!
    runOnce(host.pkcs1KeyPem, rogue.certPem, false);
}

void testMockUsbmuxdLockdownAndCoreDeviceProxy(const EphemeralIdentity& host, const EphemeralIdentity& dev) {
    const std::string pairXml = buildSamplePairRecordXml(host, dev);

    SOCKET srvListen = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    assert(srvListen != INVALID_SOCKET);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    assert(::bind(srvListen, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0);
    assert(::listen(srvListen, 8) == 0);
    int addrLen = sizeof(addr);
    assert(::getsockname(srvListen, reinterpret_cast<sockaddr*>(&addr), &addrLen) == 0);
    const std::uint16_t muxPort = ntohs(addr.sin_port);

    std::atomic_bool stop{false};
    std::atomic_bool wifiEnabledSeen{false};
    std::atomic_bool ipv6RoundTripOk{false};

    std::thread serverThread([&] {
        std::vector<std::thread> conns;
        for (int idx = 0; idx < 4 && !stop.load(); ++idx) {
            SOCKET acc = ::accept(srvListen, nullptr, nullptr);
            if (acc == INVALID_SOCKET) break;
            conns.emplace_back([&, acc] {
                SocketStream sock(acc);
                auto readMuxReq = [&](std::uint32_t& tag) -> std::optional<PlistNode> {
                    std::array<std::uint8_t, 16> h{};
                    if (!sock.readExact(h, 5000)) return std::nullopt;
                    const std::uint32_t len = std::uint32_t(h[0]) | (std::uint32_t(h[1]) << 8) |
                                              (std::uint32_t(h[2]) << 16) | (std::uint32_t(h[3]) << 24);
                    tag = std::uint32_t(h[12]) | (std::uint32_t(h[13]) << 8) |
                          (std::uint32_t(h[14]) << 16) | (std::uint32_t(h[15]) << 24);
                    Bytes body(len - 16);
                    if (!sock.readExact(body, 5000)) return std::nullopt;
                    return parseXmlPlistDoc(std::string_view(
                        reinterpret_cast<const char*>(body.data()), body.size()));
                };
                auto sendMuxReply = [&](std::uint32_t tag, const PlistNode& node) {
                    const auto pkt = encodeUsbmuxdFrame(8, tag, serializeXmlPlistDoc(node));
                    return sock.writeAll(pkt, 5000);
                };

                std::uint32_t tag = 0;
                const auto req = readMuxReq(tag);
                if (!req) return;
                const auto* mType = req->find("MessageType") ? req->find("MessageType")->asString() : nullptr;
                if (!mType) return;

                if (*mType == "ListDevices") {
                    PlistNode::Dict props;
                    props.emplace_back("ConnectionType", PlistNode("USB"));
                    props.emplace_back("DeviceID", PlistNode(std::int64_t(7)));
                    props.emplace_back("SerialNumber", PlistNode("00008140-MOCKUDID"));
                    PlistNode::Dict item;
                    item.emplace_back("Properties", PlistNode(std::move(props)));
                    PlistNode::Array arr;
                    arr.emplace_back(std::move(item));
                    PlistNode::Dict resp;
                    resp.emplace_back("DeviceList", PlistNode(std::move(arr)));
                    sendMuxReply(tag, PlistNode(std::move(resp)));
                } else if (*mType == "ReadPairRecord") {
                    PlistNode::Dict resp;
                    resp.emplace_back("PairRecordData", PlistNode(Bytes(pairXml.begin(), pairXml.end())));
                    sendMuxReply(tag, PlistNode(std::move(resp)));
                } else if (*mType == "Connect") {
                    const auto portVal = req->find("PortNumber")->asUnsigned().value();
                    PlistNode::Dict okResp;
                    okResp.emplace_back("MessageType", PlistNode("Result"));
                    okResp.emplace_back("Number", PlistNode(std::int64_t(0)));
                    sendMuxReply(tag, PlistNode(std::move(okResp)));

                    if (portVal == encodeUsbmuxdConnectPort(62078)) {
                        // Plain StartSession -> upgrade TLS -> SetValue -> StartService
                        std::array<std::uint8_t, 4> hdr{};
                        assert(sock.readExact(hdr, 5000));
                        const std::uint32_t l0 = (std::uint32_t(hdr[0]) << 24) | (std::uint32_t(hdr[1]) << 16) |
                                                 (std::uint32_t(hdr[2]) << 8) | std::uint32_t(hdr[3]);
                        Bytes b0(l0);
                        assert(sock.readExact(b0, 5000));
                        const auto p0 = parseXmlPlistDoc(std::string_view(reinterpret_cast<const char*>(b0.data()), b0.size()));
                        assert(*p0->find("Request")->asString() == "StartSession");

                        PlistNode::Dict sResp;
                        sResp.emplace_back("EnableSessionSSL", PlistNode(true));
                        sResp.emplace_back("SessionID", PlistNode("mock-sess-1"));
                        assert(sock.writeAll(encodeLockdowndFrame(serializeXmlPlistDoc(PlistNode(std::move(sResp)))), 5000));

                        SchannelServerSession tls;
                        assert(tls.handshake(sock, dev.cert, true, host.cert));

                        auto recvEncLd = [&] {
                            std::array<std::uint8_t, 4> lenB{};
                            assert(tls.readEncryptedExact(sock, lenB));
                            const std::uint32_t sz = (std::uint32_t(lenB[0]) << 24) | (std::uint32_t(lenB[1]) << 16) |
                                                     (std::uint32_t(lenB[2]) << 8) | std::uint32_t(lenB[3]);
                            Bytes pay(sz);
                            assert(tls.readEncryptedExact(sock, pay));
                            return parseXmlPlistDoc(std::string_view(reinterpret_cast<const char*>(pay.data()), pay.size()));
                        };
                        auto sendEncLd = [&](const PlistNode& n) {
                            const auto f = encodeLockdowndFrame(serializeXmlPlistDoc(n));
                            assert(tls.writeEncrypted(sock, f));
                        };

                        const auto r1 = recvEncLd();
                        if (*r1->find("Request")->asString() == "SetValue") {
                            wifiEnabledSeen.store(true);
                            PlistNode::Dict vResp;
                            vResp.emplace_back("Request", PlistNode("SetValue"));
                            sendEncLd(PlistNode(std::move(vResp)));

                            const auto r2 = recvEncLd();
                            assert(*r2->find("Request")->asString() == "StartService");
                            assert(*r2->find("Service")->asString() == "com.apple.internal.devicecompute.CoreDeviceProxy");
                        }
                        PlistNode::Dict svcResp;
                        svcResp.emplace_back("Port", PlistNode(std::int64_t(50123)));
                        svcResp.emplace_back("EnableServiceSSL", PlistNode(true));
                        sendEncLd(PlistNode(std::move(svcResp)));
                    } else if (portVal == encodeUsbmuxdConnectPort(50123)) {
                        SchannelServerSession tls;
                        assert(tls.handshake(sock, dev.cert, true, host.cert));

                        std::array<std::uint8_t, 10> cdHdr{};
                        assert(tls.readEncryptedExact(sock, cdHdr));
                        assert(std::memcmp(cdHdr.data(), "CDTunnel", 8) == 0);
                        const std::size_t cdLen = (std::size_t(cdHdr[8]) << 8) | cdHdr[9];
                        Bytes cdBody(cdLen);
                        assert(tls.readEncryptedExact(sock, cdBody));

                        const std::string replyJson =
                            R"({"type":"serverHandshakeResponse","clientParameters":{"address":"fd12::1","netmask":"ffff::","mtu":16000},"serverAddress":"fd12::2","serverRSDPort":58783})";
                        Bytes cdOut{'C', 'D', 'T', 'u', 'n', 'n', 'e', 'l',
                                    static_cast<std::uint8_t>((replyJson.size() >> 8) & 0xFFu),
                                    static_cast<std::uint8_t>(replyJson.size() & 0xFFu)};
                        cdOut.insert(cdOut.end(), replyJson.begin(), replyJson.end());
                        assert(tls.writeEncrypted(sock, cdOut));

                        // Expect 44-byte IPv6 packet from client and echo back
                        Bytes pkt(44);
                        assert(tls.readEncryptedExact(sock, pkt));
                        assert((pkt[0] >> 4) == 6 && pkt[4] == 0 && pkt[5] == 4);
                        assert(tls.writeEncrypted(sock, pkt));
                        ipv6RoundTripOk.store(true);
                    }
                }
            });
        }
        for (auto& t : conns) t.join();
    });

    UsbOpenOptions opts;
    opts.usbmuxdPort = muxPort;
    opts.enableWifiConnections = true;
    opts.timeoutMs = 5000;
    const auto opened = openUsbCoreDeviceProxy(opts);
    assert(opened.status == UsbCoreDeviceStatus::ok);
    assert(opened.udid == "00008140-MOCKUDID");
    assert(opened.proxy != nullptr);
    assert(opened.proxy->info().clientAddress == "fd12::1");
    assert(opened.proxy->info().serverAddress == "fd12::2");
    assert(opened.proxy->info().serverRsdPort == 58783);

    Bytes ipv6(44, 0);
    ipv6[0] = 0x60;
    ipv6[5] = 4; // payload length = 4
    ipv6[40] = 'O'; ipv6[41] = 'K'; ipv6[42] = '!'; ipv6[43] = '!';
    assert(opened.proxy->sendPacket(ipv6, 5000));
    Bytes echoed;
    bool timedOut = false;
    assert(opened.proxy->recvPacket(echoed, 5000, timedOut));
    assert(echoed == ipv6);

    stop.store(true);
    ::closesocket(srvListen);
    serverThread.join();
    assert(wifiEnabledSeen.load());
    assert(ipv6RoundTripOk.load());
}

} // namespace

int main() {
    WSADATA wsa{};
    assert(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);

    auto host = createEphemeralRsaIdentity(L"CN=DasteTestHost", L"Host");
    auto dev = createEphemeralRsaIdentity(L"CN=DasteTestDevice", L"Dev");
    auto rogue = createEphemeralRsaIdentity(L"CN=DasteRogueDevice", L"Rogue");

    testFramingAndPairRecordParsing(*host, *dev);
    testSchannelLoopbackWithPkcs1AndPkcs8(*host, *dev, *rogue);
    testMockUsbmuxdLockdownAndCoreDeviceProxy(*host, *dev);

    std::cout << "AppleUsbCoreDeviceTest PASSED (usbmuxd, lockdownd, CNG PKCS#1/PKCS#8, Schannel mutual TLS, CDTunnel)\n";
    return 0;
}
