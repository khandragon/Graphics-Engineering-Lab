// ============================================================================
// main.cpp
// Win32 Native Window & Rendering-Style Application Loop (Graphics Engineering Lab)
//
// Responsibilities:
// - Validate core diagnostics and math library startup integration.
// - Register a Win32 window class and create a window with an exact client area.
// - Process OS events safely across the Win32 callback boundary without exceptions.
// - Maintain authoritative runtime state (dimensions, minimization, user pause).
// - Execute a non-blocking update loop with CPU pacing and clean resource cleanup.
// ============================================================================

#include <Windows.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <string>
#include <thread>
#include "Diagnostics.h"
#include "math/Vec3.h"

namespace
{
    // ------------------------------------------------------------------------
    // Loop & Pacing Configuration
    // ------------------------------------------------------------------------

    // Selects the message-retrieval strategy used by wWinMain:
    // - Blocking: Sleeps until an OS message arrives (standard event-driven GUI).
    // - UnpacedContinuous: Polls continuously as fast as the CPU allows.
    // - PacedContinuous: Polls continuously with a short sleep delay to yield CPU.
    enum class LoopMode
    {
        Blocking,
        UnpacedContinuous,
        PacedContinuous
    };

    constexpr LoopMode ACTIVE_LOOP_MODE = LoopMode::PacedContinuous;
    constexpr auto PACING_DELAY = std::chrono::milliseconds(5);
    constexpr wchar_t BASE_WINDOW_TITLE[] = L"Graphics Engineering Lab";

    // ------------------------------------------------------------------------
    // Runtime Application State
    // ------------------------------------------------------------------------

    // Centralizes mutable runtime window and lifecycle state inside this
    // translation unit so both WindowProc and wWinMain share a single source
    // of truth without heap allocation.
    struct AppState
    {
        HWND hwnd = nullptr;      // Native Win32 window handle (null when not yet created or destroyed)
        UINT clientWidth = 0;     // Current drawable client-area width in pixels
        UINT clientHeight = 0;    // Current drawable client-area height in pixels
        bool isMinimized = false; // True when the OS reports SIZE_MINIMIZED
        bool isPaused = false;    // True when the user explicitly toggles pause with 'P'
        bool isRunning = true;    // Remains true until WM_QUIT is retrieved from the thread queue
        bool fatalError = false;  // Tracks unrecoverable callback failures for process exit status
    };

    AppState g_appState{};

    // ------------------------------------------------------------------------
    // Error Formatting & Diagnostic Reporting
    // ------------------------------------------------------------------------

    // Custom deleter for std::unique_ptr to ensure buffers allocated by
    // FormatMessageW (via FORMAT_MESSAGE_ALLOCATE_BUFFER) are deterministically
    // freed with LocalFree even if subsequent std::wstring operations throw.
    struct LocalFreeDeleter
    {
        void operator()(wchar_t *ptr) const noexcept
        {
            if (ptr != nullptr)
            {
                LocalFree(ptr);
            }
        }
    };

    // Translates a Win32 system error code (from GetLastError()) into a human-readable
    // message string using the OS message table.
    std::wstring FormatWin32ErrorMessage(DWORD errorCode)
    {
        if (errorCode == 0)
        {
            return L"No extended Win32 error code reported.";
        }

        wchar_t *rawBuffer = nullptr;
        const DWORD charsWritten = FormatMessageW(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr,
            errorCode,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            reinterpret_cast<LPWSTR>(&rawBuffer),
            0,
            nullptr);

        // Immediately transfer ownership of rawBuffer so LocalFree is guaranteed on exit.
        const std::unique_ptr<wchar_t, LocalFreeDeleter> ownedBuffer(rawBuffer);

        if (charsWritten == 0 || !ownedBuffer)
        {
            return L"Unavailable system error description.";
        }

        // Strip trailing CR/LF characters appended by Windows system messages.
        std::wstring description(ownedBuffer.get(), charsWritten);
        while (!description.empty() && (description.back() == L'\r' || description.back() == L'\n'))
        {
            description.pop_back();
        }

        return description;
    }

    // Logs a detailed diagnostic message to the debugger output window and presents
    // a modal error dialog to inform the user of a fatal Win32 API failure.
    void ReportWin32Failure(const wchar_t *failedOperation, DWORD errorCode, bool isStartupAbort = true)
    {
        const std::wstring systemDescription = FormatWin32ErrorMessage(errorCode);

        const std::wstring logOutput = std::format(
            L"[ERROR] {} failed.\n"
            L"[ERROR] Win32 error code: {} ({})\n"
            L"{}",
            failedOperation,
            errorCode,
            systemDescription,
            isStartupAbort ? L"[ERROR] Application initialization aborted.\n" : L"");

        OutputDebugStringW(logOutput.c_str());

        const std::wstring dialogText = std::format(
            L"{} failed.\n\nWin32 error code: {}\n{}",
            failedOperation,
            errorCode,
            systemDescription);
        MessageBoxW(nullptr, dialogText.c_str(), L"Fatal Error", MB_OK | MB_ICONERROR);
    }

    // Non-throwing failure logger for use inside WindowProc.
    // Avoids heap allocations (std::wstring / std::format) so C++ exceptions cannot
    // be thrown across the Win32 C-ABI callback boundary.
    void LogCallbackWin32Failure(const wchar_t *failedOperation, DWORD errorCode) noexcept
    {
        wchar_t buffer[256] = {};
        swprintf_s(
            buffer,
            L"[ERROR] %s failed inside WindowProc (Win32 error code: %lu)\n",
            failedOperation,
            errorCode);
        OutputDebugStringW(buffer);
    }

    // ------------------------------------------------------------------------
    // Window Title & Resize State Management
    // ------------------------------------------------------------------------

    // Updates the native window's title bar to display the live client dimensions
    // and current pause indicator (e.g., "Graphics Engineering Lab — 1280 × 720 [PAUSED]").
    // Called only when dimensions or pause state change, never every frame.
    void RefreshWindowTitle(HWND hwnd) noexcept
    {
        if (hwnd == nullptr)
        {
            return;
        }

        wchar_t titleBuffer[160] = {};
        swprintf_s(
            titleBuffer,
            L"%s \u2014 %u \u00D7 %u%s",
            BASE_WINDOW_TITLE,
            g_appState.clientWidth,
            g_appState.clientHeight,
            g_appState.isPaused ? L" [PAUSED]" : L"");

        if (SetWindowTextW(hwnd, titleBuffer) == 0)
        {
            const DWORD err = GetLastError();
            LogCallbackWin32Failure(L"SetWindowTextW", err);
        }
    }

    // Processes WM_SIZE notifications by unpacking new client dimensions and
    // updating minimized/restored state independently from user pause state.
    void HandleWindowResize(HWND hwnd, WPARAM wParam, LPARAM lParam) noexcept
    {
        // Unpack the 16-bit width (low word) and 16-bit height (high word) from lParam.
        const UINT newWidth = static_cast<UINT>(LOWORD(lParam));
        const UINT newHeight = static_cast<UINT>(HIWORD(lParam));

        // Track OS minimization explicitly rather than inferring it from 0x0 dimensions.
        if (wParam == SIZE_MINIMIZED)
        {
            if (!g_appState.isMinimized)
            {
                g_appState.isMinimized = true;
                OutputDebugStringW(L"[Win32] Window minimized\n");
            }
        }
        else if (g_appState.isMinimized && (wParam == SIZE_RESTORED || wParam == SIZE_MAXIMIZED))
        {
            // Restoring clears isMinimized only; an intentional user pause (isPaused)
            // remains active until the user presses 'P' again.
            g_appState.isMinimized = false;
            OutputDebugStringW(
                g_appState.isPaused
                    ? L"[Win32] Window restored (remains user-paused)\n"
                    : L"[Win32] Window restored\n");
        }

        // Always store the current client dimensions (including 0x0) so the main loop
        // never mistakes stale nonzero dimensions for a valid drawable area.
        if (newWidth != g_appState.clientWidth || newHeight != g_appState.clientHeight)
        {
            g_appState.clientWidth = newWidth;
            g_appState.clientHeight = newHeight;

            wchar_t msgBuffer[128] = {};
            swprintf_s(
                msgBuffer,
                L"[Win32] Client area: %u x %u%s\n",
                g_appState.clientWidth,
                g_appState.clientHeight,
                (newWidth == 0 || newHeight == 0) ? L" (invalid/zero-sized)" : L"");
            OutputDebugStringW(msgBuffer);

            RefreshWindowTitle(hwnd);
        }
    }

    // ------------------------------------------------------------------------
    // Win32 Window Procedure (OS Event Callback)
    // ------------------------------------------------------------------------

    // Receives and processes messages sent or dispatched to our window by Windows.
    // Marked noexcept with a top-level try/catch barrier because allowing a C++
    // exception to unwind across 64-bit Win32 kernel/user callbacks causes
    // undefined behavior.
    LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) noexcept
    {
        try
        {
            switch (uMsg)
            {
            case WM_NCCREATE:
                // Sent prior to WM_CREATE during CreateWindowExW. Must fall through to
                // DefWindowProcW so Windows initializes internal non-client structures
                // and title text; returning 0 here would abort window creation.
                OutputDebugStringW(L"[Win32] WM_NCCREATE\n");
                break;

            case WM_CREATE:
                OutputDebugStringW(L"[Win32] WM_CREATE\n");
                return 0;

            case WM_SIZE:
                HandleWindowResize(hwnd, wParam, lParam);
                return 0;

            case WM_ENTERSIZEMOVE:
                // Logged to observe when Windows enters its internal modal drag/resize loop,
                // which temporarily pauses control flow in wWinMain until the mouse is released.
                OutputDebugStringW(L"[Win32] WM_ENTERSIZEMOVE\n");
                return 0;

            case WM_EXITSIZEMOVE:
                OutputDebugStringW(L"[Win32] WM_EXITSIZEMOVE\n");
                return 0;

            case WM_KEYDOWN:
                if (wParam == VK_ESCAPE)
                {
                    // Route Escape through WM_CLOSE so Escape, Alt+F4, and the title-bar 'X'
                    // all share a single centralized shutdown policy.
                    OutputDebugStringW(L"[Win32] Escape pressed -> posting WM_CLOSE\n");
                    if (PostMessageW(hwnd, WM_CLOSE, 0, 0) == 0)
                    {
                        const DWORD err = GetLastError();
                        LogCallbackWin32Failure(L"PostMessageW(WM_CLOSE)", err);
                        g_appState.fatalError = true;
                        PostQuitMessage(1);
                    }
                    return 0;
                }
                else if (wParam == 'P')
                {
                    // Bit 30 of lParam is 1 if the key was already down before this message.
                    // Ignoring auto-repeats prevents rapid toggle flicker when holding 'P'.
                    const bool isAutoRepeat = (lParam & (1LL << 30)) != 0;
                    if (!isAutoRepeat)
                    {
                        g_appState.isPaused = !g_appState.isPaused;
                        OutputDebugStringW(
                            g_appState.isPaused
                                ? L"[Application] Simulation paused by user\n"
                                : L"[Application] Simulation resumed by user\n");
                        RefreshWindowTitle(hwnd);
                    }
                    return 0;
                }
                break;

            case WM_CLOSE:
                // Destroy the native window; Windows will subsequently send WM_DESTROY.
                OutputDebugStringW(L"[Win32] WM_CLOSE\n");
                if (DestroyWindow(hwnd) == 0)
                {
                    const DWORD err = GetLastError();
                    LogCallbackWin32Failure(L"DestroyWindow", err);
                    g_appState.fatalError = true;
                    PostQuitMessage(1);
                }
                return 0;

            case WM_DESTROY:
                // Mark the window handle invalid and post WM_QUIT to the thread queue.
                // Loop termination is deferred until WM_QUIT is retrieved so the exit
                // code carried in WM_QUIT.wParam is always captured cleanly.
                OutputDebugStringW(L"[Win32] WM_DESTROY\n");
                g_appState.hwnd = nullptr;
                PostQuitMessage(0);
                return 0;
            }

            // Forward all unhandled messages to Windows' default window behavior.
            return DefWindowProcW(hwnd, uMsg, wParam, lParam);
        }
        catch (...)
        {
            OutputDebugStringW(L"[FATAL] Unhandled C++ exception caught at WindowProc boundary!\n");
            g_appState.fatalError = true;
            PostQuitMessage(1);
            return 0;
        }
    }
}

// ============================================================================
// Application Entry Point
// ============================================================================

int WINAPI wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ PWSTR pCmdLine,
    _In_ int nCmdShow)
{
    (void)hPrevInstance;
    (void)pCmdLine;

    // ------------------------------------------------------------------------
    // Startup Diagnostics & Math Library Verification
    // ------------------------------------------------------------------------

    Diagnostics diagnostics;
    diagnostics.PrintInitializationMessage();

    // Perform a sample vector calculation and log the result so the compiler
    // cannot optimize the math operations away and startup output confirms accuracy.
    const Math::Vec3 sampleVec{3.0f, 4.0f, 0.0f};
    const float lengthSq = sampleVec.LengthSquared();
    const float length = sampleVec.Length();

    const std::wstring mathDiag = std::format(
        L"[MathLib] Startup validation — Vec3({}, {}, {}) | LengthSquared: {:.2f}, Length: {:.2f}\n",
        sampleVec.x, sampleVec.y, sampleVec.z,
        lengthSq,
        length);
    OutputDebugStringW(mathDiag.c_str());

    // ------------------------------------------------------------------------
    // Window Configuration & Deterministic Resource Cleanup
    // ------------------------------------------------------------------------

    constexpr wchar_t WINDOW_CLASS_NAME[] = L"GraphicsEngineeringLabWindowClass";
    constexpr UINT REQUESTED_CLIENT_WIDTH = 1280;
    constexpr UINT REQUESTED_CLIENT_HEIGHT = 720;
    constexpr DWORD WINDOW_STYLE = WS_OVERLAPPEDWINDOW; // Standard title bar, sizable border, min/max/close
    constexpr DWORD WINDOW_EX_STYLE = 0;

    bool classRegistered = false;
    int exitCode = 0;

    // Releases owned Win32 resources in reverse acquisition order (window first,
    // then window class). Used both on partial-initialization failure and normal exit.
    auto cleanupOwnedResources = [&]() -> bool
    {
        bool allClean = true;

        // Destroy the native window if it still exists.
        if (g_appState.hwnd != nullptr)
        {
            if (DestroyWindow(g_appState.hwnd) == 0)
            {
                const DWORD err = GetLastError();
                ReportWin32Failure(L"DestroyWindow (cleanup)", err, false);
                allClean = false;
            }
            else
            {
                g_appState.hwnd = nullptr;
            }
        }

        // Unregister the window class only after confirming no windows still use it.
        if (classRegistered)
        {
            if (g_appState.hwnd != nullptr)
            {
                OutputDebugStringW(L"[ERROR] Skipping UnregisterClassW because window handle is still alive.\n");
                allClean = false;
            }
            else if (UnregisterClassW(WINDOW_CLASS_NAME, hInstance) == 0)
            {
                const DWORD err = GetLastError();
                ReportWin32Failure(L"UnregisterClassW", err, false);
                allClean = false;
            }
            else
            {
                classRegistered = false;
                OutputDebugStringW(L"[Win32] Window class unregistered cleanly\n");
            }
        }

        return allClean;
    };

    // ------------------------------------------------------------------------
    // Window Class Registration
    // ------------------------------------------------------------------------

    // Load the shared system arrow cursor (32512 == IDC_ARROW). Because it is a
    // shared OS resource, our application must not call DestroyCursor on it.
    const HCURSOR defaultCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    if (defaultCursor == nullptr)
    {
        const DWORD err = GetLastError();
        ReportWin32Failure(L"LoadCursorW(IDC_ARROW)", err);
        cleanupOwnedResources();
        return 1;
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.hCursor = defaultCursor;
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW); // OS-owned system brush; do not call DeleteObject
    wc.lpszMenuName = nullptr;
    wc.lpszClassName = WINDOW_CLASS_NAME;

    if (RegisterClassExW(&wc) == 0)
    {
        const DWORD err = GetLastError();
        ReportWin32Failure(L"RegisterClassExW", err);
        cleanupOwnedResources();
        return 1;
    }
    classRegistered = true;

    // ------------------------------------------------------------------------
    // Outer Window Size Calculation & Window Creation
    // ------------------------------------------------------------------------

    // Expand the desired 1280x720 inner client rectangle to include the non-client
    // title bar and window borders so the drawable client area matches our target.
    RECT windowRect = {0, 0, static_cast<LONG>(REQUESTED_CLIENT_WIDTH), static_cast<LONG>(REQUESTED_CLIENT_HEIGHT)};
    if (AdjustWindowRectEx(&windowRect, WINDOW_STYLE, FALSE, WINDOW_EX_STYLE) == 0)
    {
        const DWORD err = GetLastError();
        ReportWin32Failure(L"AdjustWindowRectEx", err);
        cleanupOwnedResources();
        return 1;
    }

    const int outerWidth = windowRect.right - windowRect.left;
    const int outerHeight = windowRect.bottom - windowRect.top;

    OutputDebugStringW(L"[Win32] Beginning window creation\n");
    g_appState.hwnd = CreateWindowExW(
        WINDOW_EX_STYLE,
        WINDOW_CLASS_NAME,
        BASE_WINDOW_TITLE,
        WINDOW_STYLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        outerWidth, outerHeight,
        nullptr,
        nullptr,
        hInstance,
        nullptr);

    // Capture GetLastError() immediately before calling any other Win32 function.
    if (g_appState.hwnd == nullptr)
    {
        const DWORD err = GetLastError();
        ReportWin32Failure(L"CreateWindowExW", err);
        cleanupOwnedResources();
        return 1;
    }
    OutputDebugStringW(L"[Win32] CreateWindowExW returned\n");

    // ------------------------------------------------------------------------
    // Query Actual Client Dimensions & Show Window
    // ------------------------------------------------------------------------

    RECT actualClientRect = {};
    if (GetClientRect(g_appState.hwnd, &actualClientRect) == 0)
    {
        const DWORD err = GetLastError();
        ReportWin32Failure(L"GetClientRect", err);
        cleanupOwnedResources();
        return 1;
    }

    g_appState.clientWidth = static_cast<UINT>(actualClientRect.right - actualClientRect.left);
    g_appState.clientHeight = static_cast<UINT>(actualClientRect.bottom - actualClientRect.top);

    const std::wstring clientVerifyMsg = std::format(
        L"[Win32] Initial client area — Requested: {} x {}, Actual: {} x {}\n",
        REQUESTED_CLIENT_WIDTH, REQUESTED_CLIENT_HEIGHT,
        g_appState.clientWidth, g_appState.clientHeight);
    OutputDebugStringW(clientVerifyMsg.c_str());

    if (g_appState.clientWidth != REQUESTED_CLIENT_WIDTH || g_appState.clientHeight != REQUESTED_CLIENT_HEIGHT)
    {
        OutputDebugStringW(L"[Win32] Note: Actual client dimensions differ from requested dimensions.\n");
    }

    RefreshWindowTitle(g_appState.hwnd);
    ShowWindow(g_appState.hwnd, nCmdShow);

    // ------------------------------------------------------------------------
    // Main Application Loop (Blocking vs. Continuous Rendering-Style)
    // ------------------------------------------------------------------------

    MSG msg = {};

    if constexpr (ACTIVE_LOOP_MODE == LoopMode::Blocking)
    {
        // Event-driven blocking loop: GetMessageW sleeps until a message arrives,
        // returns 0 on WM_QUIT, and returns -1 on retrieval failure.
        OutputDebugStringW(L"[Application] Entering blocking loop\n");
        BOOL getResult = 0;

        while ((getResult = GetMessageW(&msg, nullptr, 0, 0)) != 0)
        {
            if (getResult == -1)
            {
                const DWORD err = GetLastError();
                ReportWin32Failure(L"GetMessageW", err, false);
                cleanupOwnedResources();
                return 1;
            }

            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        exitCode = static_cast<int>(msg.wParam);
    }
    else
    {
        // Continuous rendering-style loop: drains all pending OS messages first,
        // then performs CPU-side updates independently of user input.
        OutputDebugStringW(L"[Application] Entering continuous loop\n");

        using Clock = std::chrono::steady_clock;
        auto intervalStart = Clock::now();
        std::uint64_t intervalUpdates = 0;
        bool wasSuspended = false;

        while (g_appState.isRunning)
        {
            // Drain all queued messages so window input and resizing stay responsive.
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                if (msg.message == WM_QUIT)
                {
                    // Authoritative termination signal: exit immediately without running
                    // another simulation update.
                    g_appState.isRunning = false;
                    exitCode = static_cast<int>(msg.wParam);
                    break;
                }

                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }

            if (!g_appState.isRunning)
            {
                break;
            }

            // Determine whether simulation updates should pause (window minimized,
            // user toggled pause, or client area collapsed to 0 width/height).
            auto isSuspended = []() noexcept -> bool
            {
                const bool hasValidClientArea = (g_appState.clientWidth > 0 && g_appState.clientHeight > 0);
                return g_appState.isMinimized || g_appState.isPaused || !hasValidClientArea;
            };

            if (isSuspended())
            {
                wasSuspended = true;

                // Inspect the queue without removing messages. PeekMessageW also dispatches
                // incoming sent messages (such as window restoration), so we re-verify
                // isSuspended() afterward before calling WaitMessage() to sleep at ~0% CPU.
                if (!PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE))
                {
                    if (g_appState.isRunning && isSuspended())
                    {
                        if (WaitMessage() == 0)
                        {
                            const DWORD err = GetLastError();
                            ReportWin32Failure(L"WaitMessage", err, false);
                            cleanupOwnedResources();
                            return 1;
                        }
                    }
                }
                continue;
            }

            // Reset the rate-measurement clock right as active updates resume so
            // time spent suspended does not skew the next Updates/s calculation.
            if (wasSuspended)
            {
                intervalStart = Clock::now();
                intervalUpdates = 0;
                wasSuspended = false;
            }

            // Simulated CPU-side frame/application update and monotonic rate reporting.
            ++intervalUpdates;

            const auto now = Clock::now();
            const std::chrono::duration<double> elapsed = now - intervalStart;

            if (elapsed.count() >= 1.0)
            {
                const double updatesPerSecond = static_cast<double>(intervalUpdates) / elapsed.count();
                const std::wstring statsMsg = std::format(L"[Application] Updates/s: {:.1f}\n", updatesPerSecond);
                OutputDebugStringW(statsMsg.c_str());

                intervalStart = now;
                intervalUpdates = 0;
            }

            // Optional pacing delay to prevent busy-polling 100% of a logical core.
            if constexpr (ACTIVE_LOOP_MODE == LoopMode::PacedContinuous)
            {
                std::this_thread::sleep_for(PACING_DELAY);
            }
        }
    }

    // ------------------------------------------------------------------------
    // Deterministic Shutdown & Exit Status Propagation
    // ------------------------------------------------------------------------

    OutputDebugStringW(L"[Application] Exiting loop\n");
    const bool cleanupSucceeded = cleanupOwnedResources();
    OutputDebugStringW(L"[Application] Shutdown complete\n");

    if (g_appState.fatalError || !cleanupSucceeded)
    {
        return (exitCode != 0) ? exitCode : 1;
    }

    return exitCode;
}
