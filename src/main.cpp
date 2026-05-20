// =============================================================================
// main.cpp — WinMain entry point
//
// Why WinMain instead of main()?
// --------------------------------
//   Windows GUI applications use WinMain as their entry point so the OS
//   creates them with subsystem:WINDOWS (no console window attached).
//   The CMakeLists.txt passes the WIN32 keyword to add_executable(), which
//   makes the linker look for WinMain rather than main.
//
//   Using a plain main() with subsystem:CONSOLE would attach an unwanted
//   console window alongside the graphics window. You can keep std::println
//   for debug output — it writes to stdout which can be redirected to a log
//   file or viewed in a debugger's output window even without a console.
//
// Note on _In_ / _In_opt_ SAL annotations
// -----------------------------------------
//   The parameters are decorated with SAL (Source Annotation Language) macros
//   (_In_, _In_opt_, etc.) as required by the Windows SDK header for WinMain.
//   They are no-ops at runtime; the static analyser (PREfast / OACR) uses them
//   to verify correct pointer usage across module boundaries.
// =============================================================================

#include "Application.hpp"

// =============================================================================
// WinMain
// =============================================================================
int WINAPI WinMain(
    _In_     HINSTANCE /*hInstance*/,     // Handle to this executable module
    _In_opt_ HINSTANCE /*hPrevInstance*/, // Always NULL in Win32 (Win16 legacy)
    _In_     LPSTR     /*lpCmdLine*/,     // Command-line string (ANSI, use GetCommandLineW for Unicode)
    _In_     int       /*nShowCmd*/)      // Initial window show state (SW_SHOWDEFAULT, etc.)
{
    // We do not use hInstance, hPrevInstance, lpCmdLine, or nShowCmd in this demo.
    // A production application might use nShowCmd to control SW_SHOWDEFAULT
    // vs. SW_SHOWMAXIMIZED, and lpCmdLine to parse configuration flags.

    try {
        Application app;
        return app.Run();
    } catch (const std::exception& e) {
        // Catch-all for anything that leaks out of Application::Run().
        // In practice this should never fire because Run() catches internally,
        // but defence-in-depth is good engineering practice.
        ::MessageBoxA(nullptr, e.what(), "Unhandled Exception", MB_OK | MB_ICONERROR);
        return EXIT_FAILURE;
    }
}
