// Test-only HWNDs, deliberately hidden so the desktop and game are untouched.
#include "../src/mouse_drag_win32.h"
#include <windowsx.h>
#include <cstdio>
#include <array>

namespace {
struct MouseMessage { UINT msg; WPARAM wp; LPARAM lp; };
std::array<MouseMessage, 8> received{};
size_t count = 0;
LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_LBUTTONDOWN || msg == WM_MOUSEMOVE || msg == WM_LBUTTONUP) {
        if (count < received.size()) received[count] = {msg, wp, lp};
        ++count;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
}
int main() {
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = proc;
    wc.lpszClassName = L"LeonidaDragTransportTest";
    if (!RegisterClassW(&wc)) return 1;
    HWND game = CreateWindowExW(0, wc.lpszClassName, L"Game Test", WS_POPUP, 300, 200, 200, 200,
                               nullptr, nullptr, wc.hInstance, nullptr);
    HWND overlay = CreateWindowExW(0, wc.lpszClassName, L"Overlay Test", WS_POPUP, 350, 240, 200, 200,
                                  nullptr, nullptr, wc.hInstance, nullptr);
    bool ok = game && overlay;
    auto check = [&](bool pass, const char* desc) {
        std::printf("[%s] %s\n", pass ? "PASS" : "FAIL", desc);
        ok = ok && pass;
    };
    if (ok) {
        using lmap::WheelForwardStatus;
        POINT origin{0, 0};
        check(ClientToScreen(overlay, &origin) && ScreenToClient(game, &origin),
              "test client origins mapped");
        const UINT messages[] = {WM_LBUTTONDOWN, WM_MOUSEMOVE, WM_LBUTTONUP};
        const WPARAM flags[] = {MK_LBUTTON | MK_SHIFT, MK_LBUTTON | MK_SHIFT, MK_SHIFT};
        const int x[] = {-12, 25, 40}, y[] = {8, -15, 50};
        for (int i = 0; i < 3; ++i) {
            auto r = lmap::postObservedLeftPointer(overlay, game, messages[i], flags[i],
                MAKELPARAM(static_cast<WORD>(x[i]), static_cast<WORD>(y[i])));
            check(r.result.status == WheelForwardStatus::Queued, "production pointer transport queued");
            check(GET_X_LPARAM(r.lp) == origin.x + x[i] && GET_Y_LPARAM(r.lp) == origin.y + y[i],
                  "translated signed client coordinates");
        }
        check(lmap::postObservedLeftPointer(overlay, game, WM_MOUSEMOVE, 0, 0).result.status ==
              WheelForwardStatus::Skipped, "idle movement rejected");
        check(lmap::postObservedLeftPointer(overlay, game, WM_LBUTTONUP, MK_LBUTTON, 0).result.status ==
              WheelForwardStatus::Skipped, "inconsistent release rejected");
        check(lmap::postObservedLeftPointer(overlay, game, WM_RBUTTONDOWN, MK_RBUTTON, 0).result.status ==
              WheelForwardStatus::Skipped, "unrelated button rejected");
        check(lmap::postObservedLeftPointer(overlay, overlay, WM_LBUTTONDOWN, MK_LBUTTON, 0).result.status ==
              WheelForwardStatus::Skipped, "self target rejected");
        lmap::MouseDragRelay relay;
        check(relay.observe(overlay, game, WM_LBUTTONDOWN, MK_LBUTTON, 0, true, false, false)
              .result.status == WheelForwardStatus::Skipped, "hidden windows cannot start runtime drag");
        check(relay.observe(overlay, game, WM_LBUTTONDOWN, MK_LBUTTON, 0, true, true, false)
              .result.status == WheelForwardStatus::Skipped, "open menu cannot start runtime drag");
        check(relay.observe(overlay, game, WM_LBUTTONDOWN, MK_LBUTTON, 0, false, false, false)
              .result.status == WheelForwardStatus::Skipped, "closed map cannot start runtime drag");
        check(relay.cancel().message == 0, "no cancellation sent for rejected downs");
        MSG msg{};
        while (PeekMessageW(&msg, game, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        check(count == 3, "exactly three actual test deliveries");
        for (int i = 0; i < 3 && count == 3; ++i)
            check(received[i].msg == messages[i] && received[i].wp == flags[i] &&
                  GET_X_LPARAM(received[i].lp) == origin.x + x[i] &&
                  GET_Y_LPARAM(received[i].lp) == origin.y + y[i],
                  "order, modifiers and mapped coordinates preserved");
    }
    if (overlay) DestroyWindow(overlay);
    if (game) DestroyWindow(game);
    return ok ? 0 : 1;
}
