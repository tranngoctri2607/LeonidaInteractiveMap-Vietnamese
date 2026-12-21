#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <cstdint>
#include "wheel_forward_win32.h"

namespace lmap {

// All instance methods run on the overlay thread. Hook procedures only observe
// messages in the game GUI thread and enqueue bounded, plain-data snapshots.
class WheelDiagnostics {
public:
    WheelDiagnostics() = default;
    ~WheelDiagnostics() = default; // stop explicitly on the owning thread, not in DllMain
    WheelDiagnostics(const WheelDiagnostics&) = delete;
    WheelDiagnostics& operator=(const WheelDiagnostics&) = delete;

    bool start(const std::filesystem::path& baseDir);
    void stop();
    bool active() const noexcept { return m_active; }
    void publish(HWND game, HWND overlay, bool menu, bool markers,
                 bool configuredMarkers, bool hidden, bool nativeMap) noexcept;
    void attachGameThread(HWND game);
    // Legacy method name: now observes wheel and left-drag/capture messages.
    void overlayWheel(HWND target, UINT message, WPARAM wp, LPARAM lp) noexcept;
    void forwardResult(HWND target, UINT message, WPARAM wp, LPARAM lp,
                       WheelForwardResult result) noexcept;
    void snapshot(const char* reason);
    void tick();
    const std::filesystem::path& logPath() const noexcept { return m_logPath; }

private:
    bool detachGameThread();
    void drain();

    bool m_active = false;
    bool m_writeErrorReported = false;
    HHOOK m_dequeue = nullptr;
    HHOOK m_preWndProc = nullptr;
    DWORD m_gameThread = 0;
    bool m_threadChecked = false;
    ULONGLONG m_lastSnapshot = 0;
    std::filesystem::path m_logPath;
    std::ofstream m_out;
};

} // namespace lmap
