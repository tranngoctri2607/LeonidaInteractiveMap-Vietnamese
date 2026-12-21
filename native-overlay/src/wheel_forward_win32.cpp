#include "wheel_forward_win32.h"
#include "wheel_forward_policy.h"

namespace lmap {
namespace {

bool distinctValidWindows(HWND overlay, HWND game) noexcept {
    return overlay && game && overlay != game &&
        IsWindow(overlay) && IsWindow(game);
}

bool sameProcessWindows(HWND overlay, HWND game, DWORD& gameTid) noexcept {
    DWORD overlayPid = 0, gamePid = 0;
    const DWORD overlayTid = GetWindowThreadProcessId(overlay, &overlayPid);
    gameTid = GetWindowThreadProcessId(game, &gamePid);
    const DWORD self = GetCurrentProcessId();
    return overlayTid && gameTid && overlayPid == self && gamePid == self;
}

} // namespace

WheelForwardResult postObservedVerticalWheel(HWND overlay, HWND game,
    UINT message, WPARAM wp, LPARAM lp) noexcept {
    DWORD gameTid = 0;
    if (message != WM_MOUSEWHEEL || !distinctValidWindows(overlay, game) ||
        !sameProcessWindows(overlay, game, gameTid)) return {};
    // Preserve both parameters bit-for-bit (signed delta, screen coordinates,
    // modifiers). No SendMessage, synthetic hardware input, retry or broadcast.
    if (PostMessageW(game, message, wp, lp))
        return {WheelForwardStatus::Queued, 0};
    return {WheelForwardStatus::Failed, GetLastError()};
}

WheelForwardResult tryForwardWheel(HWND overlay, HWND game, UINT message,
    WPARAM wp, LPARAM lp, bool nativeMapActive, bool menuOpen,
    bool forcedHidden) noexcept {
    // Cheap early rejection keeps unrelated windows/input out of the path.
    if (message != WM_MOUSEWHEEL || !nativeMapActive || menuOpen || forcedHidden)
        return {};
    WheelForwardContext c{};
    c.verticalWheel = true;
    c.nativeMapActive = nativeMapActive;
    c.menuOpen = menuOpen;
    c.forcedHidden = forcedHidden;
    c.distinctValidWindows = distinctValidWindows(overlay, game);
    if (!c.distinctValidWindows) return {};
    DWORD gameTid = 0;
    c.sameProcess = sameProcessWindows(overlay, game, gameTid);
    if (!c.sameProcess) return {};
    c.overlayVisible = IsWindowVisible(overlay) != FALSE;
    c.gameVisible = IsWindowVisible(game) != FALSE;
    c.gameMinimized = IsIconic(game) != FALSE;
    c.gameForeground = GetForegroundWindow() == game;
    if (!c.gameForeground) return {};
    GUITHREADINFO gui{};
    gui.cbSize = sizeof(gui);
    c.guiInfoValid = GetGUIThreadInfo(gameTid, &gui) != FALSE;
    c.gameFocus = c.guiInfoValid && gui.hwndFocus == game;
    if (!shouldForwardWheel(c)) return {};
    // Recheck foreground as close to posting as possible. Win32 checks and a
    // queue post cannot be atomic with a simultaneous OS focus transition.
    if (GetForegroundWindow() != game) return {};
    return postObservedVerticalWheel(overlay, game, message, wp, lp);
}

} // namespace lmap
