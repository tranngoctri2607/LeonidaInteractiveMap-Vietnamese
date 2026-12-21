#include "mouse_drag_win32.h"
#include "wheel_forward_policy.h"
#include <windowsx.h>
#include <limits>

namespace lmap {
namespace {
bool owned(HWND window, DWORD& tid) noexcept {
    DWORD pid = 0;
    tid = window && IsWindow(window) ? GetWindowThreadProcessId(window, &pid) : 0;
    return tid && pid == GetCurrentProcessId();
}
bool pointerEvent(UINT message, LeftPointer& event) noexcept {
    switch (message) {
    case WM_LBUTTONDOWN: event = LeftPointer::Down; return true;
    case WM_MOUSEMOVE: event = LeftPointer::Move; return true;
    case WM_LBUTTONUP: event = LeftPointer::Up; return true;
    default: return false;
    }
}
struct Context {
    bool allowed = false;
    bool nativeCapture = false;
    DWORD tid = 0;
};
Context query(HWND overlay, HWND game, bool mapActive, bool menuOpen, bool hidden) noexcept {
    Context out{};
    if (!mapActive || menuOpen || hidden || !overlay || !game || overlay == game) return out;
    DWORD overlayTid = 0;
    if (!owned(overlay, overlayTid) || !owned(game, out.tid)) return out;
    WheelForwardContext c{};
    c.nativeMapActive = mapActive;
    c.menuOpen = menuOpen;
    c.forcedHidden = hidden;
    c.overlayVisible = IsWindowVisible(overlay) != FALSE;
    c.distinctValidWindows = true;
    c.sameProcess = true;
    c.gameVisible = IsWindowVisible(game) != FALSE;
    c.gameMinimized = IsIconic(game) != FALSE;
    c.gameForeground = GetForegroundWindow() == game;
    GUITHREADINFO gui{};
    gui.cbSize = sizeof(gui);
    c.guiInfoValid = c.gameForeground && GetGUIThreadInfo(out.tid, &gui);
    c.gameFocus = c.guiInfoValid && gui.hwndFocus == game;
    // Never interfere when another HWND owns capture (including a game child).
    // Only the verified top-level game capture qualifies for native handoff.
    out.nativeCapture = c.guiInfoValid && gui.hwndCapture == game;
    out.allowed = shouldRoutePassiveMap(c) && (!gui.hwndCapture || out.nativeCapture);
    return out;
}
} // namespace

DragRouteResult postObservedLeftPointer(HWND overlay, HWND game, UINT message,
                                      WPARAM wp, LPARAM lp) noexcept {
    DragRouteResult out{game, message, wp, lp, {}};
    LeftPointer event{};
    DWORD overlayTid = 0, gameTid = 0;
    if (!pointerEvent(message, event) || !overlay || overlay == game ||
        !owned(overlay, overlayTid) || !owned(game, gameTid)) return out;
    if ((event == LeftPointer::Up) == ((wp & MK_LBUTTON) != 0)) return out;
    // Button/move LPARAM is client-relative, unlike wheel's screen coordinates.
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (!ClientToScreen(overlay, &pt) || !ScreenToClient(game, &pt)) {
        out.result = {WheelForwardStatus::Failed, GetLastError()};
        return out;
    }
    if (pt.x < (std::numeric_limits<short>::min)() || pt.x > (std::numeric_limits<short>::max)() ||
        pt.y < (std::numeric_limits<short>::min)() || pt.y > (std::numeric_limits<short>::max)()) {
        out.result = {WheelForwardStatus::Failed, ERROR_ARITHMETIC_OVERFLOW};
        return out;
    }
    out.lp = MAKELPARAM(static_cast<WORD>(pt.x), static_cast<WORD>(pt.y));
    if (PostMessageW(game, message, wp, out.lp)) out.result = {WheelForwardStatus::Queued, 0};
    else out.result = {WheelForwardStatus::Failed, GetLastError()};
    return out;
}

DragRouteResult MouseDragRelay::cancel() noexcept {
    if (!m_policy.active) return {};
    const HWND target = m_owner;
    const DWORD prevTid = m_tid;
    reset(); // at most one cancellation per owned gesture, including post failure
    DragRouteResult out{target, WM_CANCELMODE, 0, 0, {}};
    DWORD tid = 0;
    if (owned(target, tid) && tid == prevTid) {
        // A cancellation control message, not a synthetic mouse release.
        // Only to the exact verified recipient of our queued down.
        if (PostMessageW(target, WM_CANCELMODE, 0, 0)) out.result = {WheelForwardStatus::Queued, 0};
        else out.result = {WheelForwardStatus::Failed, GetLastError()};
    }
    return out;
}

DragRouteResult MouseDragRelay::observe(HWND overlay, HWND game, UINT message, WPARAM wp, LPARAM lp,
                                       bool mapActive, bool menuOpen, bool hidden) noexcept {
    LeftPointer event{};
    if (!pointerEvent(message, event)) return {};
    if (!m_policy.active && event != LeftPointer::Down) return {}; // no idle move traffic
    const Context c = query(overlay, game, mapActive, menuOpen, hidden);
    const bool sameOwner = !m_policy.active || (m_owner == game && m_tid == c.tid);
    const bool allowed = c.allowed && sameOwner && GetForegroundWindow() == game &&
        (event != LeftPointer::Down || !c.nativeCapture);
    const auto action = m_policy.onMessage(event, allowed, (wp & MK_LBUTTON) != 0);
    if (action == DragAction::Cancel) return cancel();
    if (action != DragAction::Relay) return {game, message, wp, lp, {}};

    auto out = postObservedLeftPointer(overlay, game, message, wp, lp);
    if (out.result.status == WheelForwardStatus::Queued) {
        m_policy.queued(event);
        if (event == LeftPointer::Down) { m_owner = game; m_tid = c.tid; }
        if (event == LeftPointer::Up) reset();
    }
    // Preserve the actual failed transport in tracing. The next poll handles
    // cleanup where necessary; an unsuccessful up must not clear ownership.
    return out;
}

DragRouteResult MouseDragRelay::poll(HWND overlay, HWND game, bool mapActive, bool menuOpen, bool hidden) noexcept {
    if (!m_policy.active) return {};
    const Context c = query(overlay, game, mapActive, menuOpen, hidden);
    const bool sameOwner = m_owner == game && m_tid == c.tid;
    const auto action = m_policy.onFrame(c.allowed && sameOwner && GetForegroundWindow() == game,
        (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0, c.nativeCapture && sameOwner);
    if (action == DragAction::Handoff) {
        reset(); // native capture receives real remaining input
        DragRouteResult out{}; out.handedOff = true; return out;
    }
    if (action == DragAction::Cancel) return cancel();
    return {};
}

} // namespace lmap
