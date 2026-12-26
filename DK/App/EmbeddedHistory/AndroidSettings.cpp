// Settings page for clipboard sync with an Android phone. Runs on the panel owner thread.
#include <winsock2.h>
#include <windows.h>
#include "../EmbeddedPanelApi.h"
#include "../PanelHostServices.h"
#include "../../Services/AutoCapturePolicy.h"
#include "../../Services/CaptureSourcePolicy.h"
#include "../../Services/WindowsAndroidClipboard.h"
#include "../../UI/Renderer/AndroidSetupDialog.h"
#include "../../UI/Renderer/NameDialog.h"
#include "../../UI/Renderer/PopupMaterialPolicy.h"
#include "AndroidSettings.h"
#include "IPhoneSettings.h"
#include <string>

namespace dk_native {
extern bool busy, darkAppearance, highContrast, materialPreference;
extern int language, materialMode;
extern dk::PanelTheme palette;
const wchar_t* tr(const wchar_t* s);
int prompt(HWND hwnd, const wchar_t* message, const wchar_t* title, UINT flags);
UINT styledMenu(HWND hwnd, HMENU menu, UINT flags, int x, int y, int reserved, HWND owner, void* unused);

namespace {
using Profile = dk::panel::PanelProfile;
constexpr const wchar_t* kSend = L"DasteAndroidSyncSend";
constexpr const wchar_t* kReceive = L"DasteAndroidSyncReceive";
constexpr const wchar_t* kAllowed = L"DasteAndroidSyncAllowedApps";
constexpr const wchar_t* kExcluded = L"DasteAndroidSyncExcludedApps";
constexpr const wchar_t* kAddress = L"DasteAndroidSyncEndpoint";

const wchar_t* tx(const wchar_t* en, const wchar_t* zh) noexcept { return language ? zh : en; }

std::wstring wideAscii(std::string_view text) {
    std::wstring out;
    for (unsigned char c : text) if (c >= 32 && c < 127) out.push_back(static_cast<wchar_t>(c));
    return out;
}

dk::panel::IPanelHostServices* host() {
    auto* h = dk::panel::boundHost;
    return h && h->allowsPersistentNativeSync() && h->androidSync() ? h : nullptr;
}

std::wstring phaseText(const dk::win32::AndroidSyncSnapshot& now) {
    using P = dk::win32::AndroidSyncPhase;
    switch (now.phase) {
    case P::stopped: return tx(L"Off", L"已关闭");
    case P::notPaired: return tx(L"Not connected yet", L"还没连接手机");
    case P::searching: return tx(L"Looking for the phone…", L"正在查找手机…");
    case P::connecting: return tx(L"Connecting…", L"正在连接…");
    case P::connected: {
        std::wstring out = tx(L"Connected", L"已连接");
        if (const auto name = wideAscii(now.deviceName); !name.empty()) out += L" · " + name;
        return out;
    }
    case P::phoneAway: return tx(L"Not found: check Wi-Fi and Wireless debugging", L"没找到手机，请检查 Wi-Fi 和无线调试");
    case P::unreachable: return tx(L"Found, but the network blocks it", L"找到手机但连不上，网络可能隔离了设备");
    case P::pairAgain: return tx(L"The phone forgot this PC: connect it again", L"手机已取消配对，请重新连接");
    case P::wrongPhone: return tx(L"Not the paired phone, stopped", L"不是配对过的手机，已停止");
    case P::helperFailed: return tx(L"Connected, but the clipboard helper did not start", L"已连上手机，但剪贴板小程序没能启动");
    case P::refused: return tx(L"Wireless debugging is off on the phone", L"手机的无线调试没打开，请重新打开");
    }
    return {};
}

UINT menuAt(HWND hwnd, HMENU menu) {
    RECT r{};
    GetWindowRect(hwnd, &r);
    busy = true;
    const UINT id = styledMenu(hwnd, menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, r.left + 24, r.top + 180, 0, hwnd, nullptr);
    busy = false;
    DestroyMenu(menu);
    return id;
}

bool ask(HWND hwnd, const wchar_t* title, const wchar_t* label, const wchar_t* hint, const wchar_t* key, const wchar_t* fallback,
         unsigned limit, bool allowEmpty, std::wstring& value) {
    dk::NameDialog dialog{title, label, hint, tr(L"Apply"), tr(L"Cancel"), Profile::GetProfileString(key, fallback), palette, darkAppearance,
                          highContrast, dk::popupMaterialMode(materialPreference, materialMode)};
    dialog.maxLength = limit;
    dialog.allowEmpty = allowEmpty;
    busy = true;
    const bool ok = dialog.run(hwnd);
    busy = false;
    value = dialog.value;
    return ok;
}

void connectPhone(HWND hwnd) {
    dk::AndroidSetupDialog dialog;
    dialog.zh = language != 0;
    dialog.dark = darkAppearance;
    dialog.high = highContrast;
    dialog.materialMode = dk::popupMaterialMode(materialPreference, materialMode);
    dialog.theme = palette;
    dialog.onPaired = [] {
        // Also restarts a running connection, which still has the old record.
        if (auto* h = host()) {
            h->setAndroidSyncEnabled(false);
            h->setAndroidSyncEnabled(true);
        }
    };
    busy = true;
    dialog.show(hwnd);
    busy = false;
}

void forgetPhone(HWND hwnd, dk::panel::IPanelHostServices& h) {
    if (prompt(hwnd, tx(L"Disconnect this Android phone? Daste removes its helper from the phone when it is connected now.",
                        L"断开这台安卓手机？如果手机现在连着，Daste 会同时删掉放在手机上的小程序。"),
               L"Daste", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES) return;
    const bool cleaned = h.androidSync()->stopAndForget();
    h.setAndroidSyncEnabled(false);
    prompt(hwnd, cleaned
        ? tx(L"Disconnected, and nothing of Daste is left running on the phone. You can also remove this PC under Wireless debugging > Paired devices, and turn Wireless debugging off.",
             L"已断开，手机上的小程序也删掉了。你还可以在手机的 无线调试 > 已配对的设备 里移除这台电脑，并关掉无线调试。")
        : tx(L"Disconnected on this PC. The phone was not connected, so its helper stays until the phone restarts; it does nothing without this PC.",
             L"这台电脑已断开。手机当时没连着，小程序会留到手机重启为止，没有这台电脑它什么也不会做。"),
        L"Daste", MB_OK | MB_ICONINFORMATION);
}
} // namespace

bool androidSyncReadOnly(int) { return !host(); }

bool androidSyncToggle(int i, bool& on) {
    auto* h = host();
    switch (i) {
    case 0: on = h && h->androidSyncEnabled(); return true;
    case 2: on = !h || Profile::GetProfileLong(kSend, 1) != 0; return true;
    case 3: on = !h || Profile::GetProfileLong(kReceive, 1) != 0; return true;
    case 4: on = !h || h->androidIncludePrivacy(); return true;
    default: return false;
    }
}

std::wstring androidSettingValue(int i) {
    auto* h = host();
    if (!h) return tx(L"Standalone profile only", L"仅独立完整配置可用");
    const auto now = h->androidSync()->snapshot();
    switch (i) {
    case 0: return h->androidSyncEnabled() ? phaseText(now) : std::wstring(tx(L"Off", L"已关闭"));
    case 1: {
        const auto paired = dk::win32::loadAndroidPairing();
        if (!paired) return tx(L"Scan a QR code", L"扫码连接");
        const auto name = wideAscii(paired->deviceName);
        return std::wstring(tx(L"Paired", L"已配对")) + (name.empty() ? L"" : L" · " + name);
    }
    case 2: return tr(Profile::GetProfileLong(kSend, 1) != 0 ? L"On" : L"Off");
    case 3: return tr(Profile::GetProfileLong(kReceive, 1) != 0 ? L"On" : L"Off");
    case 4: return tr(h->androidIncludePrivacy() ? L"On" : L"Off");
    case 5: {
        const auto allowed = Profile::GetProfileString(kAllowed, L"*"), address = Profile::GetProfileString(kAddress, L"");
        std::wstring out = allowed == L"*" ? std::wstring(tx(L"All apps", L"全部应用")) : allowed;
        if (!address.empty()) out += L" · " + address;
        return out;
    }
    case 6: return std::to_wstring(now.sent) + tx(L" sent · ", L" 条发出 · ") + std::to_wstring(now.received) + tx(L" received", L" 条收到");
    case 7: return tx(L"Device sync", L"设备同步");
    }
    return {};
}

void androidSetting(HWND hwnd, int choice) {
    auto* h = host();
    if (choice == 7) { goSettingsPage(hwnd, syncPage); return; }
    if (!h) return;
    switch (choice) {
    case 0: {
        const bool enable = !h->androidSyncEnabled();
        if (enable && !dk::win32::loadAndroidPairing()) { connectPhone(hwnd); return; }
        if (!h->setAndroidSyncEnabled(enable))
            prompt(hwnd, tx(L"Could not start Android sync. Connect the phone again.", L"无法启动安卓同步，请重新连接手机。"), L"Daste", MB_OK | MB_ICONWARNING);
        return;
    }
    case 1: connectPhone(hwnd); return;
    case 2:
    case 3: {
        const auto* key = choice == 2 ? kSend : kReceive;
        Profile::SetProfileLong(key, Profile::GetProfileLong(key, 1) ? 0 : 1);
        h->applyAndroidSyncSettings();
        return;
    }
    case 4: h->setAndroidIncludePrivacy(!h->androidIncludePrivacy()); return;
    case 5: {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        AppendMenuW(menu, MF_STRING, 7440, tx(L"Allowed source apps (default *)...", L"允许同步到手机的来源应用（默认 *）…"));
        AppendMenuW(menu, MF_STRING, 7441, tx(L"Excluded source apps...", L"不同步到手机的来源应用…"));
        AppendMenuW(menu, MF_STRING, 7442, tx(L"Phone address, if it is not found...", L"找不到手机时手动填写地址…"));
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 7443, tx(L"Back to defaults", L"恢复默认"));
        const UINT id = menuAt(hwnd, menu);
        std::wstring value;
        if (id == 7440 || id == 7441) {
            const bool allow = id == 7440;
            if (!ask(hwnd, allow ? tx(L"Allowed apps", L"允许同步的应用") : tx(L"Excluded apps", L"排除的应用"),
                     allow ? tx(L"Source apps synced to the phone", L"允许同步到手机的来源应用") : tx(L"Source apps never synced to the phone", L"不同步到手机的来源应用"),
                     tx(L"Names separated by semicolons, like notepad.exe;code.exe. * means every app.", L"用分号分隔，例如 notepad.exe;code.exe；* 表示全部应用。"),
                     allow ? kAllowed : kExcluded, allow ? L"*" : L"", 512, !allow, value)) return;
            const auto policy = dk::sync::windowsStandaloneCapturePolicy({allow ? value : Profile::GetProfileString(kAllowed, L"*"),
                                                                         allow ? Profile::GetProfileString(kExcluded, L"") : value, false});
            if (!dk::sync::capturePolicyValid(policy) || !dk::sync::localPolicyHasSources(policy)) {
                prompt(hwnd, tx(L"This list is not valid.", L"列表格式无效。"), L"Daste", MB_OK | MB_ICONWARNING);
                return;
            }
            Profile::SetProfileString(allow ? kAllowed : kExcluded, value);
        } else if (id == 7442) {
            if (!ask(hwnd, tx(L"Phone address", L"手机地址"), tx(L"Address and port on the Wireless debugging screen", L"无线调试页面上的 IP 地址和端口"),
                     tx(L"Leave empty to find the phone automatically. The port changes when Wireless debugging restarts.", L"留空会自动查找。无线调试重新打开后端口会变。"),
                     kAddress, L"", 64, true, value)) return;
            std::string plain;
            for (wchar_t c : value) plain.push_back(c > 32 && c < 127 ? static_cast<char>(c) : '?');
            const auto parsed = plain.empty() ? std::nullopt : dk::win32::parseIPhoneEndpoint(plain, 0);
            if (!plain.empty() && (!parsed || !parsed->port)) {
                prompt(hwnd, tx(L"Write it like 192.168.1.20:37123.", L"请写成 192.168.1.20:37123 这样的格式。"), L"Daste", MB_OK | MB_ICONWARNING);
                return;
            }
            Profile::SetProfileString(kAddress, value);
        } else if (id == 7443) {
            Profile::SetProfileString(kAllowed, L"*");
            Profile::SetProfileString(kExcluded, L"");
            Profile::SetProfileString(kAddress, L"");
        } else return;
        h->applyAndroidSyncSettings();
        return;
    }
    case 6: {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        AppendMenuW(menu, MF_STRING, 7450, tx(L"Reconnect now", L"立即重连"));
        AppendMenuW(menu, MF_STRING, 7451, tx(L"Copy diagnostics", L"复制诊断信息"));
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 7452, tx(L"Disconnect this phone...", L"断开这台手机…"));
        const UINT id = menuAt(hwnd, menu);
        if (id == 7450) h->androidSync()->reconnectNow();
        else if (id == 7452) forgetPhone(hwnd, *h);
        else if (id == 7451) {
            const auto now = h->androidSync()->snapshot();
            std::wstring text = L"Daste Android sync\r\nstate=" + phaseText(now) + L"\r\nandroid=" + wideAscii(now.androidRelease) +
                L"\r\nsent=" + std::to_wstring(now.sent) + L" received=" + std::to_wstring(now.received) + L"\r\n";
            for (const auto& event : now.events) text += wideAscii(event) + L"\r\n";
            for (const auto& line : now.helper) text += wideAscii(line) + L"\r\n";
            if (copyDiagnosticText(hwnd, text))
                prompt(hwnd, tx(L"Diagnostics copied. They hold no clipboard text and no keys.", L"已复制诊断信息，不含剪贴板内容和密钥。"), L"Daste", MB_OK | MB_ICONINFORMATION);
        }
        return;
    }
    }
}
} // namespace dk_native
