#include <Windows.h>
#include <format>
#include <string>
#include "Diagnostics.h"
#include "math/Vec3.h"

#if defined(_MSVC_LANG)
static_assert(_MSVC_LANG >= 202002L, "GraphicsLab requires at least the C++20 standard.");
#else
static_assert(__cplusplus >= 202002L, "GraphicsLab requires at least the C++20 standard.");
#endif

namespace
{
    constexpr const wchar_t *GetArchitecture()
    {
#if defined(_M_X64) || defined(__x86_64__)
        return L"x64";
#elif defined(_M_ARM64) || defined(__aarch64__)
        return L"ARM64";
#elif defined(_M_IX86) || defined(__i386__)
        return L"x86";
#else
        return L"Unknown";
#endif
    }

    constexpr const wchar_t *GetBuildConfig()
    {
#if defined(APP_BUILD_CONFIG)
        return APP_BUILD_CONFIG;
#elif defined(_DEBUG)
        return L"Debug";
#elif defined(NDEBUG)
        return L"Release (Optimized)";
#else
        return L"Unknown";
#endif
    }

    // Detect C++ Standard at compile time
    constexpr const wchar_t *GetCppStandard()
    {
#if defined(_MSVC_LANG)
        constexpr long lang = _MSVC_LANG;
#else
        constexpr long lang = __cplusplus;
#endif

        if constexpr (lang >= 202302L)
            return L"C++23";
        else if constexpr (lang >= 202002L)
            return L"C++20";
        else if constexpr (lang >= 201703L)
            return L"C++17";
        else
            return L"Pre-C++17";
    }
}

int WINAPI wWinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ PWSTR pCmdLine,
    _In_ int nCmdShow)
{
    (void)hInstance;
    (void)hPrevInstance;
    (void)pCmdLine;
    (void)nCmdShow;

    Diagnostics diagnostics;
    diagnostics.PrintInitializationMessage();

    const Math::Vec3 sampleVec{3.0f, 4.0f, 0.0f};
    const float lengthSq = sampleVec.LengthSquared();
    const float length = sampleVec.Length();

    std::wstring message = std::format(
        L"Graphics Engineering Lab\n"
        L"Architecture: {}\n"
        L"Build configuration: {}\n"
        L"Language standard: {}\n"
        L"MathLib Check ||(3, 4, 0)||: {} (Squared: {})",
        GetArchitecture(),
        GetBuildConfig(),
        GetCppStandard(),
        length,
        lengthSq);

    OutputDebugStringW((message + L"\n").c_str());

    const int msgResult = MessageBoxW(
        nullptr,
        message.c_str(),
        L"Graphics Engineering Lab",
        MB_OK | MB_ICONINFORMATION);

    if (msgResult == 0)
    {
        const DWORD lastError = GetLastError();
        const std::wstring errorMsg = std::format(
            L"[GraphicsLab] ERROR: MessageBoxW failed with Win32 error code {}.\n",
            lastError);

        OutputDebugStringW(errorMsg.c_str());
        return static_cast<int>(lastError != 0 ? lastError : 1);
    }

    return 0;
}
