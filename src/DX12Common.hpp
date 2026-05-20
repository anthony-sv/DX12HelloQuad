#pragma once
// =============================================================================
// DX12Common.hpp
//
// Foundation header included by every subsystem in this project.
//
// Purpose
// -------
//   • Centralise Windows/DirectX/STL includes so they appear once.
//   • Define the error-handling contract (ThrowIfFailed, DX12Exception).
//   • Expose project-wide constants (frame count, back-buffer format).
//   • Provide a handful of lightweight geometry helpers (resource barriers).
//
// Design note
// -----------
//   A single "fat" common header is acceptable for a self-contained demo.
//   In a production engine you would split it into per-subsystem precompiled
//   headers and use explicit forward declarations to minimise build times.
// =============================================================================

// ---- Windows and COM includes -----------------------------------------------
// These macros MUST be defined before windows.h or they have no effect.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN   // Exclude rarely-used subsystems (OLE, RPC, …)
#endif
#ifndef NOMINMAX
#define NOMINMAX              // Prevent min/max macros from shadowing std::min/max
#endif

#include <windows.h>          // Core Win32 API (HWND, HRESULT, …)
#include <wrl/client.h>       // Microsoft::WRL::ComPtr — RAII smart pointer for COM

// ---- DirectX 12 / DXGI -------------------------------------------------------
#include <d3d12.h>            // Core Direct3D 12 API
#include <dxgi1_6.h>          // IDXGIFactory7, IDXGIAdapter4, IDXGISwapChain4 (DXGI 1.6)
#include <d3dcompiler.h>      // D3DCompile() — runtime HLSL compilation

// ---- C++ Standard Library ---------------------------------------------------
#include <array>
#include <cassert>
#include <cstddef>            // std::byte, std::size_t
#include <cstdint>
#include <expected>           // std::expected<T, E>  — C++23
#include <format>             // std::format()         — C++20
#include <memory>             // std::unique_ptr
#include <mutex>
#include <print>              // std::println()        — C++23
#include <span>               // std::span<T>          — C++20
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// =============================================================================
// Convenience alias
// =============================================================================

// Bring ComPtr into the project namespace so every .cpp doesn't have to
// write Microsoft::WRL::ComPtr<T>. ComPtr is DX12's primary RAII handle:
//   - Calls AddRef() on copy/assignment
//   - Calls Release() on destruction
//   - Provides Get(), GetAddressOf(), ReleaseAndGetAddressOf() helpers
using Microsoft::WRL::ComPtr;

// =============================================================================
// Error Handling
// =============================================================================
//
// Direct3D 12 functions return HRESULT, a 32-bit signed integer where:
//   - Bit 31 clear  → success  (SUCCEEDED(hr) == true)
//   - Bit 31 set    → failure  (FAILED(hr) == true)
//
// Strategy for this project:
//   • Initialization failures throw DX12Exception — you cannot recover if the
//     GPU device or swap chain cannot be created.
//   • Per-frame operations use ThrowIfFailed, since a mid-frame GPU error is
//     also fatal in a demo context.
//   • std::expected<T, std::string> is used where "soft" failure makes sense
//     (e.g. optional feature detection).
// =============================================================================

/// Typed exception carrying an HRESULT and a human-readable description.
class DX12Exception final : public std::runtime_error {
public:
    explicit DX12Exception(HRESULT hr, std::string_view context = "")
        : std::runtime_error(BuildMessage(hr, context))
        , m_hr(hr)
    {}

    /// The raw HRESULT for callers that need to branch on specific error codes.
    [[nodiscard]] HRESULT GetErrorCode() const noexcept { return m_hr; }

private:
    static std::string BuildMessage(HRESULT hr, std::string_view context) {
        // FormatMessage() translates an HRESULT / Win32 error code into
        // a localised, human-readable string (e.g. "The parameter is incorrect").
        char* msgBuf = nullptr;
        const DWORD msgLen = ::FormatMessageA(
            FORMAT_MESSAGE_ALLOCATE_BUFFER |
            FORMAT_MESSAGE_FROM_SYSTEM     |
            FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr,
            static_cast<DWORD>(hr),
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            reinterpret_cast<LPSTR>(&msgBuf),
            0, nullptr
        );

        std::string msg;
        if (msgLen > 0 && msgBuf) {
            msg.assign(msgBuf, msgLen);
            ::LocalFree(msgBuf);
            // Strip the trailing "\r\n" that FormatMessage often appends.
            while (!msg.empty() && (msg.back() == '\r' || msg.back() == '\n'))
                msg.pop_back();
        } else {
            msg = std::format("(HRESULT 0x{:08X})", static_cast<uint32_t>(hr));
        }

        if (context.empty()) return msg;
        return std::format("[{}] {}", context, msg);
    }

    HRESULT m_hr;
};

/// Check `hr` and throw DX12Exception if it represents a failure.
///
/// Typical usage:
///   ThrowIfFailed(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)),
///                 "CreateCommandQueue");
inline void ThrowIfFailed(HRESULT hr, std::string_view context = "") {
    if (FAILED(hr)) {
        throw DX12Exception(hr, context);
    }
}

// =============================================================================
// Resource Barrier Helpers
// =============================================================================
//
// A resource barrier is an explicit CPU → GPU notification that a resource
// is about to change its usage. The D3D12 runtime (and the driver) need this
// to insert the correct cache flushes and memory hazard protection.
//
// The most common barrier type is a "transition barrier" which moves a
// resource between two states, e.g.:
//   RENDER_TARGET → PRESENT      (before calling IDXGISwapChain::Present)
//   PRESENT       → RENDER_TARGET (at the start of a new frame)
// =============================================================================

/// Build a D3D12_RESOURCE_BARRIER for a single subresource state transition.
///
/// @param resource     The resource to transition.
/// @param before       The state the resource is in RIGHT NOW.
/// @param after        The state the resource should be in AFTER the barrier.
/// @param subresource  Which subresource (default = all).
[[nodiscard]] inline D3D12_RESOURCE_BARRIER MakeTransitionBarrier(
    ID3D12Resource*       resource,
    D3D12_RESOURCE_STATES before,
    D3D12_RESOURCE_STATES after,
    UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES) noexcept
{
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags                  = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource   = resource;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter  = after;
    barrier.Transition.Subresource = subresource;
    return barrier;
}

// =============================================================================
// Project-Wide Constants
// =============================================================================

/// Number of frames that can overlap on the GPU ("frames in flight").
///
/// Triple-buffering (3) is the industry sweet spot:
///   • CPU can prepare frame N+1 while GPU renders frame N  → no CPU stall.
///   • At most two pending frames deep                      → bounded latency.
///   • Three back buffers fit in the DXGI swap chain.
inline constexpr uint32_t k_frameCount = 3u;

/// Back-buffer pixel format.
/// R8G8B8A8_UNORM is 8 bits per channel, linear (not sRGB-encoded by the HW).
/// It is the most universally supported SDR format and works on all DX12 GPUs.
inline constexpr DXGI_FORMAT k_backBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
