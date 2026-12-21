#include "overlay_window.h"
#include "vicehook_dyn.h"
#include "wheel_forward_win32.h"
#include <windowsx.h>
#include <algorithm>
#include <chrono>

namespace lmap {

namespace {
constexpr wchar_t kOverlayClassName[] = L"LeonidaNativeMapOverlayWndClass";

struct FindGameCtx {
    DWORD pid = 0;
    HWND exclude = nullptr;
    HWND sgaMatch = nullptr;
    HWND bestFallback = nullptr;
    LONG bestArea = 0;
};

BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<FindGameCtx*>(lParam);
    if (hwnd == ctx->exclude || !IsWindowVisible(hwnd)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != ctx->pid) return TRUE;

    wchar_t cls[128] = {};
    GetClassNameW(hwnd, cls, 128);
    if (_wcsicmp(cls, L"sgaWindowClass") == 0) {
        ctx->sgaMatch = hwnd;
        return FALSE;
    }
    if (wcsstr(cls, L"ViceHook") != nullptr || wcsstr(cls, L"Leonida") != nullptr) return TRUE;

    RECT rc{};
    if (GetClientRect(hwnd, &rc)) {
        LONG area = (rc.right - rc.left) * (rc.bottom - rc.top);
        if (area > ctx->bestArea && (rc.right - rc.left) >= 640 && (rc.bottom - rc.top) >= 360) {
            ctx->bestArea = area;
            ctx->bestFallback = hwnd;
        }
    }
    return TRUE;
}
}  // namespace

void OverlayWindow::start(HINSTANCE hInst, const std::filesystem::path& baseDir, SharedBridge* bridge) {
    if (m_running.exchange(true)) return;
    m_hInst = hInst;
    m_bridge = bridge;
    m_state.baseDir = baseDir;
    m_state.iniPath = baseDir / "LeonidaNativeMap.ini";
    m_state.cfg.load(m_state.iniPath); // normal mode: preserve existing INI, create only if missing

    m_cleanupDone.store(false, std::memory_order_release);
    m_thread = std::thread([this]() { threadMain(); });
}

void OverlayWindow::stop(bool insideDllMain) {
    if (!m_running.exchange(false)) return;
    if (m_hwnd) {
        PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
    }
    if (insideDllMain) {
        for (int i = 0; i < 100 && !m_cleanupDone.load(std::memory_order_acquire); ++i) {
            Sleep(5);
        }
        if (m_thread.joinable()) m_thread.detach();
    } else {
        if (m_thread.joinable()) m_thread.join();
    }
}

HWND OverlayWindow::findGameWindow() const {
    if (m_gameHwnd && IsWindow(m_gameHwnd) && IsWindowVisible(m_gameHwnd)) {
        return m_gameHwnd;
    }
    FindGameCtx ctx{};
    ctx.pid = GetCurrentProcessId();
    ctx.exclude = m_hwnd;
    EnumWindows(enumWindowsProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.sgaMatch ? ctx.sgaMatch : ctx.bestFallback;
}

bool OverlayWindow::createOverlayHwnd() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProcStatic;
    wc.hInstance = m_hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kOverlayClassName;

    m_wndClass = RegisterClassExW(&wc);
    if (!m_wndClass && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        vh::log("RegisterClassExW failed: %lu", GetLastError());
        return false;
    }

    DWORD exStyle = WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW |
                    WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    m_hwnd = CreateWindowExW(exStyle, kOverlayClassName, L"LeonidaNativeMapOverlay",
                             WS_POPUP, 0, 0, m_width, m_height,
                             nullptr, nullptr, m_hInst, this);
    return m_hwnd != nullptr;
}

bool OverlayWindow::initGraphics(int width, int height) {
    releaseGraphics();
    m_width = std::max(64, width);
    m_height = std::max(64, height);

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL outLevel{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   levels, 2, D3D11_SDK_VERSION,
                                   &m_d3dDevice, &outLevel, &m_d3dCtx);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                               levels, 2, D3D11_SDK_VERSION,
                               &m_d3dDevice, &outLevel, &m_d3dCtx);
        if (FAILED(hr)) return false;
    }

    if (FAILED(m_d3dDevice.As(&m_dxgiDevice))) return false;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
    if (FAILED(m_dxgiDevice->GetAdapter(&adapter))) return false;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;

    DXGI_SWAP_CHAIN_DESC1 scDesc{};
    scDesc.Width = static_cast<UINT>(m_width);
    scDesc.Height = static_cast<UINT>(m_height);
    scDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scDesc.SampleDesc.Count = 1;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.BufferCount = 2;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    scDesc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    scDesc.Scaling = DXGI_SCALING_STRETCH;
    scDesc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

    m_swapChainFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (FAILED(factory->CreateSwapChainForComposition(m_dxgiDevice.Get(), &scDesc, nullptr, &m_swapChain))) {
        scDesc.Flags = 0;
        m_swapChainFlags = 0;
        if (FAILED(factory->CreateSwapChainForComposition(m_dxgiDevice.Get(), &scDesc, nullptr, &m_swapChain))) {
            return false;
        }
    }

    if (m_swapChainFlags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) {
        Microsoft::WRL::ComPtr<IDXGISwapChain2> sc2;
        if (SUCCEEDED(m_swapChain.As(&sc2))) {
            sc2->SetMaximumFrameLatency(1);
            m_frameLatencyWaitable = sc2->GetFrameLatencyWaitableObject();
        }
    }

    if (FAILED(DCompositionCreateDevice(m_dxgiDevice.Get(), IID_PPV_ARGS(&m_dcompDevice)))) return false;
    if (FAILED(m_dcompDevice->CreateTargetForHwnd(m_hwnd, TRUE, &m_dcompTarget))) return false;
    if (FAILED(m_dcompDevice->CreateVisual(&m_dcompVisual))) return false;
    m_dcompVisual->SetContent(m_swapChain.Get());
    m_dcompTarget->SetRoot(m_dcompVisual.Get());
    m_dcompDevice->Commit();

    D2D1_FACTORY_OPTIONS opts{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1),
                                 &opts, reinterpret_cast<void**>(m_d2dFactory.GetAddressOf())))) return false;
    if (FAILED(m_d2dFactory->CreateDevice(m_dxgiDevice.Get(), &m_d2dDevice))) return false;
    if (FAILED(m_d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_d2dCtx))) return false;

    if (!resizeSwapChain(m_width, m_height)) return false;

    m_icons.init(m_state.baseDir, m_d2dCtx.Get());
    m_ui.init(m_d2dFactory.Get(), m_d2dCtx.Get());
    return true;
}

bool OverlayWindow::resizeSwapChain(int width, int height) {
    if (!m_swapChain || !m_d2dCtx) return false;
    m_width = std::max(64, width);
    m_height = std::max(64, height);

    m_d2dCtx->SetTarget(nullptr);
    m_d2dTarget.Reset();

    if (FAILED(m_swapChain->ResizeBuffers(2, static_cast<UINT>(m_width), static_cast<UINT>(m_height),
                                          DXGI_FORMAT_B8G8R8A8_UNORM, m_swapChainFlags))) return false;

    Microsoft::WRL::ComPtr<IDXGISurface> surface;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;

    UINT dpi = GetDpiForWindow(m_hwnd);
    if (dpi < 72 || dpi > 384) dpi = 96;
    m_dpi = static_cast<float>(dpi);

    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        m_dpi, m_dpi);
    if (FAILED(m_d2dCtx->CreateBitmapFromDxgiSurface(surface.Get(), &bp, &m_d2dTarget))) return false;

    m_d2dCtx->SetTarget(m_d2dTarget.Get());
    m_d2dCtx->SetDpi(m_dpi, m_dpi);
    return true;
}

void OverlayWindow::releaseGraphics() {
    m_ui.shutdown();
    m_icons.shutdown();
    if (m_frameLatencyWaitable) {
        CloseHandle(m_frameLatencyWaitable);
        m_frameLatencyWaitable = nullptr;
    }
    m_swapChainFlags = 0;
    m_latencyTokenConsumed = false;
    m_d2dTarget.Reset();
    m_d2dCtx.Reset();
    m_d2dDevice.Reset();
    m_d2dFactory.Reset();
    m_dcompVisual.Reset();
    m_dcompTarget.Reset();
    m_dcompDevice.Reset();
    m_swapChain.Reset();
    m_dxgiDevice.Reset();
    m_d3dCtx.Reset();
    m_d3dDevice.Reset();
}

void OverlayWindow::publishWheelState() {
    m_wheelDiagnostics.publish(m_gameHwnd, m_hwnd, m_state.menuOpen,
        m_state.markersEnabled(), m_state.cfg.overlayEnabled, m_state.wheelDiag.hidden,
        m_state.nativeMap.active);
}

void OverlayWindow::startWheelDiagnostics() {
    if (m_state.wheelDiag.active) return;
    if (!m_wheelDiagnostics.start(m_state.baseDir)) {
        vh::log("Wheel diagnostics: cannot open trace file; session not enabled");
        return;
    }
    m_state.wheelDiag.begin(m_state.cfg.overlayEnabled);
    m_lastDiagMarkers = m_state.markersEnabled();
    m_lastDiagMapActive = m_state.nativeMap.active;
    publishWheelState();
    m_wheelDiagnostics.attachGameThread(m_gameHwnd);
    m_wheelDiagnostics.snapshot("session_started");
    vh::log("Module 7.1C input diagnostics active: Ctrl+Shift+F7 session, F8 hide, F9 markers");
}

void OverlayWindow::endWheelDiagnostics() {
    if (!m_state.wheelDiag.active) return;
    m_wheelDiagnostics.snapshot("session_ending");
    m_wheelDiagnostics.stop();
    m_state.wheelDiag.end(); // restores configured marker mode without writing it
    syncToGameWindow();
    vh::log("Module 7.1C input diagnostics stopped; normal controls restored");
}

void OverlayWindow::pollWheelDiagnostics() {
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    if (fg) GetWindowThreadProcessId(fg, &pid);
    const bool inGame = pid == GetCurrentProcessId() && m_gameHwnd && !IsIconic(m_gameHwnd);
    const auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    const bool modifier = down(VK_CONTROL) && down(VK_SHIFT);
    // Use a separate edge detector so restore also works when the HWND is hidden.
    const bool session = m_diagSessionChord.poll(modifier && down(VK_F7), inGame);
    const bool hide = m_diagHideChord.poll(modifier && down(VK_F8), inGame);
    const bool markers = m_diagMarkerChord.poll(modifier && down(VK_F9), inGame);
    if (session) {
        if (m_state.wheelDiag.active) endWheelDiagnostics();
        else startWheelDiagnostics();
        return;
    }
    if (!m_state.wheelDiag.active) return;
    if (hide) {
        m_wheelDiagnostics.snapshot("hide_toggle_before");
        if (!m_state.wheelDiag.hidden && m_state.menuOpen) setMenuMode(false);
        m_state.wheelDiag.toggleHidden();
        publishWheelState();
        if (m_state.wheelDiag.hidden && m_hwnd) {
            recordDragResult(m_dragRelay.cancel());
            // Entire HWND, not just markers/alpha. Hidden HWNDs never forward wheel input.
            ShowWindow(m_hwnd, SW_HIDE);
            m_visible = IsWindowVisible(m_hwnd) != FALSE;
            m_state.visiblePins.clear();
            m_state.buttons.clear();
        }
        syncToGameWindow();
        publishWheelState();
        m_wheelDiagnostics.snapshot(m_state.wheelDiag.hidden ? "forced_hide" : "forced_restore");
    }
    if (markers) {
        m_state.wheelDiag.toggleMarkers();
        publishWheelState();
    }
}

void OverlayWindow::syncWheelDiagnostics() {
    publishWheelState();
    if (!m_wheelDiagnostics.active()) return;
    m_wheelDiagnostics.attachGameThread(m_gameHwnd);
    const bool markers = m_state.markersEnabled();
    if (markers != m_lastDiagMarkers) {
        m_lastDiagMarkers = markers;
        m_wheelDiagnostics.snapshot("markers_changed");
    }
    if (m_state.nativeMap.active != m_lastDiagMapActive) {
        m_lastDiagMapActive = m_state.nativeMap.active;
        m_wheelDiagnostics.snapshot("native_map_changed");
    }
    m_wheelDiagnostics.tick();
}

void OverlayWindow::recordDragResult(const DragRouteResult& result) {
    if (result.handedOff) m_wheelDiagnostics.snapshot("drag_native_capture_handoff");
    else if (result.message) {
        m_wheelDiagnostics.forwardResult(result.target, result.message, result.wp, result.lp, result.result);
        // A failed transport during an owned gesture must not leave it latched.
        if (result.result.status == WheelForwardStatus::Failed && result.message != WM_CANCELMODE) {
            const auto cleanup = m_dragRelay.cancel();
            if (cleanup.message) m_wheelDiagnostics.forwardResult(
                cleanup.target, cleanup.message, cleanup.wp, cleanup.lp, cleanup.result);
        }
    }
}

void OverlayWindow::setMenuMode(bool open) {
    if (open && !m_state.wheelDiag.allowMenuOpen()) return;
    if (m_state.menuOpen == open) return;
    if (open) recordDragResult(m_dragRelay.cancel());
    publishWheelState();
    m_wheelDiagnostics.snapshot(open ? "menu_open_before" : "menu_close_before");
    m_state.menuOpen = open;
    m_state.searchFocused = false;
    if (m_bridge) {
        m_bridge->menuOpen.store(open, std::memory_order_release);
    }

    publishWheelState();
    if (!m_hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE);
    if (open) {
        ex &= ~(WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
        ex |= WS_EX_TOPMOST;
        SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, ex);
        ShowWindow(m_hwnd, SW_SHOW);
        SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
        const BOOL fgOk = SetForegroundWindow(m_hwnd);
        SetFocus(m_hwnd);
        m_wheelDiagnostics.snapshot(fgOk ? "menu_open_foreground_ok" : "menu_open_foreground_failed");
        m_visible = true;
    } else {
        ex |= (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOPMOST);
        SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, ex);
        SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (m_gameHwnd && IsWindow(m_gameHwnd)) {
            const BOOL fgOk = SetForegroundWindow(m_gameHwnd);
            m_wheelDiagnostics.snapshot(fgOk ? "menu_close_foreground_ok" : "menu_close_foreground_failed");
        }
    }
    publishWheelState();
    m_wheelDiagnostics.snapshot(open ? "menu_open_after" : "menu_close_after");
}

void OverlayWindow::syncToGameWindow() {
    m_gameHwnd = findGameWindow();
    if (!m_hwnd) return;
    if (m_state.wheelDiag.hidden) {
        if (IsWindowVisible(m_hwnd)) ShowWindow(m_hwnd, SW_HIDE);
        m_visible = IsWindowVisible(m_hwnd) != FALSE;
        return; // never auto-show while hidden, even if game HWND changes
    }
    if (!m_gameHwnd) return;

    HWND fg = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);
    bool ourProcActive = (fgPid == GetCurrentProcessId()) && !IsIconic(m_gameHwnd);

    if (!ourProcActive && m_state.menuOpen) {
        setMenuMode(false);
    }

    bool needDraw = m_state.nativeMap.active || m_state.menuOpen ||
                    m_state.cfg.showNearbyHud || m_state.toastTimer > 0.0;
    bool shouldShow = m_state.wheelDiag.shouldShow(ourProcActive, needDraw);
    if (shouldShow != m_visible) {
        ShowWindow(m_hwnd, shouldShow ? (m_state.menuOpen ? SW_SHOW : SW_SHOWNOACTIVATE) : SW_HIDE);
        m_visible = shouldShow;
    }
    if (!shouldShow) return;

    RECT cr{};
    if (!GetClientRect(m_gameHwnd, &cr)) return;
    POINT tl{cr.left, cr.top};
    POINT br{cr.right, cr.bottom};
    ClientToScreen(m_gameHwnd, &tl);
    ClientToScreen(m_gameHwnd, &br);

    int w = std::max(64, static_cast<int>(br.x - tl.x));
    int h = std::max(64, static_cast<int>(br.y - tl.y));

    RECT cur{};
    GetWindowRect(m_hwnd, &cur);
    if (cur.left != tl.x || cur.top != tl.y || (cur.right - cur.left) != w || (cur.bottom - cur.top) != h) {
        SetWindowPos(m_hwnd, HWND_TOPMOST, tl.x, tl.y, w, h,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        if (w != m_width || h != m_height) {
            resizeSwapChain(w, h);
        }
    }
}

void OverlayWindow::threadMain() {
    struct DoneGuard {
        std::atomic<bool>& flag;
        ~DoneGuard() { flag.store(true, std::memory_order_release); }
    } doneGuard{m_cleanupDone};

    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    m_state.data.loadAll(m_state.baseDir);
    if (m_bridge) {
        m_mapCam.init(m_bridge->gameBase, m_bridge->gameVersion);
    }
    m_input.setCallbacks([this](bool open) { setMenuMode(open); });

    for (int i = 0; i < 150 && m_running.load(); ++i) {
        m_gameHwnd = findGameWindow();
        if (m_gameHwnd) break;
        Sleep(100);
    }
    if (!m_running.load()) {
        CoUninitialize();
        return;
    }

    if (!createOverlayHwnd()) {
        CoUninitialize();
        return;
    }

    RECT cr{};
    int initW = 1920, initH = 1080;
    if (m_gameHwnd && GetClientRect(m_gameHwnd, &cr)) {
        initW = std::max(640, static_cast<int>(cr.right - cr.left));
        initH = std::max(360, static_cast<int>(cr.bottom - cr.top));
    }

    if (!initGraphics(initW, initH)) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
        CoUninitialize();
        return;
    }

    vh::log("LeonidaNativeMap overlay ready (%dx%d, DPI=%.0f, waitable=%d, syncDelay=%dms). Menu=%s, Toggle=%s",
            m_width, m_height, m_dpi, m_frameLatencyWaitable ? 1 : 0, m_state.cfg.syncDelayMs,
            m_state.cfg.menuKeyName.c_str(), m_state.cfg.overlayToggleKeyName.c_str());

    // Normal controls (including language selection) are available at startup.
    // Ctrl+Shift+F7 explicitly starts the read-only diagnostic session.

    auto lastTime = std::chrono::steady_clock::now();
    MSG msg{};
    while (m_running.load() && (!m_bridge || !m_bridge->shutdownRequested.load())) {
        // Wait for previous flip scanout BEFORE sampling camera so our matrix timestamp has minimal jitter
        if (m_visible && m_frameLatencyWaitable && !m_latencyTokenConsumed) {
            if (WaitForSingleObjectEx(m_frameLatencyWaitable, 50, TRUE) == WAIT_OBJECT_0) {
                m_latencyTokenConsumed = true;
            }
        }

        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                m_running.store(false);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (m_wheelDiagnostics.active()) publishWheelState();
        }
        if (!m_running.load()) break;

        auto now = std::chrono::steady_clock::now();
        double nowSec = std::chrono::duration<double>(now.time_since_epoch()).count();
        double dt = std::chrono::duration<double>(now - lastTime).count();
        dt = std::clamp(dt, 0.001, 0.05);
        lastTime = now;

        // Read live GTA VI native world map camera with tear-free check + latency compensation
        m_mapCam.pollSynced(nowSec, m_state.cfg.syncDelayMs, m_state.nativeMap);
        if (m_bridge) {
            m_bridge->nativeMapOpen.store(m_state.nativeMap.active, std::memory_order_relaxed);
        }

        syncToGameWindow();
        pollWheelDiagnostics();

        PlayerTelemetry tel = m_bridge ? m_bridge->readTelemetry() : PlayerTelemetry{};
        if (m_bridge) {
            m_state.updatePilot(m_bridge->collectiblePilot.read());
            m_input.updateFrame(m_state, *m_bridge, tel, m_gameHwnd, m_dpi, dt);
        }

        recordDragResult(m_dragRelay.poll(m_hwnd, m_gameHwnd, m_state.nativeMap.active,
            m_state.menuOpen, m_state.wheelDiag.hidden));
        syncWheelDiagnostics();

        if (!m_state.wheelDiag.hidden && m_visible && m_d2dCtx && m_swapChain) {
            float viewW = static_cast<float>(m_width) * (96.0f / m_dpi);
            float viewH = static_cast<float>(m_height) * (96.0f / m_dpi);
            m_ui.render(m_d2dCtx.Get(), m_state, m_icons, tel, viewW, viewH);
            HRESULT hr = m_swapChain->Present(1, 0);
            if (SUCCEEDED(hr)) {
                m_latencyTokenConsumed = false;
            } else if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
                initGraphics(m_width, m_height);
            }
        } else {
            Sleep(16);
        }
    }

    recordDragResult(m_dragRelay.cancel());
    if (m_state.menuOpen) setMenuMode(false);
    m_wheelDiagnostics.stop();
    m_state.wheelDiag.end();
    releaseGraphics();
    if (m_hwnd) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    if (m_wndClass) {
        UnregisterClassW(kOverlayClassName, m_hInst);
        m_wndClass = 0;
    }
    CoUninitialize();
}

LRESULT CALLBACK OverlayWindow::wndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    OverlayWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<OverlayWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->wndProc(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT OverlayWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto pxToDip = [this](int px) -> float { return static_cast<float>(px) * (96.0f / m_dpi); };

    if (m_wheelDiagnostics.active() && (msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL ||
        msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ||
        (msg == WM_MOUSEMOVE && (wParam & MK_LBUTTON)) || msg == WM_CAPTURECHANGED || msg == WM_CANCELMODE)) {
        publishWheelState();
        m_wheelDiagnostics.overlayWheel(hwnd, msg, wParam, lParam);
    }
    switch (msg) {
        case WM_CLOSE:
            recordDragResult(m_dragRelay.cancel());
            m_running.store(false);
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SETCURSOR:
            if (m_state.menuOpen) {
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE:
            if (m_state.menuOpen) {
                m_input.onMouseMove(m_state, pxToDip(GET_X_LPARAM(lParam)), pxToDip(GET_Y_LPARAM(lParam)));
                return 0;
            }
            // Fall through to the passive drag route only when the menu is closed.
            [[fallthrough]];
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
            if (msg == WM_LBUTTONDOWN && m_state.menuOpen && m_bridge) {
                m_input.onLButtonDown(m_state, *m_bridge, m_bridge->readTelemetry(),
                                      pxToDip(GET_X_LPARAM(lParam)), pxToDip(GET_Y_LPARAM(lParam)));
                return 0;
            }
            if (!m_state.menuOpen) {
                const auto result = m_dragRelay.observe(hwnd, m_gameHwnd, msg, wParam, lParam,
                    m_state.nativeMap.active, m_state.menuOpen, m_state.wheelDiag.hidden);
                recordDragResult(result);
                if (result.message == msg && result.result.status == WheelForwardStatus::Queued) return 0;
            }
            break;
        case WM_MOUSEWHEEL:
            if (m_state.menuOpen) {
                POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(hwnd, &pt);
                m_input.onMouseWheel(m_state, pxToDip(pt.x), pxToDip(pt.y), GET_WHEEL_DELTA_WPARAM(wParam));
                return 0;
            }
            {
                // The native map remains the zoom authority. Only the passive
                // visible overlay may relay an actual vertical wheel message.
                const auto forwarded = tryForwardWheel(hwnd, m_gameHwnd, msg, wParam, lParam,
                    m_state.nativeMap.active, m_state.menuOpen, m_state.wheelDiag.hidden);
                m_wheelDiagnostics.forwardResult(m_gameHwnd, msg, wParam, lParam, forwarded);
                if (forwarded.status == WheelForwardStatus::Queued) return 0;
            }
            break;
        case WM_KEYDOWN:
            if (m_state.menuOpen && m_bridge) {
                m_input.onKeyDown(m_state, *m_bridge, m_bridge->readTelemetry(), wParam);
                return 0;
            }
            break;
        case WM_CHAR:
            if (m_state.menuOpen) {
                m_input.onChar(m_state, static_cast<wchar_t>(wParam));
                return 0;
            }
            break;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace lmap
