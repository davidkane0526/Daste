// Native Win32/D2D iPhone wireless sync settings page. Runs strictly on panel owner thread.
#include <winsock2.h>
#include <windows.h>
#include "../EmbeddedPanelApi.h"
#include "../PanelHostServices.h"
#include "../../Services/AutoCapturePolicy.h"
#include "../../Services/CaptureSourcePolicy.h"
#include "../../Services/WindowsIPhoneClipboard.h"
#include "../../Services/WindowsIPhoneProbe.h"
#include "../../Sync/AppleCryptexDdi.h"
#include "../../Sync/AppleRemotePairing.h"
#include "../../UI/Renderer/IPhoneSetupDialog.h"
#include "../../UI/Renderer/NameDialog.h"
#include "../../UI/Renderer/PopupMaterialPolicy.h"
#include "IPhoneSettings.h"
#include <algorithm>
#include <cstring>
#include <string>

namespace dk_native {
extern bool busy, darkAppearance, highContrast, materialPreference;
extern int language, materialMode;
extern dk::PanelTheme palette;
const wchar_t* tr(const wchar_t* s);
int prompt(HWND hwnd, const wchar_t* message, const wchar_t* title, UINT flags);
UINT styledMenu(HWND hwnd, HMENU menu, UINT flags, int x, int y, int reserved, HWND owner, void* unused);
} // namespace dk_native

namespace dk_native {
namespace {

const wchar_t* tx(const wchar_t* en, const wchar_t* zh) noexcept {
    return language ? zh : en;
}

std::wstring safeAsciiToWide(std::string_view s) {
    std::wstring out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 0x20 && c < 0x7F) out.push_back(static_cast<wchar_t>(c));
    }
    return out;
}

std::wstring phaseLabel(const dk::win32::IPhoneSyncSnapshot& snap) {
    using P = dk::win32::IPhoneSyncPhase;
    switch (snap.phase) {
    case P::stopped: return tx(L"Off", L"已关闭");
    case P::notPaired: return tx(L"Not paired", L"尚未配对");
    case P::legacyPairingNeedsRepair: return tx(L"Legacy pairing needs repair", L"旧版配对需修复");
    case P::identityMismatch: return tx(L"Identity mismatch (stopped)", L"身份校验失败（已停止）");
    case P::ddiMissing: return tx(L"DDI required (unlock & prepare)", L"需准备开发者服务（DDI）");
    case P::pasteboardUnavailable: return tx(L"Unlock iPhone to allow sync", L"请解锁 iPhone 后重试");
    case P::discovering: return tx(L"Discovering on Wi-Fi...", L"正在局域网发现…");
    case P::connecting: return tx(L"Connecting...", L"正在连接…");
    case P::connected: {
        std::wstring s = tx(L"Connected (Wi-Fi)", L"已连接（无线）");
        const auto name = safeAsciiToWide(snap.deviceName);
        if (!name.empty()) s += L" · " + name;
        return s;
    }
    case P::endpointUnreachable: return tx(L"Found iPhone, cannot connect (check isolation/VPN)", L"发现手机但连不上（检查隔离/VPN）");
    case P::phoneAway: return tx(L"iPhone not found on Wi-Fi", L"当前 Wi-Fi 未发现手机");
    case P::backoff: return tx(L"Reconnecting...", L"正在重连…");
    }
    return tx(L"Off", L"已关闭");
}

bool writeSanitizedDiagClipboard(HWND owner, const std::wstring& text) noexcept {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    const UINT ignore = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
    if (ignore) {
        if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD))) {
            if (void* p = GlobalLock(g)) {
                *static_cast<DWORD*>(p) = 1;
                GlobalUnlock(g);
                if (!SetClipboardData(ignore, g)) GlobalFree(g);
            } else {
                GlobalFree(g);
            }
        }
    }
    bool ok = false;
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* dst = GlobalLock(mem)) {
            std::memcpy(dst, text.data(), text.size() * sizeof(wchar_t));
            static_cast<wchar_t*>(dst)[text.size()] = L'\0';
            GlobalUnlock(mem);
            if (SetClipboardData(CF_UNICODETEXT, mem)) ok = true;
            else GlobalFree(mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
    return ok;
}

void launchWizard(HWND hwnd, int initialStep) {
    auto* host = dk::panel::boundHost;
    if (!host || !host->allowsPersistentNativeSync()) return;
    dk::IPhoneSetupDialog dlg;
    dlg.zh = language != 0;
    dlg.dark = darkAppearance;
    dlg.high = highContrast;
    dlg.materialMode = dk::popupMaterialMode(materialPreference, materialMode);
    dlg.theme = palette;
    dlg.step = initialStep;
    const auto epW = dk::panel::PanelProfile::GetProfileString(L"DasteIPhoneSyncEndpoint", L"");
    for (wchar_t ch : epW) {
        if (ch > 32 && ch <= 126) dlg.explicitEndpoint.push_back(static_cast<char>(ch));
    }
    dlg.onDdiConsent = [](bool granted) {
        if (granted) {
            dk::panel::PanelProfile::SetProfileLong(L"DasteIPhoneDdiAutoInstall", 1);
            if (dk::panel::boundHost) dk::panel::boundHost->applyIPhoneSyncSettings();
        }
    };
    dlg.onSyncActivated = []() {
        if (dk::panel::boundHost) {
            dk::panel::boundHost->setIPhoneSyncEnabled(true);
            dk::panel::boundHost->applyIPhoneSyncSettings();
        }
    };
    busy = true;
    dlg.show(hwnd);
    busy = false;
}

} // namespace

bool iphoneSyncReadOnly(int i) {
    if (!dk::panel::boundHost || !dk::panel::boundHost->allowsPersistentNativeSync()) return true;
    (void)i;
    return false;
}

bool iphoneSyncToggle(int i, bool& on) {
    auto* host = dk::panel::boundHost;
    const bool standalone = host && host->allowsPersistentNativeSync();
    switch (i) {
    case 0:
        on = standalone && host->iphoneSyncEnabled();
        return true;
    case 2:
        on = standalone ? (dk::panel::PanelProfile::GetProfileLong(L"DasteIPhoneSyncSend", 1) != 0) : true;
        return true;
    case 3:
        on = standalone ? (dk::panel::PanelProfile::GetProfileLong(L"DasteIPhoneSyncReceive", 1) != 0) : true;
        return true;
    case 4:
        on = standalone ? host->iphoneIncludePrivacy() : true;
        return true;
    default:
        return false;
    }
}

std::wstring iphoneSettingValue(int i) {
    auto* host = dk::panel::boundHost;
    if (!host || !host->allowsPersistentNativeSync()) {
        return tx(L"Standalone profile only", L"仅独立完整配置可用");
    }
    auto* svc = host->iphoneSync();
    const auto snap = svc ? svc->snapshot() : dk::win32::IPhoneSyncSnapshot{};
    const auto env = dk::win32::probeIPhoneEnvironment();

    switch (i) {
    case 0:
        return host->iphoneSyncEnabled() ? phaseLabel(snap) : std::wstring(tx(L"Off", L"已关闭"));
    case 1:
        if (env.pairingStatus == dk::sync::apple::PairingLoadStatus::ok) {
            const auto name = safeAsciiToWide(env.deviceName);
            return name.empty() ? std::wstring(tx(L"Paired (open wizard)", L"已配对 · 打开向导"))
                                : (std::wstring(tx(L"Paired · ", L"已配对 · ")) + name);
        }
        if (env.pairingStatus == dk::sync::apple::PairingLoadStatus::legacyMissingDeviceKey) {
            return tx(L"Legacy pairing needs repair", L"旧版配对需修复");
        }
        return tx(L"Not paired (open wizard)", L"未配对 · 打开向导");
    case 2:
        return dk::panel::PanelProfile::GetProfileLong(L"DasteIPhoneSyncSend", 1) != 0
                   ? tr(L"On")
                   : tr(L"Off");
    case 3:
        return dk::panel::PanelProfile::GetProfileLong(L"DasteIPhoneSyncReceive", 1) != 0
                   ? tr(L"On")
                   : tr(L"Off");
    case 4:
        return host->iphoneIncludePrivacy()
                   ? tx(L"On (sync password/private text to iPhone)", L"开启（同步密码与隐私文本到手机）")
                   : std::wstring(tr(L"Off"));
    case 5: {
        const auto allowed = dk::panel::PanelProfile::GetProfileString(L"DasteIPhoneSyncAllowedApps", L"*");
        const auto ep = dk::panel::PanelProfile::GetProfileString(L"DasteIPhoneSyncEndpoint", L"");
        std::wstring summary = (allowed == L"*") ? std::wstring(tx(L"All apps", L"全部应用")) : allowed;
        if (!ep.empty()) summary += L" · " + ep;
        return summary;
    }
    case 6: {
        const bool autoDdi = dk::panel::PanelProfile::GetProfileLong(L"DasteIPhoneDdiAutoInstall", 0) != 0;
        if (snap.phase == dk::win32::IPhoneSyncPhase::ddiMissing) {
            return tx(L"DDI missing (click to install)", L"缺少 DDI · 点击安装");
        }
        return autoDdi ? tx(L"Auto-restore DDI · Diagnostics", L"自动恢复 DDI · 诊断")
                       : tx(L"Reconnect · DDI · Diagnostics", L"重连 · DDI · 诊断");
    }
    case 7:
        return tx(L"Device sync", L"设备同步");
    }
    return {};
}

void iphoneSetting(HWND hwnd, int choice) {
    auto* host = dk::panel::boundHost;
    if (!host || !host->allowsPersistentNativeSync()) return;
    auto* svc = host->iphoneSync();

    if (choice == 0) {
        const bool enable = !host->iphoneSyncEnabled();
        if (enable) {
            const auto env = dk::win32::probeIPhoneEnvironment();
            if (env.pairingStatus != dk::sync::apple::PairingLoadStatus::ok) {
                if (prompt(hwnd,
                           tx(L"No valid iPhone pairing record found. Open the setup wizard to pair via USB first?",
                              L"尚未完成 iPhone 配对。是否立即打开四步设置向导？"),
                           L"Daste", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    launchWizard(hwnd, 0);
                }
                return;
            }
        }
        if (!host->setIPhoneSyncEnabled(enable)) {
            prompt(hwnd, tx(L"Could not start iPhone sync. Check pairing record and settings.",
                            L"无法启动 iPhone 同步，请检查配对记录和设置。"),
                   L"Daste", MB_OK | MB_ICONWARNING);
        }
        return;
    }

    if (choice == 1) {
        launchWizard(hwnd, 0);
        return;
    }

    if (choice == 2) {
        const bool cur = dk::panel::PanelProfile::GetProfileLong(L"DasteIPhoneSyncSend", 1) != 0;
        dk::panel::PanelProfile::SetProfileLong(L"DasteIPhoneSyncSend", cur ? 0 : 1);
        host->applyIPhoneSyncSettings();
        return;
    }

    if (choice == 3) {
        const bool cur = dk::panel::PanelProfile::GetProfileLong(L"DasteIPhoneSyncReceive", 1) != 0;
        dk::panel::PanelProfile::SetProfileLong(L"DasteIPhoneSyncReceive", cur ? 0 : 1);
        host->applyIPhoneSyncSettings();
        return;
    }

    if (choice == 4) {
        host->setIPhoneIncludePrivacy(!host->iphoneIncludePrivacy());
        return;
    }

    if (choice == 5) {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        AppendMenuW(menu, MF_STRING, 7410, tx(L"Allowed source apps (default *)...", L"允许同步到手机的来源应用（默认 *）…"));
        AppendMenuW(menu, MF_STRING, 7411, tx(L"Excluded source apps...", L"排除同步到手机的应用黑名单…"));
        AppendMenuW(menu, MF_STRING, 7412, tx(L"Optional manual iPhone IP:port...", L"手动指定 iPhone 地址（留空自动发现）…"));
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 7413, tx(L"Reset rules to defaults (* / auto)", L"恢复默认（全部应用 / 自动发现）"));
        RECT r{};
        GetWindowRect(hwnd, &r);
        busy = true;
        const UINT id = styledMenu(hwnd, menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                   r.left + 24, r.top + 180, 0, hwnd, nullptr);
        busy = false;
        DestroyMenu(menu);

        const int mat = dk::popupMaterialMode(materialPreference, materialMode);
        if (id == 7410) {
            const auto cur = dk::panel::PanelProfile::GetProfileString(L"DasteIPhoneSyncAllowedApps", L"*");
            dk::NameDialog d{tx(L"Allowed apps", L"允许同步的应用"),
                             tx(L"Source apps synced to iPhone", L"允许同步到 iPhone 的来源应用"),
                             tx(L"Use * for all apps, or semicolon-separated names like notepad.exe;code.exe.",
                                L"填写 * 表示全部普通应用，或用分号分隔进程名（例如 notepad.exe;code.exe）。"),
                             tr(L"Apply"), tr(L"Cancel"), cur, palette, darkAppearance, highContrast, mat};
            d.maxLength = 512;
            busy = true;
            const bool ok = d.run(hwnd);
            busy = false;
            if (!ok) return;
            const auto excl = dk::panel::PanelProfile::GetProfileString(L"DasteIPhoneSyncExcludedApps", L"");
            const auto pol = dk::sync::windowsStandaloneCapturePolicy({d.value, excl, false});
            if (!dk::sync::localPolicyHasSources(pol)) {
                prompt(hwnd, tx(L"Invalid allowlist pattern.", L"允许列表格式无效。"), L"Daste", MB_OK | MB_ICONWARNING);
                return;
            }
            dk::panel::PanelProfile::SetProfileString(L"DasteIPhoneSyncAllowedApps", d.value);
            host->applyIPhoneSyncSettings();
        } else if (id == 7411) {
            const auto cur = dk::panel::PanelProfile::GetProfileString(L"DasteIPhoneSyncExcludedApps", L"");
            dk::NameDialog d{tx(L"Excluded apps", L"排除同步的应用"),
                             tx(L"Apps blocked from iPhone sync", L"禁止同步到 iPhone 的应用黑名单"),
                             tx(L"Semicolon-separated executable names (can stay empty).",
                                L"用分号分隔进程名（可留空）。"),
                             tr(L"Apply"), tr(L"Cancel"), cur, palette, darkAppearance, highContrast, mat};
            d.maxLength = 512;
            d.allowEmpty = true;
            busy = true;
            const bool ok = d.run(hwnd);
            busy = false;
            if (!ok) return;
            const auto allow = dk::panel::PanelProfile::GetProfileString(L"DasteIPhoneSyncAllowedApps", L"*");
            const auto pol = dk::sync::windowsStandaloneCapturePolicy({allow, d.value, false});
            if (!dk::sync::capturePolicyValid(pol)) {
                prompt(hwnd, tx(L"Invalid exclusion pattern.", L"黑名单格式无效。"), L"Daste", MB_OK | MB_ICONWARNING);
                return;
            }
            dk::panel::PanelProfile::SetProfileString(L"DasteIPhoneSyncExcludedApps", d.value);
            host->applyIPhoneSyncSettings();
        } else if (id == 7412) {
            const auto cur = dk::panel::PanelProfile::GetProfileString(L"DasteIPhoneSyncEndpoint", L"");
            dk::NameDialog d{tx(L"Manual iPhone address", L"手动指定 iPhone 地址"),
                             tx(L"IPv4 / IPv6[:port] (blank = auto mDNS)", L"IPv4 或 IPv6[:端口]（留空自动发现）"),
                             tx(L"Usually leave blank. Only set if mDNS is blocked on your network.",
                                L"通常建议留空自动发现，仅在局域网屏蔽 mDNS 时手动填写。"),
                             tr(L"Apply"), tr(L"Cancel"), cur, palette, darkAppearance, highContrast, mat};
            d.maxLength = 128;
            d.allowEmpty = true;
            busy = true;
            const bool ok = d.run(hwnd);
            busy = false;
            if (!ok) return;
            std::string epAscii;
            for (wchar_t ch : d.value) {
                if (ch <= 32 || ch > 126) {
                    prompt(hwnd, tx(L"Endpoint contains invalid characters.", L"地址包含无效字符。"), L"Daste", MB_OK | MB_ICONWARNING);
                    return;
                }
                epAscii.push_back(static_cast<char>(ch));
            }
            if (!epAscii.empty() && !dk::win32::parseIPhoneEndpoint(epAscii, 49152)) {
                prompt(hwnd, tx(L"Invalid IPv4 or IPv6 endpoint format.", L"地址格式无效，请提供 IPv4 或 [IPv6]:port。"), L"Daste", MB_OK | MB_ICONWARNING);
                return;
            }
            dk::panel::PanelProfile::SetProfileString(L"DasteIPhoneSyncEndpoint", d.value);
            if (host->iphoneSyncEnabled()) {
                host->setIPhoneSyncEnabled(false);
                host->setIPhoneSyncEnabled(true);
            }
        } else if (id == 7413) {
            dk::panel::PanelProfile::SetProfileString(L"DasteIPhoneSyncAllowedApps", L"*");
            dk::panel::PanelProfile::SetProfileString(L"DasteIPhoneSyncExcludedApps", L"");
            dk::panel::PanelProfile::SetProfileString(L"DasteIPhoneSyncEndpoint", L"");
            host->applyIPhoneSyncSettings();
        }
        return;
    }

    if (choice == 6) {
        const bool autoDdi = dk::panel::PanelProfile::GetProfileLong(L"DasteIPhoneDdiAutoInstall", 0) != 0;
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        AppendMenuW(menu, MF_STRING, 7420, tx(L"Reconnect iPhone now", L"立即重连 iPhone"));
        AppendMenuW(menu, MF_STRING, 7421, tx(L"Prepare / install Developer Disk Image (DDI)...", L"准备并安装 iOS 开发者服务（DDI）…"));
        AppendMenuW(menu, MF_STRING | (autoDdi ? MF_CHECKED : 0), 7422,
                    tx(L"Auto-restore DDI after iPhone reboot", L"手机重启后自动下载/签名恢复 DDI"));
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 7430, tx(L"Copy sanitized diagnostics", L"复制脱敏诊断信息"));
        AppendMenuW(menu, MF_STRING, 7431, tx(L"Forget paired iPhone...", L"遗忘此 iPhone 配对记录…"));
        RECT r{};
        GetWindowRect(hwnd, &r);
        busy = true;
        const UINT id = styledMenu(hwnd, menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                   r.left + 24, r.top + 180, 0, hwnd, nullptr);
        busy = false;
        DestroyMenu(menu);

        if (id == 7420) {
            if (svc) svc->requestReconnectNow();
        } else if (id == 7421) {
            launchWizard(hwnd, 2);
        } else if (id == 7422) {
            if (!autoDdi) {
                const bool cached = dk::sync::apple::isCryptexDdiCacheValid(dk::sync::apple::defaultCryptexDdiCacheDir());
                if (!cached &&
                    prompt(hwnd,
                           tx(L"Enabling auto-restore will download fixed DDI files from GitHub (SHA-256 verified) and contact Apple TSS (gs.apple.com) when your iPhone reboots.\n\nAllow?",
                              L"开启自动恢复将在检测到手机重启卸载 DDI 时，自动从 GitHub 下载（经固定 SHA-256 校验）并连接 Apple TSS（gs.apple.com）重新签名挂载。\n\n是否允许？"),
                           L"Daste", MB_YESNO | MB_ICONQUESTION) != IDYES) {
                    return;
                }
            }
            dk::panel::PanelProfile::SetProfileLong(L"DasteIPhoneDdiAutoInstall", autoDdi ? 0 : 1);
            host->applyIPhoneSyncSettings();
        } else if (id == 7430) {
            const auto env = dk::win32::probeIPhoneEnvironment();
            const auto snap = svc ? svc->snapshot() : dk::win32::IPhoneSyncSnapshot{};
            std::wstring report = L"Daste iPhone CoreDevice Diagnostics (sanitized)\r\n";
            report += L"enabled=" + std::wstring(host->iphoneSyncEnabled() ? L"1" : L"0") +
                      L" send=" + std::wstring(snap.sendEnabled ? L"1" : L"0") +
                      L" receive=" + std::wstring(snap.receiveEnabled ? L"1" : L"0") +
                      L" includePrivacy=" + std::wstring(host->iphoneIncludePrivacy() ? L"1" : L"0") + L"\r\n";
            report += L"phase=" + phaseLabel(snap) +
                      L" stage=" + safeAsciiToWide(snap.lastFailureStage) +
                      L" err=" + std::to_wstring(snap.lastErrorCode) +
                      L" miss=" + std::to_wstring(snap.consecutiveMissCount) +
                      L" pushed=" + std::to_wstring(snap.pushedCount) +
                      L" pulled=" + std::to_wstring(snap.pulledCount) + L"\r\n";
            report += L"env: usbStack=native"
                      L" amds=" + std::wstring(env.amdsServiceRunning ? L"1" : L"0") +
                      L" port27015=" + std::wstring(env.usbmuxdPortListening ? L"1" : L"0") +
                      L" pairing=" + std::to_wstring(static_cast<int>(env.pairingStatus)) +
                      L" ddiCached=" + std::wstring(dk::sync::apple::isCryptexDdiCacheValid(dk::sync::apple::defaultCryptexDdiCacheDir()) ? L"1" : L"0") + L"\r\n";
            for (const auto& ev : snap.recentDiagnostics) {
                report += safeAsciiToWide(ev) + L"\r\n";
            }
            if (writeSanitizedDiagClipboard(hwnd, report)) {
                prompt(hwnd, tx(L"Sanitized diagnostics copied to clipboard (no keys or clip text included).",
                                L"已复制脱敏诊断信息到剪贴板（不含密钥、设备标识或剪贴板正文）。"),
                       L"Daste", MB_OK | MB_ICONINFORMATION);
            }
        } else if (id == 7431) {
            if (prompt(hwnd, tx(L"Forget the paired iPhone record? You will need a USB cable to pair again.",
                                L"确定要移除已配对的 iPhone 记录吗？之后需要用数据线重新配对。"),
                       L"Daste", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES) {
                host->setIPhoneSyncEnabled(false);
                if (!dk::win32::forgetIPhonePairing()) {
                    prompt(hwnd, tx(L"Could not remove pairing record.", L"无法移除配对记录。"), L"Daste", MB_OK | MB_ICONWARNING);
                }
            }
        }
        return;
    }

    if (choice == 7) {
        goSettingsPage(hwnd, syncPage);
        return;
    }
}

} // namespace dk_native

namespace dk_native {
bool iphoneCanSendFile() noexcept {
    try {
        auto* sync = dk::panel::services().iphoneSync();
        return sync && sync->running() && sync->snapshot().phase == dk::win32::IPhoneSyncPhase::connected;
    } catch (...) {
        return false;
    }
}

bool iphoneSendFile(const std::wstring& path) noexcept {
    auto* sync = dk::panel::services().iphoneSync();
    return sync && sync->sendFile(path);
}
} // namespace dk_native
