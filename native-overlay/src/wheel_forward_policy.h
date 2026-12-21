#pragma once

namespace lmap {

// Pure, fail-closed routing policy. Marker visibility and diagnostic session
// activation intentionally have no influence on normal game wheel routing.
struct WheelForwardContext {
    bool verticalWheel = false;
    bool nativeMapActive = false;
    bool menuOpen = false;
    bool forcedHidden = false;
    bool overlayVisible = false;
    bool distinctValidWindows = false;
    bool sameProcess = false;
    bool gameVisible = false;
    bool gameMinimized = false;
    bool gameForeground = false;
    bool guiInfoValid = false;
    bool gameFocus = false;
};
constexpr bool shouldRoutePassiveMap(const WheelForwardContext& c) noexcept {
    return c.nativeMapActive && !c.menuOpen &&
        !c.forcedHidden && c.overlayVisible && c.distinctValidWindows &&
        c.sameProcess && c.gameVisible && !c.gameMinimized &&
        c.gameForeground && c.guiInfoValid && c.gameFocus;
}

constexpr bool shouldForwardWheel(const WheelForwardContext& c) noexcept {
    return c.verticalWheel && shouldRoutePassiveMap(c);
}

} // namespace lmap
