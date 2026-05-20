#pragma once
// =============================================================================
// Application.hpp
//
// Top-level application class that owns the Window and the Renderer.
//
// Responsibilities
// ----------------
//   • Parse command-line arguments (none in this demo, but the pattern is here).
//   • Create the Window and Renderer in the correct order.
//   • Wire the Window's callback to the Renderer.
//   • Run the main loop: pump messages → render → repeat.
//   • Handle structured teardown on exit.
//
// Design: Facade / Composition Root
// ----------------------------------
//   Application is the "composition root" — it is the only place that knows
//   about both Window and Renderer simultaneously, so it can wire them together.
//   Neither class knows about the other.
//
//   The SOLID Open/Closed principle is honoured: to add a second render pass
//   or an ImGui overlay you subclass Renderer or compose a new object, not
//   modify Application.
// =============================================================================

#include "DX12Common.hpp"
#include "Window.hpp"
#include "Renderer.hpp"

class Application {
public:
    // -------------------------------------------------------------------------
    // Construction
    // -------------------------------------------------------------------------

    explicit Application();
    ~Application() = default;

    Application(const Application&)            = delete;
    Application& operator=(const Application&) = delete;

    // -------------------------------------------------------------------------
    // Entry Point
    // -------------------------------------------------------------------------

    /// Run the application main loop.
    /// @return Exit code (0 = success, non-zero = failure).
    [[nodiscard]] int Run();

private:
    // Initialisation is split from construction so we can catch and report
    // exceptions in Run() rather than letting them propagate through WinMain.
    void Init();

    // -------------------------------------------------------------------------
    // Data Members
    // -------------------------------------------------------------------------

    std::unique_ptr<Window>   m_window;
    std::unique_ptr<Renderer> m_renderer;
};
