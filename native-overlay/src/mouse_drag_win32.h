#pragma once
#include "mouse_drag_policy.h"
#include "wheel_forward_win32.h"

namespace lmap {

struct DragRouteResult {
    HWND target = nullptr;
    UINT message = 0;
    WPARAM wp = 0;
    LPARAM lp = 0; // target client coordinates for successful/attempted transport
    WheelForwardResult result{};
    bool handedOff = false;
};

// Low-level transport, separately tested against only synthetic test HWNDs.
// Caller enforces gesture and foreground policy.
DragRouteResult postObservedLeftPointer(HWND overlay, HWND game, UINT message,
                                      WPARAM wp, LPARAM lp) noexcept;

class MouseDragRelay {
public:
    DragRouteResult observe(HWND overlay, HWND game, UINT message, WPARAM wp, LPARAM lp,
                            bool mapActive, bool menuOpen, bool hidden) noexcept;
    DragRouteResult poll(HWND overlay, HWND game, bool mapActive, bool menuOpen, bool hidden) noexcept;
    DragRouteResult cancel() noexcept;
private:
    void reset() noexcept { m_policy.reset(); m_owner = nullptr; m_tid = 0; }
    LeftDragPolicy m_policy{};
    HWND m_owner = nullptr;
    DWORD m_tid = 0;
};

} // namespace lmap
