#pragma once

namespace lmap {

// No Win32 or filesystem dependencies: the same policy is exercised on Linux
// and by the Windows verifier. This state is never serialized to Config.
struct WheelDiagPolicy {
    bool active = false;
    bool hidden = false;
    bool markers = true;

    void begin(bool configuredMarkers) noexcept {
        active = true;
        hidden = false;
        markers = configuredMarkers;
    }
    void end() noexcept { active = false; hidden = false; }
    void toggleHidden() noexcept { if (active) hidden = !hidden; }
    void toggleMarkers() noexcept { if (active) markers = !markers; }
    bool markersEnabled(bool configuredMarkers) const noexcept {
        return active ? markers : configuredMarkers;
    }
    bool allowMenuOpen() const noexcept { return !hidden; }
    bool shouldShow(bool processActive, bool needDraw) const noexcept {
        return !hidden && processActive && needDraw;
    }
    bool allowPersistentActions() const noexcept { return !active; }
};

// Chord edges are latched even when focus is outside the game; returning via
// Alt+Tab with a key still held must not toggle a diagnostic state.
struct DiagChordEdge {
    bool previous = false;
    bool poll(bool down, bool inGame) noexcept {
        const bool fired = down && !previous && inGame;
        previous = down;
        return fired;
    }
};

} // namespace lmap
