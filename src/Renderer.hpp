#pragma once
// =============================================================================
// Renderer.hpp
//
// Orchestrates all Direct3D 12 subsystems to produce a rendered frame.
//
// Architecture
// ------------
//   The Renderer owns:
//     • DX12Device     — adapter, device, factory
//     • CommandQueue   — direct queue + GPU sync
//     • SwapChain      — back buffers + presentation
//     • RootSignature  — empty RS (no resources bound)
//     • Shader(s)      — compiled HLSL bytecode
//     • PipelineState  — compiled, immutable GPU pipeline
//     • GpuBuffer(s)   — vertex and index buffers
//
//   Per-frame, the Renderer:
//     1. Queries which back buffer is current.
//     2. Waits for that frame's command allocator to be free.
//     3. Records draw commands.
//     4. Submits and presents.
//
//   The Renderer also implements IWindowCallback so it can respond to
//   resize events without the Application needing to coordinate between
//   the Window and Renderer manually.
//
// Triple-Buffering Frame Context
// --------------------------------
//   To avoid stalling the CPU while the GPU renders, we maintain k_frameCount
//   (3) independent FrameContexts, each with its own CommandAllocator.
//
//   A CommandAllocator cannot be Reset() while the GPU is still reading from
//   it. We fence-protect each frame:
//     • Before using frame N's allocator, wait for frame N's fence value.
//     • After submitting frame N, signal a new fence value for frame N.
//
//   This guarantees that by the time we recycle frame N's allocator, the GPU
//   has finished everything recorded into it three frames ago.
// =============================================================================

#include "DX12Common.hpp"
#include "Window.hpp"
#include "DX12Device.hpp"
#include "CommandQueue.hpp"
#include "SwapChain.hpp"
#include "RootSignature.hpp"
#include "Shader.hpp"
#include "GpuBuffer.hpp"
#include "PipelineState.hpp"

class Renderer : public IWindowCallback {
public:
    // -------------------------------------------------------------------------
    // Construction / Destruction
    // -------------------------------------------------------------------------

    /// Initialise all D3D12 resources.
    /// @param hwnd    Window to render into.
    /// @param width   Initial client width.
    /// @param height  Initial client height.
    /// @throws DX12Exception on any D3D12 failure.
    Renderer(HWND hwnd, uint32_t width, uint32_t height);

    /// Flush the GPU before releasing all resources.
    ~Renderer();

    Renderer(const Renderer&)            = delete;
    Renderer& operator=(const Renderer&) = delete;

    // -------------------------------------------------------------------------
    // Render Loop
    // -------------------------------------------------------------------------

    /// Render one frame:
    ///   • Wait for the next available frame context.
    ///   • Record render commands.
    ///   • Submit, present, advance the frame index.
    void RenderFrame();

    // -------------------------------------------------------------------------
    // IWindowCallback — Window events
    // -------------------------------------------------------------------------

    void OnResize(uint32_t newWidth, uint32_t newHeight) override;
    void OnKeyDown(uint32_t /*vkCode*/) override {}   // Unused in this demo
    void OnKeyUp(uint32_t /*vkCode*/)   override {}

private:
    // -------------------------------------------------------------------------
    // Initialisation Helpers
    // -------------------------------------------------------------------------

    /// Create command allocators and command list.
    void InitCommandObjects();

    /// Compile shaders, create root signature and PSO.
    void InitPipeline();

    /// Create vertex and index buffers and upload quad geometry to the GPU.
    void InitGeometry();

    /// Update viewport and scissor rect to match current dimensions.
    void UpdateViewportScissor();

    // -------------------------------------------------------------------------
    // Per-Frame Helpers
    // -------------------------------------------------------------------------

    /// Record all draw commands for the current frame into m_cmdList.
    void RecordCommands(uint32_t backBufferIndex);

    // -------------------------------------------------------------------------
    // Frame Context
    // -------------------------------------------------------------------------

    /// One FrameContext per back buffer (k_frameCount total).
    /// This is the key data structure for triple-buffered GPU sync:
    ///   commandAllocator — records GPU commands; cannot be reset while GPU reads it
    ///   fenceValue       — GPU must reach this value before we can reuse this context
    struct FrameContext {
        ComPtr<ID3D12CommandAllocator> commandAllocator;
        uint64_t                       fenceValue = 0u;
    };

    // -------------------------------------------------------------------------
    // D3D12 Subsystems
    // -------------------------------------------------------------------------

    std::unique_ptr<DX12Device>            m_device;
    std::unique_ptr<CommandQueue>          m_commandQueue;
    std::unique_ptr<SwapChain>             m_swapChain;
    std::unique_ptr<RootSignature>         m_rootSignature;
    std::unique_ptr<GraphicsPipelineState> m_pso;
    std::unique_ptr<GpuBuffer>             m_vertexBuffer;
    std::unique_ptr<GpuBuffer>             m_indexBuffer;

    // -------------------------------------------------------------------------
    // Command Recording
    // -------------------------------------------------------------------------

    std::array<FrameContext, k_frameCount> m_frameContexts;
    ComPtr<ID3D12GraphicsCommandList>      m_cmdList;

    // Views constructed from the GPU buffers.
    // Stored here so we don't reconstruct them every frame.
    D3D12_VERTEX_BUFFER_VIEW m_vbView{};
    D3D12_INDEX_BUFFER_VIEW  m_ibView{};
    UINT                     m_indexCount = 0u;

    // -------------------------------------------------------------------------
    // Viewport / Scissor
    // -------------------------------------------------------------------------

    D3D12_VIEWPORT m_viewport{};
    D3D12_RECT     m_scissorRect{};

    uint32_t m_width  = 0u;
    uint32_t m_height = 0u;
    // Frame index is driven by SwapChain::GetCurrentBackBufferIndex() — DXGI
    // owns the back-buffer rotation, so we always query it rather than counting ourselves.
};
