#pragma once
#include <windows.h>

namespace lmap {

enum class WheelForwardStatus { Skipped, Queued, Failed };
struct WheelForwardResult {
    WheelForwardStatus status = WheelForwardStatus::Skipped;
    DWORD error = 0;
};

// Low-level transport, also exercised by the isolated Win32 test. The caller
// must enforce the routing policy; this transport still rejects invalid,
// foreign-process or identical HWNDs and any non-vertical message.
WheelForwardResult postObservedVerticalWheel(HWND overlay, HWND game,
    UINT message, WPARAM wp, LPARAM lp) noexcept;

// Only called for an observed overlay message on the overlay thread.
WheelForwardResult tryForwardWheel(HWND overlay, HWND game, UINT message,
    WPARAM wp, LPARAM lp, bool nativeMapActive, bool menuOpen,
    bool forcedHidden) noexcept;

} // namespace lmap
