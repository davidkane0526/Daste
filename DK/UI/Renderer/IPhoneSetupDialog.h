// Daste - Pure Win32/DialogChrome 4-step iPhone Wireless Sync Setup Wizard.
// Licensed under GNU GPL v3.0.
#pragma once
#include "DialogChrome.h"
#include "NativePrompt.h"
#include "../../Services/WindowsIPhoneClipboard.h"
#include "../../Services/WindowsIPhoneProbe.h"
#include "../../Sync/AppleCryptexDdi.h"
#include <shellapi.h>
#include <atomic>
#include <functional>
#include <future>
#include <mutex>
#include <string>

namespace dk {

struct IPhoneSetupDialog {
    enum : int {
        tab1 = 2910, tab2, tab3, tab4,
        guideText = 2920, statusText,
        btnPrimary = 2930, btnSecondary, btnTertiary, btnNext
    };

    bool zh = true;
    bool dark = false;
    bool high = false;
    int materialMode = 0;
    PanelTheme theme{};
    std::string explicitEndpoint;
    std::function<void(bool granted)> onDdiConsent;
    std::function<void()> onSyncActivated;

    HFONT font = nullptr;
    HBRUSH bg = nullptr;
    int step = 0;

    std::atomic_bool busy{false};
    std::atomic_bool cancel{false};
    std::future<void> worker;
    std::mutex statusMutex;
    std::wstring pendingStatus;
    bool statusDirty = false;
    int pendingAdvanceStep = -1;

    ~IPhoneSetupDialog() {
        cancel.store(true, std::memory_order_release);
        if (worker.valid()) {
            try { worker.wait(); } catch (...) {}
        }
        if (font) DeleteObject(font);
        if (bg) DeleteObject(bg);
    }

    const wchar_t* tx(const wchar_t* en, const wchar_t* cn) const noexcept { return zh ? cn : en; }

    void setAsyncStatus(std::wstring text, int nextStep = -1) {
        std::lock_guard lock(statusMutex);
        pendingStatus = std::move(text);
        statusDirty = true;
        if (nextStep >= 0) pendingAdvanceStep = nextStep;
    }

    void refreshControls(HWND h) {
        if (!IsWindow(h)) return;
        const bool working = busy.load(std::memory_order_acquire);
        auto set = [&](int id, const wchar_t* s) { SetDlgItemTextW(h, id, s); };
        auto showBtn = [&](int id, const wchar_t* label, bool enable = true) {
            HWND ctrl = GetDlgItem(h, id);
            if (!ctrl) return;
            if (!label || !label[0]) {
                ShowWindow(ctrl, SW_HIDE);
                EnableWindow(ctrl, FALSE);
            } else {
                SetWindowTextW(ctrl, label);
                ShowWindow(ctrl, SW_SHOW);
                EnableWindow(ctrl, !working && enable);
            }
        };

        for (int t = 0; t < 4; ++t) {
            if (HWND tb = GetDlgItem(h, tab1 + t)) EnableWindow(tb, !working);
        }

        if (step == 0) {
            set(guideText, tx(
                L"Step 1: Check Windows prerequisites for USB pairing.\n"
                L"- Built-in native C++20 USB CoreDevice stack is included (no external DLL required)\n"
                L"- Apple Devices (Microsoft Store) or Apple Mobile Device Service (AMDS) running on port 27015",
                L"步骤 1：检查本机 USB 配对环境。\n"
                L"• Daste 已内置纯原生 USB CoreDevice 协议栈（无需额外下载 DLL）\n"
                L"• 需要 Apple Devices（微软商店版）或 Apple Mobile Device Service 运行并监听 27015 端口"));
            showBtn(btnPrimary, tx(L"Re-check", L"重新检测"));
            showBtn(btnSecondary, tx(L"Install Apple Devices", L"安装 Apple 组件"));
            showBtn(btnTertiary, tx(L"Start AMDS (Admin)", L"启动服务（管理员）"));
            showBtn(btnNext, tx(L"Next: Pair ->", L"下一步：配对 →"));
        } else if (step == 1) {
            set(guideText, tx(
                L"Step 2: Connect iPhone via USB, unlock the screen, tap 'Trust', and enable Developer Mode (iOS 17.4+, Settings > Privacy & Security > Developer Mode).\nThen click USB Pair and confirm on your iPhone.",
                L"步骤 2：用数据线连接 iPhone 并解锁屏幕，在手机上点击「信任」，并在 设置 > 隐私与安全性 > 开发者模式 中开启开关（需 iOS 17.4+）。\n然后点击下方按钮，并在手机上确认配对。"));
            showBtn(btnPrimary, tx(L"Pair via USB", L"通过 USB 配对"));
            showBtn(btnSecondary, tx(L"Probe USB", L"USB 诊断"));
            showBtn(btnTertiary, nullptr);
            showBtn(btnNext, tx(L"Next: DDI ->", L"下一步：开发者服务 →"));
        } else if (step == 2) {
            set(guideText, tx(
                L"Step 3: Prepare iOS Developer Disk Image (Cryptex1 DDI).\n"
                L"Note: Plugged-in USB cable is used first (unaffected by campus/router isolation); otherwise Wi-Fi is used. Downloaded from GitHub (SHA-256 verified) and signed by Apple TSS.",
                L"步骤 3：准备 iOS 开发者服务镜像（Cryptex1 DDI）。\n"
                L"说明：插着 USB 数据线时将优先通过 USB 直接安装（不受校园网/路由器隔离影响）；拔线后也可通过同一 Wi-Fi 安装。镜像从 GitHub 下载并经固定 SHA-256 校验，再通过 Apple TSS 签名。"));
            showBtn(btnPrimary, tx(L"Prepare & Install DDI", L"准备并安装开发者服务"));
            showBtn(btnSecondary, nullptr);
            showBtn(btnTertiary, nullptr);
            showBtn(btnNext, tx(L"Next: Wireless ->", L"下一步：无线验证 →"));
        } else {
            set(guideText, tx(
                L"Step 4: Unplug the USB cable and verify wireless CoreDevice connection on the same Wi-Fi.\nOnce connected, copy any text on your iPhone to test sync.",
                L"步骤 4：请拔掉 USB 数据线，保持手机与电脑在同一 Wi-Fi 下，点击「验证无线连接」。\n验证通过后将自动开启后台同步，在手机上复制一段文字即可测试。"));
            showBtn(btnPrimary, tx(L"Verify Wireless & Enable", L"验证无线连接并启用"));
            showBtn(btnSecondary, nullptr);
            showBtn(btnTertiary, nullptr);
            showBtn(btnNext, nullptr);
        }
        RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }

    void runEnvProbeAsync(HWND h) {
        if (busy.exchange(true)) return;
        SetDlgItemTextW(h, statusText, tx(L"Checking local environment...", L"正在检测本机环境…"));
        refreshControls(h);
        if (worker.valid()) { try { worker.get(); } catch (...) {} }
        worker = std::async(std::launch::async, [this] {
            const auto env = win32::probeIPhoneEnvironment();
            std::wstring s;
            s += env.ideviceFfiLoadable ? tx(L"[OK] Built-in native USB CoreDevice stack ready (no external DLL needed)\r\n",
                                               L"[正常] 内置原生 USB 协议栈已就绪（无需外部 DLL）\r\n")
                                        : tx(L"[WARN] Built-in USB stack unavailable\r\n",
                                             L"[异常] 内置 USB 协议栈不可用\r\n");
            if (env.amdsServiceRunning) s += tx(L"[OK] Apple Mobile Device Service running\r\n", L"[正常] Apple Mobile Device Service 运行中\r\n");
            else if (env.amdsServiceInstalled) s += tx(L"[WARN] AMDS installed but stopped (click Start AMDS)\r\n", L"[异常] Apple Mobile Device Service 未启动（可点击启动服务）\r\n");
            else s += tx(L"[INFO] Classic AMDS not found (Microsoft Store Apple Devices is also supported)\r\n", L"[提示] 未安装经典 AMDS（若已打开微软商店版 Apple Devices 同样可用）\r\n");
            s += env.usbmuxdPortListening ? tx(L"[OK] Port 27015 listening\r\n", L"[正常] 本地 27015 端口已监听\r\n")
                                          : tx(L"[WARN] Port 27015 not listening (open Apple Devices or start AMDS)\r\n", L"[异常] 本地 27015 端口未监听（请先打开 Apple Devices 或启动服务）\r\n");
            if (env.pairingStatus == sync::apple::PairingLoadStatus::ok) {
                s += tx(L"[OK] Paired iPhone record found (v2 DPAPI)", L"[正常] 已保存 v2 加密配对记录");
                if (!env.deviceName.empty()) {
                    s += L" · ";
                    for (unsigned char c : env.deviceName) { if (c >= 0x20 && c < 0x7F) s.push_back(wchar_t(c)); }
                }
            } else if (env.pairingStatus == sync::apple::PairingLoadStatus::legacyMissingDeviceKey) {
                s += tx(L"[WARN] Legacy pairing record needs repair", L"[异常] 旧版配对记录需要重置并重新配对");
            } else {
                s += tx(L"[INFO] Not yet paired via USB", L"[提示] 尚未完成 USB 配对");
            }
            setAsyncStatus(std::move(s));
            busy.store(false, std::memory_order_release);
        });
    }

    void runUsbAsync(HWND h, bool pair) {
        if (busy.exchange(true)) return;
        SetDlgItemTextW(h, statusText, pair ? tx(L"Pairing via USB... confirm on iPhone.", L"正在通过 USB 配对，请解锁 iPhone 并点击确认…")
                                            : tx(L"Probing USB connection...", L"正在诊断 USB CoreDevice 连接…"));
        refreshControls(h);
        if (worker.valid()) { try { worker.get(); } catch (...) {} }
        worker = std::async(std::launch::async, [this, pair] {
            const auto r = pair ? win32::pairIPhoneOverUsb() : win32::probeIPhoneOverUsb();
            using R = win32::IPhoneProbeResult;
            int adv = -1;
            std::wstring msg;
            switch (r) {
            case R::sdkUnavailable: msg = tx(L"Built-in Windows USB/TLS security stack could not initialize.", L"本机 Windows USB/TLS 安全协议栈初始化失败，请检查系统组件后重试。"); break;
            case R::appleServiceUnavailable: msg = tx(L"Cannot connect to Apple device service (port 27015). Open Apple Devices or start AMDS.", L"无法连接 Apple 设备服务（27015 端口）。请先打开 Apple Devices 或启动服务。"); break;
            case R::noUsbDevice: msg = tx(L"No USB Apple device found. Re-plug cable and unlock iPhone.", L"未检测到 USB 连接的 iPhone。请重新插拔数据线并解锁手机。"); break;
            case R::multipleUsbDevices: msg = tx(L"Multiple Apple USB devices connected. Keep only the target iPhone.", L"检测到多台 Apple 设备，请暂时拔掉其他设备后重试。"); break;
            case R::missingTrust: msg = tx(L"USB trust record missing. Unlock iPhone and tap 'Trust' in Apple Devices.", L"缺少 USB 信任记录。请解锁 iPhone 并在屏幕弹窗（及 Apple Devices）中完成「信任」。"); break;
            case R::usbTunnelUnavailable: msg = tx(L"USB CoreDevice tunnel failed. Check iOS 17.4+, unlock, and Developer Mode.", L"USB CoreDevice 隧道失败。请确认 iOS 17.4+、已解锁且开启开发者模式。"); break;
            case R::ddiRequired:
                msg = tx(L"USB CoreDevice connected, but Developer Disk Image (DDI) is not mounted yet. Continue to Step 3.", L"USB 配对通道正常，但手机尚未挂载开发者服务（DDI），请进入步骤 3 安装。");
                adv = 2;
                break;
            case R::pasteboardUnavailable: msg = tx(L"CoreDevice connected, pasteboard service unavailable. Unlock iPhone and retry.", L"CoreDevice 已连接，但剪贴板服务尚未就绪。请保持手机解锁后重试。"); break;
            case R::pasteboardAvailable:
                msg = tx(L"USB CoreDevice and pasteboard service are ready! Continue to Step 4.", L"USB 通道与剪贴板服务已完全就绪！可直接进入步骤 4 验证无线。");
                adv = 3;
                break;
            case R::remotePairingAlreadySaved:
                msg = tx(L"Pairing record already saved. Proceed to Step 3 (DDI) or Step 4 (Wi-Fi).", L"当前已有加密配对记录。可直接进入步骤 3 检查开发者服务或步骤 4 验证无线。");
                adv = 2;
                break;
            case R::remotePairingFailed: msg = tx(L"USB pairing did not complete. Check Developer Mode (iOS 17.4+) and confirm on unlocked iPhone.", L"USB 远程配对未完成。请检查已开启开发者模式（iOS 17.4+），并在解锁后确认配对。"); break;
            case R::remotePairingSaveFailed: msg = tx(L"Could not save encrypted DPAPI pairing record.", L"无法加密保存当前用户的配对记录，请检查本地配置目录权限。"); break;
            case R::remotePairingSaved:
                msg = tx(L"USB pairing succeeded and saved! Next: Step 3 (DDI).", L"USB 配对成功并已加密保存！下一步将自动跳转到步骤 3（准备开发者服务）。");
                adv = 2;
                break;
            }
            setAsyncStatus(std::move(msg), adv);
            busy.store(false, std::memory_order_release);
        });
    }

    std::wstring formatNoEndpointDiagnostic(
        const win32::IPhoneDiscoveryDiagnostics& diag, bool forDdiStep) const {
        if (diag.sawRemotePairingServices > 0 && diag.authTagMismatches > 0) {
            return tx(
                L"Saw an iPhone on Wi-Fi, but its pairing discovery tag did not match this PC's pairing record. Return to Step 2 and re-pair via USB.",
                L"已在当前 Wi-Fi 中收到 iPhone 的广播，但配对发现密钥（authTag）与本机配对记录不一致。请回到步骤 2 重新执行 USB 配对。");
        }
        if (diag.lanInterfaceCount == 0) {
            return tx(
                L"No active LAN interface detected. Connect Wi-Fi or plug in the USB cable and retry.",
                L"未检测到可用的局域网网卡。请连接同一 Wi-Fi"
                L"，或直接插上 USB 数据线重试。");
        }
        const std::wstring nicCount = std::to_wstring(diag.lanInterfaceCount);
        if (forDdiStep) {
            return zh
                ? (L"未检测到 USB 数据线连接，且在 " + nicCount +
                   L" 个活动网卡上均未收到手机的 mDNS 广播（常见原因：实验室/校园网开启 AP 隔离拦截组播、手机未亮屏解锁、或电脑与手机未处于同一网段）。建议直接插上 USB 数据线完成本步骤，或临时连手机热点重试。")
                : (L"No USB-connected iPhone and 0 Wi-Fi CoreDevice broadcasts received across " + nicCount +
                   L" adapter(s). Likely campus/office AP isolation blocking mDNS, different subnet, or locked screen. Plug in the USB cable to install DDI directly, or try an iPhone hotspot.");
        }
        return zh
            ? (L"在当前 " + nicCount +
               L" 个活动网卡上均未收到 iPhone 的 mDNS 广播。请保持 iPhone 解锁并确认与电脑在同一 Wi-Fi（建议将该 Wi-Fi 设为「专用网络」）；若在实验室/校园网环境下，可能是路由拦截了组播或开启了 AP 隔离，可切换手机热点排查。")
            : (L"0 iPhone CoreDevice broadcasts received across " + nicCount +
               L" adapter(s). Unlock your iPhone on the same Wi-Fi, set this Wi-Fi to Private, and check for campus/router AP isolation (try an iPhone hotspot to isolate).");
    }

    void runDdiInstallAsync(HWND h) {
        if (busy.exchange(true)) return;
        const bool cached = sync::apple::isCryptexDdiCacheValid(sync::apple::defaultCryptexDdiCacheDir());
        if (!cached) {
            const wchar_t* consentMsg = tx(
                L"Download fixed Cryptex1 DDI files from GitHub (doronz88/DeveloperDiskImage), verify pinned SHA-256 hashes, and contact Apple TSS (gs.apple.com) to sign & install?\n\nOnce consented, Daste can also auto-restore DDI after iPhone reboots.",
                L"即将从 GitHub（doronz88/DeveloperDiskImage）下载固定版本的 Cryptex1 开发者镜像并做内置 SHA-256 校验，然后连接 Apple 签名服务器（gs.apple.com）签名安装到 iPhone。\n\n同意后，手机重启导致 DDI 卸载时 Daste 也可自动恢复。是否继续？");
            const int ans = dk::nativePrompt(
                h, consentMsg, L"Daste", MB_YESNO | MB_ICONQUESTION,
                tx(L"Continue", L"继续"), tx(L"Cancel", L"取消"),
                tx(L"OK", L"确定"), tx(L"Cancel", L"取消"),
                theme, dark, high, materialMode, false);
            if (ans != IDYES) {
                busy.store(false, std::memory_order_release);
                return;
            }
            if (onDdiConsent) onDdiConsent(true);
        }
        SetDlgItemTextW(h, statusText, tx(L"Preparing DDI...", L"正在准备开发者服务镜像（DDI）…"));
        refreshControls(h);
        if (worker.valid()) { try { worker.get(); } catch (...) {} }
        worker = std::async(std::launch::async, [this] {
            auto progressCb = [this](std::string_view stage, int pct) {
                std::wstring line;
                if (stage == "ddi_cache_hit") line = tx(L"Cached DDI verified (SHA-256 OK)", L"本地 DDI 缓存 SHA-256 校验通过");
                else if (stage == "ddi_downloading") line = tx(L"Downloading pinned DDI from GitHub mirror...", L"正在从镜像下载并校验 Cryptex1 DDI…");
                else if (stage == "ddi_usb_connected") line = tx(L"Connected to iPhone over USB, preparing DDI mount...", L"已通过 USB 连接 iPhone，正在准备挂载开发者服务…");
                else if (stage == "ddi_loading_assets") line = tx(L"Loading verified assets...", L"正在加载本地镜像资源…");
                else if (stage == "ddi_reading_device_ids") line = tx(L"Reading device personalization IDs over Wi-Fi...", L"正在无线读取设备个性化参数…");
                else if (stage == "ddi_signing_tss") line = tx(L"Requesting Cryptex1 signature from Apple TSS...", L"正在向 Apple TSS 服务器请求签名…");
                else if (stage == "ddi_uploading_image") line = tx(L"Uploading DDI payload to iPhone cryptexd...", L"正在向手机传输开发者磁盘镜像…");
                else if (stage == "ddi_mounting") line = tx(L"Mounting Cryptex1 DDI on iPhone...", L"正在挂载开发者镜像…");
                else line = tx(L"Installing DDI...", L"正在安装开发者服务…");
                line += L" (" + std::to_wstring(pct) + L"%)";
                setAsyncStatus(std::move(line));
            };
            win32::IPhoneDiscoveryDiagnostics diag{};
            const auto r = win32::installIPhoneDdiOverWifi(explicitEndpoint, true, progressCb, &cancel, &diag);
            using R = win32::IPhoneDdiInstallResult;
            int adv = -1;
            std::wstring msg;
            switch (r) {
            case R::missingPairing: msg = tx(L"No pairing record. Complete Step 2 (USB Pair) first.", L"尚未配对，请先回到步骤 2 完成 USB 配对。"); break;
            case R::legacyPairingNeedsRepair: msg = tx(L"Legacy pairing record needs repair. Re-pair via USB.", L"旧版配对记录无法验证身份，请遗忘后重新 USB 配对。"); break;
            case R::noEndpoint: msg = formatNoEndpointDiagnostic(diag, true); break;
            case R::tcpConnectFailed: msg = tx(L"Found iPhone but TCP connection failed (possible AP/client isolation or VPN TUN).", L"已发现 iPhone 但连接被拒（常见于校园网/公司网客户端隔离或 VPN TUN）。请尝试手机热点。"); break;
            case R::deviceIdentityMismatch: msg = tx(L"Peer identity mismatch! Refused connection for security.", L"无线对端身份签名不一致，已拒绝连接。请重新执行 USB 配对。"); break;
            case R::tunnelFailed:
            case R::rsdFailed: msg = tx(L"CoreDevice tunnel/RSD failed. Unlock iPhone and retry.", L"建立 CoreDevice 加密隧道或 RSD 握手失败，请解锁手机后重试。"); break;
            case R::alreadyInstalled:
                msg = tx(L"Developer services (DDI) already mounted! Proceeding to Step 4.", L"手机已挂载开发者服务（DDI）！可直接进入步骤 4 完成无线验证。");
                adv = 3;
                break;
            case R::hashMismatch: msg = tx(L"Downloaded file SHA-256 mismatch! Installation aborted.", L"下载的镜像 SHA-256 校验失败，已安全中止安装。"); break;
            case R::downloadRequired:
            case R::downloadFailed: msg = tx(L"Download failed across all mirrors. Check network connectivity.", L"镜像下载失败，请检查网络连接后重试。"); break;
            case R::tssNetworkFailed: msg = tx(L"Could not reach Apple TSS server (gs.apple.com).", L"无法连接 Apple 签名服务器（gs.apple.com），请检查网络或代理设置。"); break;
            case R::tssRejected: msg = tx(L"Apple TSS rejected personalization request for this device.", L"Apple 签名服务器拒绝签发此设备的个性化票据。"); break;
            case R::cryptexdUnavailable: msg = tx(L"Device did not expose cryptexd. Ensure iOS 17.4+ and unlock screen.", L"未发现手机上的 cryptexd 服务。请确保系统为 iOS 17.4+ 并解锁屏幕。"); break;
            case R::badManifest:
            case R::installFailed: msg = tx(L"cryptexd install failed. Unlock iPhone on the same Wi-Fi and retry.", L"向 iPhone 安装开发者镜像失败，请保持手机解锁并在同一 Wi-Fi 下重试。"); break;
            case R::cancelled: msg = tx(L"Cancelled.", L"已取消。"); break;
            case R::installed:
                msg = tx(L"Cryptex1 DDI signed & mounted successfully! Proceeding to Step 4.", L"开发者镜像（DDI）已成功签名并安装到 iPhone！下一步验证无线剪贴板。");
                adv = 3;
                break;
            }
            setAsyncStatus(std::move(msg), adv);
            busy.store(false, std::memory_order_release);
        });
    }

    void runWifiVerifyAsync(HWND h) {
        if (busy.exchange(true)) return;
        SetDlgItemTextW(h, statusText, tx(L"Verifying wireless tunnel & pasteboard service...", L"正在验证无线加密隧道与剪贴板服务…"));
        refreshControls(h);
        if (worker.valid()) { try { worker.get(); } catch (...) {} }
        worker = std::async(std::launch::async, [this] {
            win32::IPhoneDiscoveryDiagnostics diag{};
            const auto r = win32::verifyIPhoneOverWifi(explicitEndpoint, &diag);
            using R = win32::IPhoneWifiVerifyResult;
            std::wstring msg;
            switch (r) {
            case R::missingPairing: msg = tx(L"No pairing record. Complete Step 2 first.", L"找不到配对记录，请先完成步骤 2（USB 配对）。"); break;
            case R::legacyPairingNeedsRepair: msg = tx(L"Legacy pairing record needs repair.", L"检测到旧版配对记录，请先遗忘后重新 USB 配对。"); break;
            case R::noEndpoint: msg = formatNoEndpointDiagnostic(diag, false); break;
            case R::tcpConnectFailed: msg = tx(L"Found iPhone but TCP connection failed (AP isolation / VPN TUN). Try hotspot.", L"发现了 iPhone 但无法建立 TCP 连接（可能开启了 AP 隔离或电脑启用了 VPN TUN）。建议改用热点测试。"); break;
            case R::deviceIdentityMismatch: msg = tx(L"Peer identity mismatch! Connection refused.", L"无线身份校验失败：对端签名与配对记录不一致，已拒绝连接。"); break;
            case R::tunnelFailed: msg = tx(L"TLS-PSK tunnel setup failed.", L"身份通过但 TLS-PSK 加密隧道建立失败，请重试。"); break;
            case R::rsdFailed: msg = tx(L"RSD handshake failed.", L"隧道已通但 RSD 服务发现失败，请重试。"); break;
            case R::ddiRequired: msg = tx(L"DDI missing on phone. Go back to Step 3 and install DDI.", L"检测到手机尚未挂载开发者服务（DDI），请返回步骤 3 安装。"); break;
            case R::pasteboardUnavailable: msg = tx(L"CoreDevice connected, pasteboard service missing. Unlock iPhone and retry.", L"CoreDevice 已验证，但手机未公布剪贴板服务。请解锁 iPhone 后重试。"); break;
            case R::verified:
                if (onSyncActivated) onSyncActivated();
                msg = tx(L"[SUCCESS] Connected wirelessly & background sync enabled! Copy text on your iPhone to test.", L"【完成】无线验证通过，已开启后台 iPhone 无线同步！现在在手机上复制文字即可同步到电脑。");
                break;
            }
            setAsyncStatus(std::move(msg));
            busy.store(false, std::memory_order_release);
        });
    }

    void poll(HWND h) {
        std::wstring text;
        int next = -1;
        bool updated = false;
        {
            std::lock_guard lock(statusMutex);
            if (statusDirty) {
                text = std::move(pendingStatus);
                pendingStatus.clear();
                statusDirty = false;
                updated = true;
            }
            if (pendingAdvanceStep >= 0) {
                next = pendingAdvanceStep;
                pendingAdvanceStep = -1;
            }
        }
        if (updated) SetDlgItemTextW(h, statusText, text.c_str());
        if (next >= 0 && next < 4 && !busy.load(std::memory_order_acquire)) {
            step = next;
        }
        if (updated || next >= 0) refreshControls(h);
    }

    bool initialize(HWND h) {
        SetWindowTextW(h, tx(L"Connect iPhone (CoreDevice Wireless Sync)", L"连接 iPhone（无线剪贴板设置向导）"));
        const UINT realDpi = GetDpiForWindow(h) ? GetDpiForWindow(h) : 96;
        const UINT dpi = dialogChrome::effectiveDpi(h);
        auto px = [&](int v) { return MulDiv(v, int(dpi), 96); };
        font = dialogChrome::font(dpi);
        bg = CreateSolidBrush(dialogChrome::rgb(theme.bg));
        if (!font || !bg) return false;
        dialogChrome::frame(h, dark, high, materialMode);
        const int top = dialogChrome::headerHeight(high);

        HWND owner = GetWindow(h, GW_OWNER);
        MONITORINFO mi{sizeof(mi)};
        if (!GetMonitorInfoW(MonitorFromWindow(owner ? owner : h, MONITOR_DEFAULTTONEAREST), &mi)) return false;
        RECT frame{0, 0, px(580), px(top + 360)};
        if (!AdjustWindowRectExForDpi(&frame, DWORD(GetWindowLongPtrW(h, GWL_STYLE)), FALSE,
                                      DWORD(GetWindowLongPtrW(h, GWL_EXSTYLE)), realDpi)) {
            return false;
        }
        const int w = frame.right - frame.left;
        const int height = frame.bottom - frame.top;
        const auto area = mi.rcWork;
        SetWindowPos(h, nullptr, (area.left + area.right - w) / 2, (area.top + area.bottom - height) / 2,
                     w, height, SWP_NOZORDER | SWP_NOACTIVATE);

        bool valid = true;
        auto make = [&](int id, const wchar_t* text, int x, int y, int width, int hgt, bool button = false) {
            DWORD style = button ? (WS_TABSTOP | BS_OWNERDRAW) : (SS_LEFT | SS_NOPREFIX);
            HWND child = CreateWindowExW(
                0, button ? L"BUTTON" : L"STATIC", text, WS_CHILD | WS_VISIBLE | style,
                px(x), px(top + y), px(width), px(hgt), h, reinterpret_cast<HMENU>(INT_PTR(id)),
                GetModuleHandleW(nullptr), nullptr);
            if (!child) valid = false;
            else SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        };

        make(tab1, tx(L"1. Environment", L"1. 环境检查"), 16, 8, 132, 30, true);
        make(tab2, tx(L"2. USB Pair", L"2. USB 配对"), 154, 8, 132, 30, true);
        make(tab3, tx(L"3. Developer DDI", L"3. 开发者服务"), 292, 8, 132, 30, true);
        make(tab4, tx(L"4. Wireless", L"4. 无线验证"), 430, 8, 134, 30, true);

        make(guideText, L"", 18, 48, 544, 108, false);
        make(statusText, L"", 18, 162, 544, 102, false);

        // Action buttons sized by every label they can show across all
        // steps, in both languages; wizard tabs above stay an equal
        // segmented row (design intent).
        const int primaryW = dialogChrome::buttonWidthDip(
            {L"Re-check", L"Pair via USB", L"Prepare & Install DDI", L"Verify Wireless & Enable",
             L"\u91cd\u65b0\u68c0\u6d4b", L"\u901a\u8fc7 USB \u914d\u5bf9",
             L"\u51c6\u5907\u5e76\u5b89\u88c5\u5f00\u53d1\u8005\u670d\u52a1",
             L"\u9a8c\u8bc1\u65e0\u7ebf\u8fde\u63a5\u5e76\u542f\u7528"}, 174);
        const int secondaryW = dialogChrome::buttonWidthDip(
            {L"Install Apple Devices", L"Probe USB",
             L"\u5b89\u88c5 Apple \u7ec4\u4ef6", L"USB \u8bca\u65ad"}, 174);
        const int tertiaryW = dialogChrome::buttonWidthDip(
            {L"Start AMDS (Admin)", L"\u542f\u52a8\u670d\u52a1\uff08\u7ba1\u7406\u5458\uff09"}, 180);
        make(btnPrimary, L"", 18, 274, primaryW, 32, true);
        make(btnSecondary, L"", 18 + primaryW + 8, 274, secondaryW, 32, true);
        make(btnTertiary, L"", 18 + primaryW + 8 + secondaryW + 8, 274, tertiaryW, 32, true);

        const int nextW = dialogChrome::buttonWidthDip(
            {L"Next: Pair ->", L"Next: DDI ->", L"Next: Wireless ->",
             L"\u4e0b\u4e00\u6b65\uff1a\u914d\u5bf9 \u2192",
             L"\u4e0b\u4e00\u6b65\uff1a\u5f00\u53d1\u8005\u670d\u52a1 \u2192",
             L"\u4e0b\u4e00\u6b65\uff1a\u65e0\u7ebf\u9a8c\u8bc1 \u2192"}, 152);
        const int closeW = dialogChrome::buttonWidthDip({L"Close", L"\u5b8c\u6210 / \u5173\u95ed"}, 112);
        make(btnNext, L"", 562 - closeW - 8 - nextW, 316, nextW, 32, true);
        make(IDCANCEL, tx(L"Close", L"\u5b8c\u6210 / \u5173\u95ed"), 562 - closeW, 316, closeW, 32, true);

        if (!valid || !dialogChrome::header(h, theme, high)) return false;
        dialogChrome::styleButtons(h);
        dialogChrome::styleLabels(h, theme, high);
        refreshControls(h);
        if (!SetTimer(h, 1, 300, nullptr)) return false;
        SendMessageW(h, DM_SETDEFID, IDCANCEL, 0);
        runEnvProbeAsync(h);
        return true;
    }

    static INT_PTR CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) noexcept {
        try {
            auto* self = reinterpret_cast<IPhoneSetupDialog*>(GetWindowLongPtrW(h, DWLP_USER));
            if (msg == WM_INITDIALOG) {
                self = reinterpret_cast<IPhoneSetupDialog*>(lp);
                SetWindowLongPtrW(h, DWLP_USER, lp);
                if (!self->initialize(h)) EndDialog(h, -2);
                return FALSE;
            }
            if (!self) return FALSE;
            switch (msg) {
            case WM_CLOSE:
                self->cancel.store(true, std::memory_order_release);
                EndDialog(h, IDCANCEL);
                return TRUE;
            case WM_DESTROY:
                KillTimer(h, 1);
                self->cancel.store(true, std::memory_order_release);
                if (self->worker.valid()) { try { self->worker.wait(); } catch (...) {} }
                break;
            case WM_TIMER:
                if (wp == 1) { self->poll(h); return TRUE; }
                break;
            case WM_DWMCOMPOSITIONCHANGED:
            case WM_SETTINGCHANGE:
            case WM_THEMECHANGED:
                dialogChrome::refresh(h, self->dark, self->high, self->materialMode);
                return FALSE;
            case WM_ERASEBKGND:
                if (dialogChrome::erase(h, reinterpret_cast<HDC>(wp))) return TRUE;
                break;
            case WM_CTLCOLORDLG:
                return reinterpret_cast<INT_PTR>(dialogChrome::background(h, self->bg));
            case WM_CTLCOLORSTATIC: {
                HDC dc = reinterpret_cast<HDC>(wp);
                SetTextColor(dc, dialogChrome::rgb(self->theme.foreground));
                SetBkColor(dc, dialogChrome::rgb(self->theme.bg));
                return reinterpret_cast<INT_PTR>(
                    dialogChrome::labelBackground(h, reinterpret_cast<HWND>(lp), dc, self->bg));
            }
            case WM_DRAWITEM: {
                auto* d = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
                if (d) {
                    const bool activeTab = (d->CtlID >= UINT(tab1) && d->CtlID <= UINT(tab4) &&
                                            d->CtlID == UINT(tab1 + self->step));
                    if (dialogChrome::button(d, self->font, self->theme, activeTab, self->high)) return TRUE;
                }
                break;
            }
            case WM_COMMAND: {
                const auto id = LOWORD(wp);
                if (id == IDCANCEL) {
                    self->cancel.store(true, std::memory_order_release);
                    EndDialog(h, IDCANCEL);
                    return TRUE;
                }
                const auto child = GetDlgItem(h, id);
                if (self->busy.load(std::memory_order_acquire) || !child || !IsWindowEnabled(h) ||
                    HIWORD(wp) != BN_CLICKED || !IsWindowEnabled(child) || child != reinterpret_cast<HWND>(lp)) {
                    return FALSE;
                }
                if (id >= tab1 && id <= tab4) {
                    self->step = id - tab1;
                    self->refreshControls(h);
                    if (self->step == 0) self->runEnvProbeAsync(h);
                    return TRUE;
                }
                if (id == btnNext && self->step < 3) {
                    ++self->step;
                    self->refreshControls(h);
                    return TRUE;
                }
                if (self->step == 0) {
                    if (id == btnPrimary) self->runEnvProbeAsync(h);
                    else if (id == btnSecondary) {
                        ShellExecuteW(h, L"open", L"ms-windows-store://pdp/?ProductId=9NP83LWLPZ9K", nullptr, nullptr, SW_SHOWNORMAL);
                    } else if (id == btnTertiary) {
                        ShellExecuteW(h, L"runas", L"sc.exe", L"start \"Apple Mobile Device Service\"", nullptr, SW_HIDE);
                    }
                    return TRUE;
                }
                if (self->step == 1) {
                    if (id == btnPrimary) self->runUsbAsync(h, true);
                    else if (id == btnSecondary) self->runUsbAsync(h, false);
                    return TRUE;
                }
                if (self->step == 2) {
                    if (id == btnPrimary) self->runDdiInstallAsync(h);
                    return TRUE;
                }
                if (self->step == 3) {
                    if (id == btnPrimary) self->runWifiVerifyAsync(h);
                    return TRUE;
                }
                break;
            }
            }
            return FALSE;
        } catch (...) {
            EndDialog(h, -2);
            return TRUE;
        }
    }

    INT_PTR show(HWND owner) {
        struct alignas(4) Template { DLGTEMPLATE header; WORD menu = 0, cls = 0, title = 0; } t{};
        t.header.style = WS_POPUP | WS_SYSMENU | DS_CENTER | (high ? WS_CAPTION | DS_MODALFRAME : 0);
        t.header.dwExtendedStyle = high ? WS_EX_DLGMODALFRAME : 0;
        t.header.cx = 290;
        t.header.cy = 180;
        return DialogBoxIndirectParamW(
            GetModuleHandleW(nullptr), &t.header, owner, proc, reinterpret_cast<LPARAM>(this));
    }
};

} // namespace dk
