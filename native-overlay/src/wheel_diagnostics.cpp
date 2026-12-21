#include "wheel_diagnostics.h"
#include <windowsx.h>
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <cstddef>

namespace lmap {
namespace {

enum class Stage { OverlayWndProc, GameDequeue, GamePreWndProc, ForwardQueued, ForwardFailed, ForwardSkipped, Snapshot };
enum Flags : unsigned { Menu = 1, Markers = 2, ConfiguredMarkers = 4, Hidden = 8, NativeMap = 16 };

struct GuiInfo {
    HWND active = nullptr;
    HWND focus = nullptr;
    HWND capture = nullptr;
    DWORD error = 0;
    bool ok = false;
};

struct Event {
    ULONGLONG tick = 0;
    Stage stage = Stage::Snapshot;
    HWND target = nullptr;
    UINT msg = 0;
    int delta = 0, x = 0, y = 0;
    unsigned keys = 0, flags = 0;
    HWND game = nullptr, overlay = nullptr, foreground = nullptr, foregroundAfter = nullptr;
    DWORD callbackTid = 0, targetTid = 0, gameTid = 0, overlayTid = 0, foregroundTid = 0;
    GuiInfo foregroundGui{}, targetGui{}, gameGui{}, overlayGui{};
    LONG_PTR overlayExStyle = 0;
    bool overlayVisible = false;
    bool overlayValid = false;
    DWORD overlayStyleError = 0;
    DWORD postError = 0;
};

constexpr size_t kQueueCapacity = 1024;
struct TraceState {
    std::atomic<bool> enabled{false};
    std::atomic<unsigned> generation{0};
    std::atomic<unsigned> flags{0};
    std::atomic<DWORD> hookThread{0};
    std::atomic<HWND> game{nullptr}, overlay{nullptr};
    std::atomic<unsigned long long> dropped{0};
    std::mutex mutex;
    std::array<Event, kQueueCapacity> queue{};
    std::array<Event, kQueueCapacity> drainBuffer{}; // overlay thread only
    size_t count = 0;
};

// The hook never references an OverlayWindow or a stream that could be
// destroyed concurrently. Once installed, the diagnostic ASI is pinned for
// the process lifetime; ordinary game exit (not hot-unload) is required.
TraceState g_trace;

bool isWheel(UINT message) noexcept {
    return message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL;
}

bool isPointer(UINT message, WPARAM wp) noexcept {
    return message == WM_LBUTTONDOWN || message == WM_LBUTTONUP ||
           (message == WM_MOUSEMOVE && (wp & MK_LBUTTON));
}
bool isObserved(UINT message, WPARAM wp) noexcept {
    return isWheel(message) || isPointer(message, wp) ||
           message == WM_CANCELMODE || message == WM_CAPTURECHANGED;
}

GuiInfo queryGui(DWORD tid) noexcept {
    GuiInfo out{};
    if (!tid) { out.error = ERROR_INVALID_THREAD_ID; return out; }
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    if (GetGUIThreadInfo(tid, &info)) {
        out.active = info.hwndActive;
        out.focus = info.hwndFocus;
        out.capture = info.hwndCapture;
        out.ok = true;
    } else {
        out.error = GetLastError();
    }
    return out;
}

DWORD windowThread(HWND hwnd) noexcept {
    return hwnd ? GetWindowThreadProcessId(hwnd, nullptr) : 0;
}

Event capture(Stage stage, HWND target, UINT msg, WPARAM wp, LPARAM lp) noexcept {
    Event e{};
    e.tick = GetTickCount64();
    e.stage = stage;
    e.target = target;
    e.msg = msg;
    if (isWheel(msg)) {
        e.delta = GET_WHEEL_DELTA_WPARAM(wp);
        e.keys = GET_KEYSTATE_WPARAM(wp);
        e.x = GET_X_LPARAM(lp);
        e.y = GET_Y_LPARAM(lp);
    }
    if (isPointer(msg, wp)) {
        e.keys = static_cast<unsigned>(wp);
        e.x = GET_X_LPARAM(lp); e.y = GET_Y_LPARAM(lp);
    }
    e.flags = g_trace.flags.load(std::memory_order_acquire);
    e.game = g_trace.game.load(std::memory_order_acquire);
    e.overlay = g_trace.overlay.load(std::memory_order_acquire);
    e.foreground = GetForegroundWindow();
    e.callbackTid = GetCurrentThreadId();
    e.targetTid = windowThread(target);
    e.gameTid = windowThread(e.game);
    e.overlayTid = windowThread(e.overlay);
    e.foregroundTid = windowThread(e.foreground);
    e.foregroundGui = queryGui(e.foregroundTid);
    // Query the actual target thread, not GetFocus/GetCapture on the overlay thread.
    e.targetGui = e.targetTid && e.targetTid == e.foregroundTid
        ? e.foregroundGui : queryGui(e.targetTid);
    e.gameGui = e.gameTid && e.gameTid == e.foregroundTid
        ? e.foregroundGui : (e.gameTid && e.gameTid == e.targetTid
            ? e.targetGui : queryGui(e.gameTid));
    e.overlayGui = e.overlayTid && e.overlayTid == e.foregroundTid
        ? e.foregroundGui : (e.overlayTid && e.overlayTid == e.targetTid
            ? e.targetGui : queryGui(e.overlayTid));
    e.overlayValid = e.overlay && IsWindow(e.overlay);
    if (e.overlayValid) {
        e.overlayVisible = IsWindowVisible(e.overlay) != FALSE;
        SetLastError(ERROR_SUCCESS);
        e.overlayExStyle = GetWindowLongPtrW(e.overlay, GWL_EXSTYLE);
        if (!e.overlayExStyle) e.overlayStyleError = GetLastError();
    }
    e.foregroundAfter = GetForegroundWindow();
    return e;
}

void enqueue(Stage stage, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, DWORD postError = 0) noexcept {
    const unsigned generation = g_trace.generation.load(std::memory_order_acquire);
    if (!g_trace.enabled.load(std::memory_order_acquire)) return;
    Event e = capture(stage, hwnd, msg, wp, lp);
    e.postError = postError;
    // Never block the game GUI thread on file I/O or queue contention.
    std::unique_lock<std::mutex> lock(g_trace.mutex, std::try_to_lock);
    if (!lock.owns_lock()) {
        g_trace.dropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!g_trace.enabled.load(std::memory_order_acquire) ||
        generation != g_trace.generation.load(std::memory_order_acquire)) return;
    if (g_trace.count == kQueueCapacity) {
        g_trace.dropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    g_trace.queue[g_trace.count++] = e;
}

LRESULT CALLBACK getMessageObserver(int code, WPARAM wp, LPARAM lp) {
    const DWORD savedError = GetLastError();
    if (code == HC_ACTION && wp == PM_REMOVE && lp &&
        g_trace.hookThread.load(std::memory_order_acquire) == GetCurrentThreadId()) {
        const auto& m = *reinterpret_cast<const MSG*>(lp);
        if (isObserved(m.message, m.wParam)) enqueue(Stage::GameDequeue, m.hwnd, m.message, m.wParam, m.lParam);
    }
    // Observational only: neither change the MSG nor suppress/inject input.
    SetLastError(savedError);
    return CallNextHookEx(nullptr, code, wp, lp);
}

LRESULT CALLBACK callWndProcObserver(int code, WPARAM wp, LPARAM lp) {
    const DWORD savedError = GetLastError();
    if (code == HC_ACTION && lp &&
        g_trace.hookThread.load(std::memory_order_acquire) == GetCurrentThreadId()) {
        const auto& m = *reinterpret_cast<const CWPSTRUCT*>(lp);
        if (isObserved(m.message, m.wParam)) enqueue(Stage::GamePreWndProc, m.hwnd, m.message, m.wParam, m.lParam);
    }
    SetLastError(savedError);
    return CallNextHookEx(nullptr, code, wp, lp);
}

const char* stageName(Stage s, UINT msg) noexcept {
    switch (s) {
    case Stage::OverlayWndProc: return "overlay_wndproc";
    case Stage::GameDequeue: return "game_thread_dequeue";
    case Stage::GamePreWndProc: return "game_thread_pre_wndproc";
    case Stage::ForwardQueued: return isWheel(msg) ? "wheel_forward_queued" : "drag_forward_queued";
    case Stage::ForwardFailed: return isWheel(msg) ? "wheel_forward_failed" : "drag_forward_failed";
    case Stage::ForwardSkipped: return isWheel(msg) ? "wheel_forward_skipped" : "drag_forward_skipped";
    default: return "snapshot";
    }
}

const char* messageName(UINT msg) noexcept {
    if (msg == WM_MOUSEWHEEL) return "WM_MOUSEWHEEL";
    if (msg == WM_MOUSEHWHEEL) return "WM_MOUSEHWHEEL";
    if (msg == WM_LBUTTONDOWN) return "WM_LBUTTONDOWN";
    if (msg == WM_LBUTTONUP) return "WM_LBUTTONUP";
    if (msg == WM_MOUSEMOVE) return "WM_MOUSEMOVE";
    if (msg == WM_CANCELMODE) return "WM_CANCELMODE";
    if (msg == WM_CAPTURECHANGED) return "WM_CAPTURECHANGED";
    return "none";
}

void hwndField(std::ostream& out, const char* key, HWND hwnd) {
    out << ' ' << key << "=0x" << std::hex << reinterpret_cast<std::uintptr_t>(hwnd) << std::dec;
}

void guiFields(std::ostream& out, const char* prefix, const GuiInfo& info) {
    out << ' ' << prefix << "_gui_ok=" << info.ok << ' ' << prefix << "_gui_error=" << info.error;
    out << ' ' << prefix << "_active=0x" << std::hex << reinterpret_cast<std::uintptr_t>(info.active);
    out << ' ' << prefix << "_focus=0x" << reinterpret_cast<std::uintptr_t>(info.focus);
    out << ' ' << prefix << "_capture=0x" << reinterpret_cast<std::uintptr_t>(info.capture) << std::dec;
}

void writeEvent(std::ostream& out, const Event& e, const char* reason = nullptr) {
    out << "tick_ms=" << e.tick << " stage=" << stageName(e.stage, e.msg);
    if (reason) out << " reason=" << reason;
    out << " msg=" << messageName(e.msg) << " delta=" << e.delta << " x=" << e.x << " y=" << e.y
        << " keys=" << e.keys << " coordinate_space="
        << (isWheel(e.msg) ? "screen" : isPointer(e.msg, e.keys) ? "client" : "none");
    hwndField(out, "target_hwnd", e.target);
    hwndField(out, "game_hwnd", e.game);
    hwndField(out, "overlay_hwnd", e.overlay);
    hwndField(out, "foreground_hwnd", e.foreground);
    hwndField(out, "foreground_after_hwnd", e.foregroundAfter);
    out << " foreground_stable=" << (e.foreground == e.foregroundAfter);
    out << " callback_tid=" << e.callbackTid << " target_tid=" << e.targetTid
        << " game_tid=" << e.gameTid << " overlay_tid=" << e.overlayTid
        << " foreground_tid=" << e.foregroundTid;
    guiFields(out, "fg", e.foregroundGui);
    guiFields(out, "target", e.targetGui);
    guiFields(out, "game", e.gameGui);
    guiFields(out, "overlay", e.overlayGui);
    out << " menu_open=" << bool(e.flags & Menu)
        << " markers_enabled=" << bool(e.flags & Markers)
        << " configured_markers=" << bool(e.flags & ConfiguredMarkers)
        << " forced_hidden=" << bool(e.flags & Hidden)
        << " native_map_active=" << bool(e.flags & NativeMap)
        << " overlay_valid=" << e.overlayValid << " overlay_visible=" << e.overlayVisible
        << " overlay_exstyle=0x" << std::hex << static_cast<std::uintptr_t>(e.overlayExStyle)
        << std::dec << " overlay_style_error=" << e.overlayStyleError
        << " post_error=" << e.postError << '\n';
}

} // namespace

bool WheelDiagnostics::start(const std::filesystem::path& baseDir) {
    if (m_active) return true;
    // New log for every session; the INI and progress files are never opened here.
    m_logPath = baseDir / (L"wheel-diagnostics-7.1C-" + std::to_wstring(GetCurrentProcessId()) +
                          L"-" + std::to_wstring(GetTickCount64()) + L".log");
    m_out.clear();
    m_out.open(m_logPath, std::ios::out | std::ios::trunc);
    if (!m_out) return false;
    m_out << "# Leonida Native Map Module 7.1C | mouse input routing trace | pid="
          << GetCurrentProcessId() << "\n"
          << "# target_hwnd is the observed or attempted forwarding destination; snapshot target is 0.\n"
          << "# game_thread_dequeue and game_thread_pre_wndproc are distinct stages, not unique wheel counts.\n"
          << "# fg/target/game/overlay_focus and _capture are GUI-thread snapshots; gui_ok=0 means unavailable.\n"
          << "# wheel_forward_queued = PostMessageW accepted, not proof of game consumption or zoom.\n"
          << "# wheel_forward_skipped = guard blocked; wheel_forward_failed = post_error.\n"
          << "# drag_forward_* records left pointer transport or WM_CANCELMODE cleanup; client coords belong to target HWND.\n"
          << "# Win32 wheel and left-drag messages only; no claims about raw input or game consumption. tick_ms=GetTickCount64.\n";
    m_out.flush();
    if (!m_out) { m_out.close(); return false; }
    {
        std::lock_guard<std::mutex> lock(g_trace.mutex);
        g_trace.count = 0;
        g_trace.dropped.store(0);
        g_trace.generation.fetch_add(1);
        g_trace.enabled.store(true, std::memory_order_release);
    }
    m_threadChecked = false;
    m_writeErrorReported = false;
    m_lastSnapshot = 0;
    m_active = true;
    m_out.flush();
    return true;
}

void WheelDiagnostics::publish(HWND game, HWND overlay, bool menu, bool markers,
                               bool configuredMarkers, bool hidden, bool nativeMap) noexcept {
    g_trace.game.store(game, std::memory_order_release);
    g_trace.overlay.store(overlay, std::memory_order_release);
    const unsigned flags = (menu ? Menu : 0u) | (markers ? Markers : 0u) |
        (configuredMarkers ? ConfiguredMarkers : 0u) | (hidden ? Hidden : 0u) |
        (nativeMap ? NativeMap : 0u);
    g_trace.flags.store(flags, std::memory_order_release);
}

void WheelDiagnostics::attachGameThread(HWND game) {
    if (!m_active) return;
    DWORD pid = 0;
    const DWORD tid = game ? GetWindowThreadProcessId(game, &pid) : 0;
    const DWORD desired = pid == GetCurrentProcessId() ? tid : 0;
    if (m_threadChecked && desired == m_gameThread) return;
    if (!detachGameThread()) {
        // Do not register duplicate hooks after an unhook failure.
        m_threadChecked = true;
        m_gameThread = desired;
        m_out << "hook_status=DETACH_FAILED_OBSERVER_DISABLED\n";
        m_out.flush();
        return;
    }
    m_threadChecked = true;
    m_gameThread = desired;
    if (!desired) {
        m_out << "hook_status=NO_VALID_SAME_PROCESS_GAME_THREAD\n";
        m_out.flush();
        return;
    }

    // UnhookWindowsHookEx may return while a callback is in flight. Pin the
    // diagnostic module before registering callbacks; no in-game ASI hot unload.
    HMODULE pinned = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&g_trace), &pinned)) {
        m_out << "hook_status=PIN_FAILED error=" << GetLastError() << '\n';
        m_out.flush();
        return;
    }
    // Both hooks are confined to one verified thread of this process, never global.
    m_dequeue = SetWindowsHookExW(WH_GETMESSAGE, getMessageObserver, nullptr, desired);
    const DWORD dequeueError = m_dequeue ? 0 : GetLastError();
    m_preWndProc = SetWindowsHookExW(WH_CALLWNDPROC, callWndProcObserver, nullptr, desired);
    const DWORD wndProcError = m_preWndProc ? 0 : GetLastError();
    g_trace.hookThread.store(desired, std::memory_order_release);
    m_out << "hook_status=ATTACH game_tid=" << desired
          << " getmessage_ok=" << bool(m_dequeue) << " getmessage_error=" << dequeueError
          << " callwndproc_ok=" << bool(m_preWndProc) << " callwndproc_error=" << wndProcError << '\n';
    m_out.flush();
}

bool WheelDiagnostics::detachGameThread() {
    g_trace.hookThread.store(0, std::memory_order_release);
    if (m_dequeue) {
        if (!UnhookWindowsHookEx(m_dequeue))
            m_out << "unhook=getmessage failed error=" << GetLastError() << '\n';
        else m_dequeue = nullptr;
    }
    if (m_preWndProc) {
        if (!UnhookWindowsHookEx(m_preWndProc))
            m_out << "unhook=callwndproc failed error=" << GetLastError() << '\n';
        else m_preWndProc = nullptr;
    }
    m_gameThread = 0;
    m_threadChecked = false;
    return !m_dequeue && !m_preWndProc;
}

void WheelDiagnostics::overlayWheel(HWND target, UINT message, WPARAM wp, LPARAM lp) noexcept {
    if (m_active && isObserved(message, wp)) {
        const DWORD savedError = GetLastError();
        enqueue(Stage::OverlayWndProc, target, message, wp, lp);
        SetLastError(savedError);
    }
}

void WheelDiagnostics::forwardResult(HWND target, UINT message, WPARAM wp, LPARAM lp,
                                     WheelForwardResult result) noexcept {
    if (!m_active || (message != WM_MOUSEWHEEL && !isPointer(message, wp) && message != WM_CANCELMODE)) return;
    const DWORD savedError = GetLastError();
    const Stage stage = result.status == WheelForwardStatus::Queued ? Stage::ForwardQueued :
        result.status == WheelForwardStatus::Failed ? Stage::ForwardFailed : Stage::ForwardSkipped;
    enqueue(stage, target, message, wp, lp, result.error);
    SetLastError(savedError);
}

void WheelDiagnostics::drain() {
    // Only the overlay thread does file I/O. Lock is released before writing.
    size_t count = 0;
    {
        std::lock_guard<std::mutex> lock(g_trace.mutex);
        count = g_trace.count;
        for (size_t i = 0; i < count; ++i) g_trace.drainBuffer[i] = g_trace.queue[i];
        g_trace.count = 0;
    }
    for (size_t i = 0; i < count; ++i) writeEvent(m_out, g_trace.drainBuffer[i]);
    const auto lost = g_trace.dropped.exchange(0);
    if (lost) m_out << "dropped_events=" << lost << '\n';
    if (count || lost) m_out.flush();
}

void WheelDiagnostics::snapshot(const char* reason) {
    if (!m_active) return;
    drain();
    writeEvent(m_out, capture(Stage::Snapshot, nullptr, 0, 0, 0), reason);
    m_out.flush();
}

void WheelDiagnostics::tick() {
    if (!m_active) return;
    drain();
    if (!m_out && !m_writeErrorReported) {
        m_writeErrorReported = true;
        OutputDebugStringW(L"[LeonidaNativeMap] Module 7.1C trace write failed; do not use this trace as complete evidence.\n");
    }
    const auto now = GetTickCount64();
    if (now - m_lastSnapshot >= 1000) {
        m_lastSnapshot = now;
        snapshot("heartbeat");
    }
}

void WheelDiagnostics::stop() {
    if (!m_active) return;
    g_trace.enabled.store(false, std::memory_order_release);
    detachGameThread();
    drain();
    m_out << "# session_end tick_ms=" << GetTickCount64() << '\n';
    m_out.flush();
    m_out.close();
    m_active = false;
}

} // namespace lmap
