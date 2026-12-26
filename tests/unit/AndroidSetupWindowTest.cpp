// Opens the Android setup window for real, in both languages and with and
// without high contrast, and checks that every text fits where it is drawn.
// No phone is needed: the window only starts looking for one.
#include "AndroidSetupDialog.h"
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using Dialog = dk::AndroidSetupDialog;

namespace {
int failures = 0;
void check(bool good, const std::string& what) {
    if (good) return;
    ++failures;
    std::printf("FAIL %s\n", what.c_str());
}

struct Box { int id; RECT r; };

std::wstring textOf(HWND h) {
    wchar_t text[600]{};
    GetWindowTextW(h, text, 600);
    return text;
}

void inspect(HWND h, const Dialog& dialog, const std::string& name) {
    RECT client{};
    GetClientRect(h, &client);
    std::printf("%s: %ldx%ld\n", name.c_str(), client.right, client.bottom);
    const int dpi = static_cast<int>(GetDpiForWindow(h));
    const auto dip = [&](LONG v) { return MulDiv(static_cast<int>(v), 96, dpi); };
    MONITORINFO monitor{sizeof(monitor)};
    RECT outer{};
    GetWindowRect(h, &outer);
    if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &monitor))
        check(outer.bottom - outer.top <= monitor.rcWork.bottom - monitor.rcWork.top, name + ": taller than the screen");

    std::vector<Box> boxes;
    for (HWND c = GetWindow(h, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        if (!IsWindowVisible(c)) continue;
        RECT r{};
        GetWindowRect(c, &r);
        MapWindowPoints(nullptr, h, reinterpret_cast<POINT*>(&r), 2);
        const int id = GetDlgCtrlID(c);
        const auto label = name + " control " + std::to_string(id);
        check(r.left >= 0 && r.top >= 0 && r.right <= client.right && r.bottom <= client.bottom, label + ": outside the window");
        for (const auto& other : boxes) {
            RECT both{};
            check(!IntersectRect(&both, &other.r, &r), label + ": overlaps " + std::to_string(other.id));
        }
        boxes.push_back({id, r});
        const auto text = textOf(c);
        const int width = dip(r.right - r.left), height = dip(r.bottom - r.top);
        if (id == Dialog::guideText || id == Dialog::codeLabel || id == Dialog::statusText) {
            const int needed = Dialog::textHeight(text.c_str(), width);
            std::printf("  text %d: needs %d of %d\n", id, needed, height);
            check(!text.empty() && needed <= height, label + ": text is cut off");
        }
        if (id == Dialog::statusText)
            for (int one = 0; one <= static_cast<int>(dk::win32::AndroidPairResult::saveFailed); ++one) {
                const int needed = Dialog::textHeight(dialog.explain(static_cast<dk::win32::AndroidPairResult>(one)), width);
                check(needed <= height, label + ": message " + std::to_string(one) + " is cut off");
            }
        if (id == Dialog::codeButton || id == IDCANCEL) // on one line, with room at the sides
            check(Dialog::textHeight(text.c_str(), width - 16) <= 24, label + ": button text does not fit");
    }
    check(boxes.size() >= 9, name + ": controls are missing");
    // The hints in the empty fields, beside about eight units of margin.
    const struct { int id; const wchar_t* hint; } hints[]{
        {Dialog::codeEdit, dialog.tx(Dialog::kCodeHint[0], Dialog::kCodeHint[1])},
        {Dialog::pairAddressEdit, dialog.tx(Dialog::kPairHint[0], Dialog::kPairHint[1])},
        {Dialog::connectAddressEdit, dialog.tx(Dialog::kConnectHint[0], Dialog::kConnectHint[1])}};
    for (const auto& hint : hints) for (const auto& box : boxes) if (box.id == hint.id)
        check(Dialog::textHeight(hint.hint, dip(box.r.right - box.r.left) - 16) <= 24, name + ": hint " + std::to_string(hint.id) + " does not fit");
}

void open(bool zh, bool high) {
    Dialog dialog;
    dialog.zh = zh;
    dialog.high = high;
    const auto name = std::string(zh ? "Chinese" : "English") + (high ? ", high contrast" : "");
    bool seen = false;
    std::thread visitor([&] {
        const wchar_t* title = zh ? L"连接安卓手机" : L"Connect an Android phone";
        for (int i = 0; i < 100 && !seen; ++i) {
            Sleep(100);
            const HWND h = FindWindowW(L"#32770", title);
            if (!h || !IsWindowVisible(h)) continue;
            Sleep(400); // the first timer tick must not disturb it
            inspect(h, dialog, name);
            seen = true;
            PostMessageW(h, WM_CLOSE, 0, 0);
        }
    });
    const auto result = dialog.show(nullptr);
    visitor.join();
    check(seen, name + ": the window did not open");
    check(result == IDCANCEL, name + ": the window ended with " + std::to_string(result));
    check(dialog.code.has_value(), name + ": no QR code");
}
} // namespace

int main() {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) return 1;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    for (const bool zh : {true, false}) for (const bool high : {false, true}) open(zh, high);
    CoUninitialize();
    WSACleanup();
    if (!failures) std::puts("Android setup window: every text fits");
    return failures != 0;
}
