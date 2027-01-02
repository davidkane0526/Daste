// Daste - connects an Android phone over its wireless debugging, no app needed.
// Licensed under GNU GPL v3.0.
#pragma once
#include "DialogChrome.h"
#include "DialogInlineEdit.h"
#include "../../Core/QrCode.h"
#include "../../Services/WindowsAndroidClipboard.h"
#include <atomic>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace dk {
struct AndroidSetupDialog {
    enum : int { guideText = 2950, qrBox, codeLabel, statusText, codeEdit = 2960, pairAddressEdit, connectAddressEdit, codeButton = 2970 };

    static constexpr const wchar_t* kCodeHint[2]{L"Code", L"配对码"};
    static constexpr const wchar_t* kPairHint[2]{L"Pairing address", L"配对画面上的地址"};
    static constexpr const wchar_t* kConnectHint[2]{L"Main screen address", L"无线调试页上的地址"};

    bool zh = true, dark = false, high = false;
    int materialMode = 0;
    PanelTheme theme{};
    std::function<void()> onPaired; // on the UI thread, after the record is saved

    HFONT font = nullptr;
    HBRUSH bg = nullptr, edit = nullptr;
    std::optional<win32::AndroidQrInvitation> invitation;
    std::optional<core::QrCode> code;

    struct Run {
        std::atomic_bool cancel{false};
        std::atomic_int step{-1};
        std::future<win32::AndroidPairResult> result;
        bool typed = false;
        int shownStep = -1;
    };
    std::unique_ptr<Run> run;
    bool finished = false;

    ~AndroidSetupDialog() {
        cancelRun();
        if (font) DeleteObject(font);
        if (bg) DeleteObject(bg);
        if (edit) DeleteObject(edit);
    }

    const wchar_t* tx(const wchar_t* en, const wchar_t* cn) const noexcept { return zh ? cn : en; }
    static std::wstring fieldText(HWND h, int id) {
        wchar_t text[80]{};
        GetDlgItemTextW(h, id, text, 80);
        std::wstring out;
        for (const wchar_t* p = text; *p; ++p) {
            // Full-width digits and punctuation come from Chinese input methods.
            const wchar_t c = *p >= 0xFF01 && *p <= 0xFF5E ? static_cast<wchar_t>(*p - 0xFEE0) : *p;
            if (c > 32) out.push_back(c);
        }
        return out;
    }
    static std::string ascii(const std::wstring& text) {
        std::string out;
        for (wchar_t c : text) out.push_back(c > 32 && c < 127 ? static_cast<char>(c) : '?');
        return out;
    }

    // Height that wrapped text needs, in 96-dpi units: what the labels draw with,
    // or plain GDI in high contrast.
    static int textHeight(const wchar_t* text, int width) {
        int needed = 0;
        auto& cache = dialogChrome::dwCache();
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS size{};
        if (cache.ensure() &&
            SUCCEEDED(cache.dwrite->CreateTextFormat(cache.family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                                     DWRITE_FONT_STRETCH_NORMAL, 13.f, L"zh-CN", format.GetAddressOf())) &&
            SUCCEEDED(cache.dwrite->CreateTextLayout(text, static_cast<UINT32>(lstrlenW(text)), format.Get(), static_cast<float>(width), 10000.f, layout.GetAddressOf())) &&
            SUCCEEDED(layout->GetMetrics(&size)))
            needed = static_cast<int>(size.height) + 1;
        const HDC dc = GetDC(nullptr);
        const HFONT plain = dialogChrome::font(96);
        if (dc && plain) {
            const HGDIOBJ old = SelectObject(dc, plain);
            RECT box{0, 0, width, 0};
            DrawTextW(dc, text, -1, &box, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, old);
            needed = (std::max)(needed, static_cast<int>(box.bottom));
        }
        if (plain) DeleteObject(plain);
        if (dc) ReleaseDC(nullptr, dc);
        return needed + 2;
    }

    void cancelRun() {
        if (!run) return;
        run->cancel = true;
        if (run->result.valid()) { try { (void)run->result.get(); } catch (...) {} }
        run.reset();
    }

    void begin(HWND h, win32::AndroidPairRequest request, bool typed) {
        cancelRun();
        run = std::make_unique<Run>();
        run->typed = typed;
        auto* current = run.get();
        run->result = std::async(std::launch::async, [current, request = std::move(request)] {
            return win32::pairAndroidPhone(request, current->cancel, [current](win32::AndroidPairStep step) { current->step = static_cast<int>(step); });
        });
        EnableWindow(GetDlgItem(h, codeButton), !typed);
    }

    // The code on screen stays valid until it was used or the window closes.
    void showInvitation(HWND h, bool replace) {
        if (replace || !invitation) {
            invitation = win32::AndroidQrInvitation::create();
            code = invitation ? core::QrCode::encode(invitation->text()) : std::nullopt;
            InvalidateRect(GetDlgItem(h, qrBox), nullptr, TRUE);
        }
        if (!invitation) return;
        win32::AndroidPairRequest request;
        request.instance = invitation->instance;
        request.password = invitation->password;
        begin(h, std::move(request), false);
    }

    void useTypedCode(HWND h) {
        const auto digits = fieldText(h, codeEdit);
        const auto pairAt = ascii(fieldText(h, pairAddressEdit)), connectAt = ascii(fieldText(h, connectAddressEdit));
        const bool six = digits.size() == 6 && digits.find_first_not_of(L"0123456789") == std::wstring::npos;
        const auto address = [](const std::string& text) {
            const auto parsed = text.empty() ? std::nullopt : win32::parseIPhoneEndpoint(text, 0);
            return text.empty() || (parsed && parsed->port);
        };
        if (!six) return status(h, tx(L"Enter the six digits shown on the phone.", L"请输入手机上显示的 6 位配对码。"));
        if (!address(pairAt) || !address(connectAt))
            return status(h, tx(L"Write the address as on the phone, for example 192.168.1.20:37123.", L"地址请按手机上显示的填写，例如 192.168.1.20:37123。"));
        win32::AndroidPairRequest request;
        request.password = ascii(digits);
        request.pairEndpoint = pairAt;
        request.connectEndpoint = connectAt;
        begin(h, std::move(request), true);
        status(h, tx(L"Looking for the phone…", L"正在查找手机…"));
    }

    void status(HWND h, const wchar_t* text) { SetDlgItemTextW(h, statusText, text); }

    const wchar_t* explain(win32::AndroidPairResult result) const {
        using R = win32::AndroidPairResult;
        switch (result) {
        case R::paired: return tx(L"Connected. Copy some text on the phone and paste it here, or the other way round.\nAfter a phone restart, turn Wireless debugging on again. You do not need to pair again.",
            L"已连接。在手机上复制一段文字，电脑上就能直接粘贴，反过来也一样。\n手机重启后要重新打开“无线调试”，不用重新配对。");
        case R::cancelled: return L"";
        case R::noNetwork: return tx(L"This PC has no network connection that a phone could reach.", L"这台电脑没有可用的局域网连接。");
        case R::phoneNotFound: return tx(L"No phone found. Keep its pairing screen open, and use the same Wi-Fi. If the network blocks the automatic search, fill in both addresses shown on the phone.",
            L"没有找到手机。请让手机停在配对画面，并和电脑连同一个 Wi-Fi。如果网络不让自动查找（校园网常见），把手机上显示的两个地址都填上再试。");
        case R::severalPhones: return tx(L"More than one phone is waiting to pair. Close the pairing screen on the others.", L"有不止一台手机在等待配对，请先关掉其他手机的配对画面。");
        case R::wrongCode: return tx(L"The code was not accepted. Open the pairing screen on the phone again and use its new code.", L"配对码不对。请在手机上重新打开配对画面，用新的配对码。");
        case R::connectionLost: return tx(L"The connection broke off. Open the pairing screen on the phone again.", L"连接中断了。请在手机上重新打开配对画面再试。");
        case R::connectionNotFound: return tx(L"The phone accepted this PC, but the connection itself was not found. Fill in the address from the main Wireless debugging screen and pair once more.",
            L"手机已经接受配对，但没找到连接入口。请把“无线调试”主页面上的地址填进第三个框，再配对一次。");
        case R::helperFailed: return tx(L"Paired, but the phone did not let the clipboard helper start. Some systems need “USB debugging (Security settings)” turned on as well.",
            L"已配对，但手机没有让剪贴板小程序启动。小米等系统还要打开开发者选项里的“USB 调试（安全设置）”。");
        case R::saveFailed: return tx(L"The pairing could not be saved on this PC.", L"无法在这台电脑上保存配对信息。");
        }
        return L"";
    }

    void poll(HWND h) {
        if (!run || !run->result.valid()) return;
        const int step = run->step.load();
        if (step != run->shownStep) {
            run->shownStep = step;
            using S = win32::AndroidPairStep;
            // The first step of the QR code is its normal state, not news.
            if (step == static_cast<int>(S::pairing)) status(h, tx(L"Phone found, pairing…", L"找到手机，正在配对…"));
            else if (step == static_cast<int>(S::connecting)) status(h, tx(L"Paired, connecting…", L"已配对，正在连接…"));
            else if (step == static_cast<int>(S::startingHelper)) status(h, tx(L"Connected, starting clipboard sync…", L"已连接，正在启动剪贴板同步…"));
            if (step >= static_cast<int>(S::pairing)) EnableWindow(GetDlgItem(h, codeButton), FALSE);
        }
        if (run->result.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return;
        const auto result = run->result.get();
        const bool typed = run->typed;
        run.reset();
        EnableWindow(GetDlgItem(h, codeButton), TRUE);
        if (result == win32::AndroidPairResult::paired) {
            finished = true;
            if (onPaired) onPaired();
            status(h, explain(result));
            SetDlgItemTextW(h, IDCANCEL, tx(L"Done", L"完成"));
            return;
        }
        // Waiting for a scan for ten minutes without one is not a failure.
        const bool quiet = !typed && (result == win32::AndroidPairResult::phoneNotFound || result == win32::AndroidPairResult::cancelled);
        if (!quiet) status(h, explain(result));
        if (result != win32::AndroidPairResult::noNetwork) showInvitation(h, !typed && !quiet);
    }

    void drawCode(const DRAWITEMSTRUCT& d) const {
        const RECT r = d.rcItem;
        FillRect(d.hDC, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        if (!code) return;
        // Whole pixels per square and the quiet border that readers need.
        const int side = static_cast<int>((std::min)(r.right - r.left, r.bottom - r.top)), modules = code->size() + 8;
        const int unit = (std::max)(1, side / modules), offset = (side - unit * code->size()) / 2;
        const auto black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        for (int y = 0; y < code->size(); ++y) for (int x = 0; x < code->size(); ++x) {
            if (!code->dark(x, y)) continue;
            const RECT square{r.left + offset + x * unit, r.top + offset + y * unit, r.left + offset + (x + 1) * unit, r.top + offset + (y + 1) * unit};
            FillRect(d.hDC, &square, black);
        }
    }

    bool initialize(HWND h) {
        SetWindowTextW(h, tx(L"Connect an Android phone", L"连接安卓手机"));
        const UINT realDpi = GetDpiForWindow(h) ? GetDpiForWindow(h) : 96;
        const UINT dpi = dialogChrome::effectiveDpi(h);
        const auto px = [&](int v) { return MulDiv(v, static_cast<int>(dpi), 96); };
        font = dialogChrome::font(dpi);
        bg = CreateSolidBrush(dialogChrome::rgb(theme.bg));
        edit = CreateSolidBrush(dialogChrome::editTone(theme));
        if (!font || !bg || !edit) return false;
        dialogChrome::frame(h, dark, high, materialMode);
        const int top = dialogChrome::headerHeight(high);
        const HWND owner = GetWindow(h, GW_OWNER);
        MONITORINFO monitor{sizeof(monitor)};
        if (!GetMonitorInfoW(MonitorFromWindow(owner ? owner : h, MONITOR_DEFAULTTONEAREST), &monitor)) return false;
        const wchar_t* guide = tx(
            L"1. Put the phone and this PC on the same Wi-Fi.\n\n"
            L"2. On the phone, open Settings > About phone and tap Build number seven times. This opens Developer options.\n\n"
            L"3. In Developer options, turn on Wireless debugging and tap its name.\n\n"
            L"4. Tap “Pair device with QR code” and scan the code on the right.\n\n"
            L"Needs Android 11 or newer. Nothing is installed on the phone.",
            L"1. 手机和电脑连同一个 Wi-Fi。\n\n"
            L"2. 在手机上打开 设置 > 关于手机，连点 7 次“版本号”，打开开发者选项。\n\n"
            L"3. 在开发者选项里打开“无线调试”，再点它的名字进去。\n\n"
            L"4. 点“使用二维码配对设备”，扫右边的码。\n\n"
            L"需要安卓 11 或更高版本，手机上不用装任何 app。");
        const wchar_t* unable = tx(
            L"Cannot scan? Tap “Pair device with pairing code” on the phone and type the code. The addresses are only needed when the phone is not found.",
            L"扫不了码？在手机上点“使用配对码配对设备”，把配对码填在下面。两个地址只有找不到手机时才要填。");
        // The texts decide the height: English needs more lines than Chinese.
        const int guideTall = (std::max)(208, textHeight(guide, 350)), labelTall = textHeight(unable, 580);
        int statusTall = 56;
        for (int one = 0; one <= static_cast<int>(win32::AndroidPairResult::saveFailed); ++one)
            statusTall = (std::max)(statusTall, textHeight(explain(static_cast<win32::AndroidPairResult>(one)), 460));
        const int labelAt = 10 + guideTall + 12, fieldsAt = labelAt + labelTall + 6, statusAt = fieldsAt + 42;
        const int tall = statusAt + statusTall + 14;
        RECT frame{0, 0, px(620), px(top + tall)};
        if (!AdjustWindowRectExForDpi(&frame, static_cast<DWORD>(GetWindowLongPtrW(h, GWL_STYLE)), FALSE,
                                      static_cast<DWORD>(GetWindowLongPtrW(h, GWL_EXSTYLE)), realDpi)) return false;
        const int w = frame.right - frame.left, height = frame.bottom - frame.top;
        SetWindowPos(h, nullptr, (monitor.rcWork.left + monitor.rcWork.right - w) / 2, (monitor.rcWork.top + monitor.rcWork.bottom - height) / 2,
                     w, height, SWP_NOZORDER | SWP_NOACTIVATE);
        bool valid = true;
        const auto child = [&](const wchar_t* kind, int id, const wchar_t* text, DWORD style, int x, int y, int cx, int cy) {
            const HWND c = CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | style, px(x), px(top + y), px(cx), px(cy), h,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
            if (c) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
            else valid = false;
            return c;
        };
        child(L"STATIC", guideText, guide, SS_LEFT | SS_NOPREFIX, 20, 10, 350, guideTall);
        child(L"STATIC", codeLabel, unable, SS_LEFT | SS_NOPREFIX, 20, labelAt, 580, labelTall);
        const HWND digits = child(L"EDIT", codeEdit, L"", WS_TABSTOP | ES_AUTOHSCROLL, 20, fieldsAt, 96, 28);
        const HWND first = child(L"EDIT", pairAddressEdit, L"", WS_TABSTOP | ES_AUTOHSCROLL, 124, fieldsAt, 170, 28);
        const HWND second = child(L"EDIT", connectAddressEdit, L"", WS_TABSTOP | ES_AUTOHSCROLL, 302, fieldsAt, 170, 28);
        const int codeW = dialogChrome::buttonWidthDip({L"Use code", L"\u7528\u914d\u5bf9\u7801\u8fde\u63a5"}, 118);
        child(L"BUTTON", codeButton, tx(L"Use code", L"\u7528\u914d\u5bf9\u7801\u8fde\u63a5"), WS_TABSTOP | BS_OWNERDRAW, 600 - codeW, fieldsAt - 2, codeW, 32);
        child(L"STATIC", statusText, tx(L"Waiting for the phone to scan the code.", L"等待手机扫码。"), SS_LEFT | SS_NOPREFIX, 20, statusAt, 460, statusTall);
        const int closeW = dialogChrome::buttonWidthDip({L"Close", L"\u5173\u95ed"}, 112);
        child(L"BUTTON", IDCANCEL, tx(L"Close", L"\u5173\u95ed"), WS_TABSTOP | BS_OWNERDRAW, 600 - closeW, tall - 46, closeW, 32);
        if (!valid || !dialogChrome::header(h, theme, high)) return false;
        dialogChrome::styleButtons(h);
        dialogChrome::styleLabels(h, theme, high);
        // After the labels are styled: this one draws itself.
        if (!child(L"STATIC", qrBox, L"", SS_OWNERDRAW, 392, 10, 208, 208)) return false;
        for (const HWND field : {digits, first, second}) if (!dialogChrome::styleInlineEdit(field, theme, high, dialogChrome::InlineKind::text, zh)) return false;
        SendMessageW(digits, EM_SETLIMITTEXT, 8, 0);
        SendMessageW(first, EM_SETLIMITTEXT, 64, 0);
        SendMessageW(second, EM_SETLIMITTEXT, 64, 0);
        SendMessageW(digits, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(tx(kCodeHint[0], kCodeHint[1])));
        SendMessageW(first, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(tx(kPairHint[0], kPairHint[1])));
        SendMessageW(second, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(tx(kConnectHint[0], kConnectHint[1])));
        SendMessageW(h, DM_SETDEFID, IDCANCEL, 0);
        if (!SetTimer(h, 1, 250, nullptr)) return false;
        showInvitation(h, true);
        if (!code) status(h, tx(L"The QR code could not be made. Use the pairing code instead.", L"二维码生成失败，请改用配对码。"));
        return true;
    }

    static INT_PTR CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) noexcept {
        try {
            auto* self = reinterpret_cast<AndroidSetupDialog*>(GetWindowLongPtrW(h, DWLP_USER));
            if (msg == WM_INITDIALOG) {
                self = reinterpret_cast<AndroidSetupDialog*>(lp);
                SetWindowLongPtrW(h, DWLP_USER, lp);
                if (!self->initialize(h)) EndDialog(h, -2);
                return FALSE;
            }
            if (!self) return FALSE;
            switch (msg) {
            case WM_CLOSE:
                EndDialog(h, IDCANCEL);
                return TRUE;
            case WM_DESTROY:
                KillTimer(h, 1);
                self->cancelRun();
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
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORSTATIC: {
                const HDC dc = reinterpret_cast<HDC>(wp);
                const HWND control = reinterpret_cast<HWND>(lp);
                const int id = GetDlgCtrlID(control);
                if (id >= codeEdit && id <= connectAddressEdit)
                    return reinterpret_cast<INT_PTR>(dialogChrome::inputBackground(h, control, dc, self->theme, self->bg, self->edit, self->high));
                SetTextColor(dc, dialogChrome::rgb(self->theme.foreground));
                SetBkColor(dc, dialogChrome::rgb(self->theme.bg));
                return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(h, control, dc, self->bg));
            }
            case WM_DRAWITEM: {
                auto* d = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
                if (d && d->CtlID == UINT(qrBox)) { self->drawCode(*d); return TRUE; }
                if (d && dialogChrome::button(d, self->font, self->theme, self->finished && d->CtlID == IDCANCEL, self->high)) return TRUE;
                break;
            }
            case WM_COMMAND:
                if (LOWORD(wp) == IDCANCEL) { EndDialog(h, IDCANCEL); return TRUE; }
                if (LOWORD(wp) == codeButton && HIWORD(wp) == BN_CLICKED && IsWindowEnabled(GetDlgItem(h, codeButton))) {
                    self->useTypedCode(h);
                    return TRUE;
                }
                break;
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
        t.header.cx = 310;
        t.header.cy = 210;
        return DialogBoxIndirectParamW(GetModuleHandleW(nullptr), &t.header, owner, proc, reinterpret_cast<LPARAM>(this));
    }
};
} // namespace dk
