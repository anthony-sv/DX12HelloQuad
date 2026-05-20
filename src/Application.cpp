// =============================================================================
// Application.cpp — Application lifecycle management
// =============================================================================

#include "Application.hpp"

// =============================================================================
// Constructor
// =============================================================================
Application::Application() {
    // Construction is lightweight. Heavy initialisation (device creation,
    // asset loading) happens in Init(), called from Run(), so exceptions
    // surface with full context rather than being thrown from a constructor.
}

// =============================================================================
// Init
// =============================================================================
void Application::Init() {
    // ---- Create Window ------------------------------------------------------
    // The window must exist before the swap chain because swap chain creation
    // requires a valid HWND to render into.
    m_window = std::make_unique<Window>(Window::Desc{
        .title  = L"DX12 Hello Quad — C++23",
        .width  = 1280u,
        .height =  720u,
    });

    // ---- Create Renderer ----------------------------------------------------
    // The Renderer creates the D3D12 device, command queue, swap chain, and
    // all pipeline resources. This is the heaviest part of initialisation.
    m_renderer = std::make_unique<Renderer>(
        m_window->GetHandle(),
        m_window->GetWidth(),
        m_window->GetHeight()
    );

    // ---- Wire the Window callback to the Renderer ---------------------------
    // The Window calls OnResize / OnKeyDown / OnKeyUp on IWindowCallback.
    // The Renderer implements this interface, so we connect them here.
    // Neither class knew about the other until this line.
    m_window->SetCallback(m_renderer.get());
}

// =============================================================================
// Run
// =============================================================================
int Application::Run() {
    try {
        Init();
    } catch (const DX12Exception& e) {
        ::MessageBoxA(nullptr, e.what(), "D3D12 Initialisation Error", MB_OK | MB_ICONERROR);
        return static_cast<int>(e.GetErrorCode());
    } catch (const std::exception& e) {
        ::MessageBoxA(nullptr, e.what(), "Initialisation Error", MB_OK | MB_ICONERROR);
        return EXIT_FAILURE;
    }

    std::println("[Application] Entering main loop. Press Escape to exit.");

    // ---- Main Loop ----------------------------------------------------------
    // The canonical Windows/DX12 main loop:
    //   1. Pump all pending Win32 messages (resize, keyboard, close, etc.).
    //   2. If the user has not quit, render a frame.
    //   3. Repeat.
    //
    // There is no fixed time-step here: we render as fast as the GPU allows
    // (or as slow as V-Sync dictates). A production engine would pass a delta
    // time to the renderer's update step for physics / animation.
    while (m_window->ProcessMessages()) {
        try {
            m_renderer->RenderFrame();
        } catch (const DX12Exception& e) {
            std::println(stderr, "[Application] Fatal render error: {}", e.what());
            ::MessageBoxA(nullptr, e.what(), "D3D12 Runtime Error", MB_OK | MB_ICONERROR);
            return static_cast<int>(e.GetErrorCode());
        }
    }

    std::println("[Application] Exiting.");
    return EXIT_SUCCESS;
}
