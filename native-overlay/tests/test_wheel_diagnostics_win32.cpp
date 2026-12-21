// Windows-only integration harness. Synthetic wheel events target ONLY windows
// created by this test executable; no game/mod is launched or contacted.
#include "../src/wheel_diagnostics.h"
#include "../src/wheel_diag_policy.h"
#include <windowsx.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <future>
#include <sstream>
#include <string>
#include <thread>
#include <cstdio>

namespace {
std::atomic<int> gameVertical{0}, gameHorizontal{0}, overlayVertical{0}, overlayHorizontal{0};
std::atomic<int> lastGameDelta{0}, lastGameX{0}, lastGameY{0};
std::atomic<WPARAM> lastGameWp{0};
std::atomic<LPARAM> lastGameLp{0};
lmap::WheelDiagnostics* diag = nullptr;

LRESULT CALLBACK gameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_MOUSEMOVE) return 0;
    if (msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL) {
        lastGameWp.store(wp);
        lastGameLp.store(lp);
        lastGameDelta.store(GET_WHEEL_DELTA_WPARAM(wp));
        lastGameX.store(GET_X_LPARAM(lp));
        lastGameY.store(GET_Y_LPARAM(lp));
        if (msg == WM_MOUSEWHEEL) ++gameVertical; else ++gameHorizontal;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
LRESULT CALLBACK overlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || (msg == WM_MOUSEMOVE && (wp & MK_LBUTTON))) {
        if (diag) diag->overlayWheel(hwnd, msg, wp, lp);
        return 0;
    }
    if (msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL) {
        if (diag) diag->overlayWheel(hwnd, msg, wp, lp);
        if (msg == WM_MOUSEWHEEL) ++overlayVertical; else ++overlayHorizontal;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
std::string hwndString(HWND h) {
    std::ostringstream out;
    out << "0x" << std::hex << reinterpret_cast<std::uintptr_t>(h);
    return out.str();
}
bool containsEvent(const std::string& log, const char* stage, const char* msg, HWND hwnd) {
    std::istringstream lines(log);
    std::string line;
    while (std::getline(lines, line)) {
        if (line.find(std::string("stage=") + stage + " ") != std::string::npos &&
            line.find(std::string("msg=") + msg + " ") != std::string::npos &&
            line.find("target_hwnd=" + hwndString(hwnd) + " ") != std::string::npos &&
            line.find("fg_focus=") != std::string::npos &&
            line.find("fg_capture=") != std::string::npos &&
            line.find("target_focus=") != std::string::npos &&
            line.find("target_capture=") != std::string::npos) return true;
    }
    return false;
}
} // namespace

int main() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW gameClass{};
    gameClass.hInstance = instance;
    gameClass.lpfnWndProc = gameProc;
    gameClass.lpszClassName = L"WheelDiagTestGame";
    WNDCLASSW overlayClass = gameClass;
    overlayClass.lpfnWndProc = overlayProc;
    overlayClass.lpszClassName = L"WheelDiagTestOverlay";
    if (!RegisterClassW(&gameClass) || !RegisterClassW(&overlayClass)) {
        std::fprintf(stderr, "FAIL: RegisterClassW %lu\n", GetLastError()); return 1;
    }

    std::promise<HWND> ready;
    auto future = ready.get_future();
    std::thread game([&] {
        HWND h = CreateWindowExW(0, gameClass.lpszClassName, L"TestGame", WS_POPUP,
                                0, 0, 100, 100, nullptr, nullptr, instance, nullptr);
        ready.set_value(h);
        if (!h) return;
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
        DestroyWindow(h);
    });
    HWND gameHwnd = future.get();
    HWND overlayHwnd = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
        overlayClass.lpszClassName, L"TestOverlay", WS_POPUP, 0, 0, 100, 100,
        nullptr, nullptr, instance, nullptr);
    const auto dir = std::filesystem::temp_directory_path() /
        (L"LeonidaWheelDiagTest-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
         std::to_wstring(GetTickCount64()));
    std::filesystem::create_directories(dir);
    lmap::WheelDiagnostics observer;
    bool ok = gameHwnd && overlayHwnd;
    const auto check = [&](bool passed, const char* label) {
        std::printf("[%s] %s\n", passed ? "PASS" : "FAIL", label);
        ok = ok && passed;
    };
    if (ok) {
        check(observer.start(dir), "start trace in temporary test directory");
        diag = &observer;
        observer.publish(gameHwnd, overlayHwnd, false, true, true, false, true);
        observer.attachGameThread(gameHwnd);
        // Sent/queued messages on the test game GUI thread, with signed coordinates.
        const WPARAM wheel = MAKEWPARAM(MK_SHIFT | MK_CONTROL, static_cast<WORD>(-120));
        const LPARAM pos = MAKELPARAM(static_cast<WORD>(-30), 42);
        // The production transport is exercised on owned test windows only.
        // The full routing policy is tested independently of desktop focus.
        const auto forwarded = lmap::postObservedVerticalWheel(overlayHwnd, gameHwnd, WM_MOUSEWHEEL, wheel, pos);
        check(forwarded.status == lmap::WheelForwardStatus::Queued && forwarded.error == 0, "production transport queues vertical wheel");
        const ULONGLONG start = GetTickCount64();
        while (!gameVertical.load() && GetTickCount64() - start < 3000) Sleep(5);
        check(gameVertical.load() == 1, "game WndProc receives queued wheel exactly once");
        // Log after delivery in this harness so the observer and callback do
        // not contend for the bounded diagnostic queue.
        observer.forwardResult(gameHwnd, WM_MOUSEWHEEL, wheel, pos, forwarded);
        check(lastGameDelta.load() == -120 && lastGameX.load() == -30 && lastGameY.load() == 42,
              "message parameters unchanged");
        check(lastGameWp.load() == wheel && lastGameLp.load() == pos, "raw WPARAM and LPARAM preserved");
        const WPARAM wheel2 = MAKEWPARAM(MK_LBUTTON, 240);
        const LPARAM pos2 = MAKELPARAM(55, static_cast<WORD>(-70));
        check(lmap::postObservedVerticalWheel(overlayHwnd, gameHwnd, WM_MOUSEWHEEL, wheel2, pos2).status ==
              lmap::WheelForwardStatus::Queued, "queue multi-notch positive delta");
        const ULONGLONG start2 = GetTickCount64();
        while (gameVertical.load() < 2 && GetTickCount64() - start2 < 3000) Sleep(5);
        check(gameVertical.load() == 2 && lastGameWp.load() == wheel2 && lastGameLp.load() == pos2,
              "second wheel delivered exactly once with identical raw parameters");
        const auto skipped = lmap::WheelForwardStatus::Skipped;
        check(lmap::postObservedVerticalWheel(overlayHwnd, gameHwnd, WM_MOUSEHWHEEL, wheel, pos).status == skipped,
              "transport rejects horizontal wheel");
        check(lmap::postObservedVerticalWheel(overlayHwnd, overlayHwnd, WM_MOUSEWHEEL, wheel, pos).status == skipped,
              "transport rejects self-loop");
        check(lmap::postObservedVerticalWheel(overlayHwnd, nullptr, WM_MOUSEWHEEL, wheel, pos).status == skipped,
              "transport rejects missing target");
        check(lmap::tryForwardWheel(overlayHwnd, gameHwnd, WM_MOUSEWHEEL, wheel, pos, true, true, false).status == skipped,
              "runtime guards reject menu-open wheel");
        check(lmap::tryForwardWheel(overlayHwnd, gameHwnd, WM_MOUSEWHEEL, wheel, pos, false, false, false).status == skipped,
              "runtime guards reject map-closed wheel");
        check(lmap::tryForwardWheel(overlayHwnd, gameHwnd, WM_MOUSEWHEEL, wheel, pos, true, false, true).status == skipped,
              "runtime guards reject forced-hidden overlay");
        check(lmap::tryForwardWheel(overlayHwnd, gameHwnd, WM_MOUSEWHEEL, wheel, pos, true, false, false).status == skipped,
              "runtime guards reject actually hidden test windows");
        observer.forwardResult(gameHwnd, WM_MOUSEWHEEL, wheel, pos, {skipped, 0});
        // Short idle period to detect accidental duplicate sends.
        Sleep(50);
        check(gameVertical.load() == 2 && gameHorizontal.load() == 0 && overlayVertical.load() == 0,
              "rejected routes deliver no additional wheel messages");
        DWORD_PTR result = 0;
        check(SendMessageTimeoutW(gameHwnd, WM_MOUSEHWHEEL, wheel, pos,
              SMTO_ABORTIFHUNG | SMTO_BLOCK, 3000, &result) != 0, "send horizontal wheel to test HWND");
        check(gameHorizontal.load() == 1, "game WndProc receives sent wheel exactly once");
        SendMessageW(overlayHwnd, WM_MOUSEWHEEL, wheel, pos);
        SendMessageW(overlayHwnd, WM_MOUSEHWHEEL, wheel, pos);
        check(overlayVertical.load() == 1 && overlayHorizontal.load() == 1, "overlay WndProc sees both wheel types");
        // Pointer tracing: synchronous test-window delivery avoids queue
        // contention and never clicks a real desktop/game window.
        SendMessageW(overlayHwnd, WM_LBUTTONDOWN, MK_LBUTTON, pos);
        SendMessageW(overlayHwnd, WM_MOUSEMOVE, MK_LBUTTON, pos);
        SendMessageW(overlayHwnd, WM_LBUTTONUP, 0, pos);
        check(SendMessageTimeoutW(gameHwnd, WM_LBUTTONDOWN, MK_LBUTTON, pos,
              SMTO_ABORTIFHUNG | SMTO_BLOCK, 3000, &result) != 0, "send left down to test game HWND");
        check(SendMessageTimeoutW(gameHwnd, WM_LBUTTONUP, 0, pos,
              SMTO_ABORTIFHUNG | SMTO_BLOCK, 3000, &result) != 0, "send left up to test game HWND");
        observer.forwardResult(gameHwnd, WM_LBUTTONDOWN, MK_LBUTTON, pos,
              {lmap::WheelForwardStatus::Queued, 0}); // isolated trace writer test
        ShowWindow(overlayHwnd, SW_SHOWNOACTIVATE);
        check(IsWindowVisible(overlayHwnd) != FALSE, "test overlay visible");
        observer.snapshot("test_visible");
        lmap::WheelDiagPolicy policy;
        policy.begin(true);
        policy.toggleMarkers();
        check(policy.shouldShow(true, true), "marker-only toggle preserves HWND visibility");
        policy.toggleHidden();
        if (!policy.shouldShow(true, true)) ShowWindow(overlayHwnd, SW_HIDE);
        observer.publish(gameHwnd, overlayHwnd, false, false, true, true, true);
        observer.snapshot("test_hidden");
        check(!IsWindowVisible(overlayHwnd), "SW_HIDE hides full test HWND");
        policy.toggleHidden();
        if (policy.shouldShow(true, true)) ShowWindow(overlayHwnd, SW_SHOWNOACTIVATE);
        observer.publish(gameHwnd, overlayHwnd, false, false, true, false, true);
        observer.snapshot("test_restored");
        check(IsWindowVisible(overlayHwnd) != FALSE, "SW_SHOWNOACTIVATE restores test HWND");
        diag = nullptr;
        observer.stop();

        std::ifstream in(observer.logPath());
        std::stringstream data; data << in.rdbuf();
        const auto log = data.str();
        check(log.find("getmessage_ok=1") != std::string::npos &&
              log.find("callwndproc_ok=1") != std::string::npos, "both same-process hooks attached");
        check(containsEvent(log, "wheel_forward_queued", "WM_MOUSEWHEEL", gameHwnd) &&
              containsEvent(log, "wheel_forward_skipped", "WM_MOUSEWHEEL", gameHwnd), "routing result stages retain target HWND");
        check(containsEvent(log, "game_thread_dequeue", "WM_MOUSEWHEEL", gameHwnd), "queued exact game HWND logged");
        check(containsEvent(log, "game_thread_pre_wndproc", "WM_MOUSEHWHEEL", gameHwnd), "sent exact game HWND logged");
        check(containsEvent(log, "overlay_wndproc", "WM_MOUSEWHEEL", overlayHwnd) &&
              containsEvent(log, "overlay_wndproc", "WM_MOUSEHWHEEL", overlayHwnd), "both exact overlay HWND events logged");
        check(containsEvent(log, "overlay_wndproc", "WM_LBUTTONDOWN", overlayHwnd) &&
              containsEvent(log, "overlay_wndproc", "WM_MOUSEMOVE", overlayHwnd) &&
              containsEvent(log, "overlay_wndproc", "WM_LBUTTONUP", overlayHwnd), "left-drag overlay stages logged");
        check(containsEvent(log, "game_thread_pre_wndproc", "WM_LBUTTONDOWN", gameHwnd) &&
              containsEvent(log, "game_thread_pre_wndproc", "WM_LBUTTONUP", gameHwnd) &&
              containsEvent(log, "drag_forward_queued", "WM_LBUTTONDOWN", gameHwnd), "game pointer and relay trace stages logged");
        check(log.find("forced_hidden=1 native_map_active=1 overlay_valid=1 overlay_visible=0") != std::string::npos,
              "log proves actual HWND hidden in harness");
        check(log.find("markers_enabled=0 configured_markers=1") != std::string::npos,
              "temporary marker override distinct from config");
        check(log.find("dropped_events=") == std::string::npos &&
              log.find("# session_end") != std::string::npos, "no dropped events and clean stop");
    }
    if (overlayHwnd) DestroyWindow(overlayHwnd);
    if (gameHwnd) PostThreadMessageW(GetWindowThreadProcessId(gameHwnd, nullptr), WM_QUIT, 0, 0);
    game.join();
    if (ok) std::filesystem::remove_all(dir);
    else std::fprintf(stderr, "Diagnostic test failed; logs retained in temp directory.\n");
    return ok ? 0 : 1;
}
