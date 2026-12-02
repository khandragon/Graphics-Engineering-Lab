#include <Windows.h>
#include <format>
#include <string>
#include "Diagnostics.h"

namespace
{
    // Detect Architecture at compile time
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

    // Detect Build Configuration at compile time
    constexpr const wchar_t *GetBuildConfig()
    {
#if defined(_DEBUG)
        return L"Debug";
#else
        return L"Release";
#endif
    }

    // Detect C++ Standard at compile time (MSVC requires /Zc:__cplusplus, or check _MSVC_LANG)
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

    std::wstring message = std::format(
        L"Graphics Engineering Lab\n"
        L"Architecture: {}\n"
        L"Build configuration: {}\n"
        L"Language standard: {}",
        GetArchitecture(),
        GetBuildConfig(),
        GetCppStandard());

    OutputDebugStringW((message + L"\n").c_str());

    MessageBoxW(
        nullptr,
        message.c_str(),
        L"Graphics Engineering Lab",
        MB_OK | MB_ICONINFORMATION);

    return 0;
}
