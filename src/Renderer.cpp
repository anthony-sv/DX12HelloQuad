// =============================================================================
// Renderer.cpp — Main D3D12 renderer implementation
// =============================================================================

#include "Renderer.hpp"

// =============================================================================
// Quad Geometry
// =============================================================================
//
// The quad is defined in NDC (Normalized Device Coordinates):
//   x ∈ [-1.0, +1.0]   left to right
//   y ∈ [-1.0, +1.0]   bottom to top  (DX12 convention: +y is up in NDC)
//   z = 0.0             in the centre of the depth range [0, 1]
//
// Each vertex has a position and an RGBA colour. The GPU rasteriser linearly
// interpolates the colour across each triangle, producing the classic
// multi-coloured gradient quad that has been the "hello world" of 3D graphics
// since the mid-1990s.
// =============================================================================

/// Raw vertex data matching the VSInput layout in our HLSL shader.
struct Vertex {
    float position[3]; // xyz in NDC space
    float color[4];    // rgba (each channel 0..1)
};

// Vertex indices (diagram, viewed from the front):
//
//   0 -------- 1
//   |        / |
//   |      /   |
//   |    /     |
//   |  /       |
//   3 -------- 2
//
//   0 = top-left     → Red    (1,0,0)
//   1 = top-right    → Green  (0,1,0)
//   2 = bottom-right → Blue   (0,0,1)
//   3 = bottom-left  → Yellow (1,1,0)

static constexpr std::array<Vertex, 4u> k_quadVertices = {{
    //        position              color (R, G, B, A)
    { { -0.5f,  0.5f, 0.0f }, { 1.0f, 0.0f, 0.0f, 1.0f } }, // 0: top-left,     Red
    { {  0.5f,  0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f, 1.0f } }, // 1: top-right,    Green
    { {  0.5f, -0.5f, 0.0f }, { 0.0f, 0.0f, 1.0f, 1.0f } }, // 2: bottom-right, Blue
    { { -0.5f, -0.5f, 0.0f }, { 1.0f, 1.0f, 0.0f, 1.0f } }, // 3: bottom-left,  Yellow
}};

// Two clockwise-wound triangles (DX12 default front-face = CW):
//   Triangle 0: 0 → 1 → 2  (top-left, top-right, bottom-right)
//   Triangle 1: 0 → 2 → 3  (top-left, bottom-right, bottom-left)
//
// Using uint16_t (R16_UINT) keeps the index buffer small (2 bytes per index).
// Switch to uint32_t (R32_UINT) only when you have more than 65535 vertices.
static constexpr std::array<uint16_t, 6u> k_quadIndices = {{
    0u, 1u, 2u,   // First triangle
    0u, 2u, 3u,   // Second triangle
}};

// Input layout tells DX12 how to interpret the raw bytes in the vertex buffer.
// MUST match the struct Vertex layout above AND the HLSL VSInput semantics.
static constexpr std::array<D3D12_INPUT_ELEMENT_DESC, 2u> k_inputLayout = {{
    // SemanticName, SemanticIndex, Format,             InputSlot, AlignedByteOffset,
    // InputSlotClass,                                  InstanceDataStepRate
    { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0,  0,
      D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12,  // 12 = offsetof(Vertex, color)
      D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
}};

// Forward declaration of the function that exposes the HLSL source (defined in Shader.cpp).
[[nodiscard]] std::string_view GetQuadHLSL() noexcept;

// =============================================================================
// Constructor
// =============================================================================
Renderer::Renderer(HWND hwnd, uint32_t width, uint32_t height)
    : m_width(width)
    , m_height(height)
{
    // Initialise subsystems in dependency order:
    //   Device → CommandQueue → SwapChain → Pipeline → Geometry

    m_device = std::make_unique<DX12Device>();

    m_commandQueue = std::make_unique<CommandQueue>(
        m_device->GetDevice(),
        D3D12_COMMAND_LIST_TYPE_DIRECT
    );

    m_swapChain = std::make_unique<SwapChain>(
        SwapChain::Desc{
            .hwnd    = hwnd,
            .factory = m_device->GetFactory(),
            .queue   = m_commandQueue->Get(),
            .width   = m_width,
            .height  = m_height,
        },
        m_device->GetDevice()
    );

    InitCommandObjects();
    InitPipeline();
    InitGeometry();
    UpdateViewportScissor();

    std::println("[Renderer] Initialised. Rendering {}x{}", m_width, m_height);
}

// =============================================================================
// Destructor
// =============================================================================
Renderer::~Renderer() {
    // Drain all in-flight GPU work before releasing COM objects.
    // If we let any ComPtr destruct while the GPU is still reading from the
    // resource, the driver will report live objects and may crash.
    if (m_commandQueue) {
        m_commandQueue->Flush();
    }
}

// =============================================================================
// InitCommandObjects
// =============================================================================
void Renderer::InitCommandObjects() {
    ID3D12Device* device = m_device->GetDevice();

    // Create one CommandAllocator per frame.
    // Each allocator maintains the GPU memory for one frame's recorded commands.
    // We cannot Reset() an allocator while the GPU is reading from it, so we
    // protect each with a fence value (see FrameContext.fenceValue).
    for (uint32_t i = 0; i < k_frameCount; ++i) {
        ThrowIfFailed(
            device->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                IID_PPV_ARGS(&m_frameContexts[i].commandAllocator)
            ),
            std::format("CreateCommandAllocator[{}]", i)
        );
    }

    // Create a SINGLE command list. Unlike allocators, the same command list
    // can be Reset() and reused every frame (as long as it is closed first).
    // We create it in the "recording" state using frame 0's allocator, then
    // immediately close it — it will be properly opened in RenderFrame().
    ThrowIfFailed(
        device->CreateCommandList(
            0u,                                          // NodeMask: single GPU
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            m_frameContexts[0].commandAllocator.Get(),   // Initial allocator
            nullptr,                                     // Initial PSO (none yet)
            IID_PPV_ARGS(&m_cmdList)
        ),
        "CreateCommandList"
    );

    // Close immediately — RenderFrame() will Reset() and re-open it.
    ThrowIfFailed(m_cmdList->Close(), "Initial CommandList Close");
}

// =============================================================================
// InitPipeline
// =============================================================================
void Renderer::InitPipeline() {
    ID3D12Device* device = m_device->GetDevice();

    m_rootSignature = std::make_unique<RootSignature>(device);

    // Compile both shader stages from the shared embedded HLSL source.
    const std::string_view hlsl = GetQuadHLSL();
    const Shader vs(hlsl, "VSMain", Shader::Stage::Vertex);
    const Shader ps(hlsl, "PSMain", Shader::Stage::Pixel);

    m_pso = std::make_unique<GraphicsPipelineState>(
        device,
        GraphicsPipelineState::Desc{
            .rootSignature = m_rootSignature->Get(),
            .vs            = vs.GetBytecode(),
            .ps            = ps.GetBytecode(),
            .inputLayout   = k_inputLayout,
            .rtvFormat     = k_backBufferFormat,
        }
    );

    std::println("[Renderer] Pipeline state created.");
}

// =============================================================================
// InitGeometry
// =============================================================================
void Renderer::InitGeometry() {
    ID3D12Device* device = m_device->GetDevice();

    // We need a command list to record the upload copy commands.
    // Reuse frame 0's allocator (it has never been submitted, so it's clean).
    auto& frameCtx = m_frameContexts[0];
    ThrowIfFailed(
        frameCtx.commandAllocator->Reset(),
        "CommandAllocator Reset (geometry upload)"
    );
    ThrowIfFailed(
        m_cmdList->Reset(frameCtx.commandAllocator.Get(), nullptr),
        "CommandList Reset (geometry upload)"
    );

    // ---- Upload vertex buffer -----------------------------------------------
    const auto vbData = std::as_bytes(std::span{ k_quadVertices });
    m_vertexBuffer = std::make_unique<GpuBuffer>(
        GpuBuffer::Upload(device, m_cmdList.Get(), vbData)
    );
    m_vbView = MakeVertexBufferView(*m_vertexBuffer, sizeof(Vertex));

    // ---- Upload index buffer ------------------------------------------------
    const auto ibData = std::as_bytes(std::span{ k_quadIndices });
    m_indexBuffer = std::make_unique<GpuBuffer>(
        GpuBuffer::Upload(device, m_cmdList.Get(), ibData)
    );
    m_ibView   = MakeIndexBufferView(*m_indexBuffer, DXGI_FORMAT_R16_UINT);
    m_indexCount = static_cast<UINT>(k_quadIndices.size());

    // ---- Submit and wait for the upload to complete ------------------------
    ThrowIfFailed(m_cmdList->Close(), "CommandList Close (geometry upload)");

    const uint64_t uploadFence = m_commandQueue->ExecuteCommandList(m_cmdList.Get());
    m_commandQueue->WaitForFenceValue(uploadFence);

    // Now that the GPU has finished copying, the upload staging buffers can go.
    m_vertexBuffer->ReleaseUploadBuffer();
    m_indexBuffer->ReleaseUploadBuffer();

    std::println("[Renderer] Geometry uploaded ({} vertices, {} indices).",
                 k_quadVertices.size(), k_quadIndices.size());
}

// =============================================================================
// UpdateViewportScissor
// =============================================================================
void Renderer::UpdateViewportScissor() {
    // The viewport defines the NDC → screen-space transformation.
    // It maps x ∈ [-1,+1], y ∈ [-1,+1] to the pixel rectangle below.
    m_viewport = {
        .TopLeftX = 0.0f,
        .TopLeftY = 0.0f,
        .Width    = static_cast<float>(m_width),
        .Height   = static_cast<float>(m_height),
        .MinDepth = 0.0f,  // Near plane maps to depth 0
        .MaxDepth = 1.0f,  // Far plane maps to depth 1
    };

    // The scissor rectangle clips rasterisation to a sub-region of the viewport.
    // Setting it to the full viewport disables any scissoring.
    m_scissorRect = {
        .left   = 0,
        .top    = 0,
        .right  = static_cast<LONG>(m_width),
        .bottom = static_cast<LONG>(m_height),
    };
}

// =============================================================================
// RenderFrame
// =============================================================================
void Renderer::RenderFrame() {
    // Which back buffer will we render into this frame?
    // MUST be called before recording commands so the commands target
    // the correct resource.
    const uint32_t backBufferIndex = m_swapChain->GetCurrentBackBufferIndex();

    // Wait for the previous use of this frame context to be done on the GPU.
    // (If this is frame 0 on the first iteration, fenceValue==0 and the wait
    // is a no-op because the GPU starts at completed value 0.)
    FrameContext& frameCtx = m_frameContexts[backBufferIndex];
    m_commandQueue->WaitForFenceValue(frameCtx.fenceValue);

    // Reset the allocator now that the GPU is done with it.
    // All command memory allocated from it is returned to the pool.
    ThrowIfFailed(
        frameCtx.commandAllocator->Reset(),
        "CommandAllocator::Reset"
    );

    // Reset the command list with the current PSO as the initial pipeline state.
    // This is an optimisation hint: the first SetPipelineState() call is free
    // if it matches the PSO passed here.
    ThrowIfFailed(
        m_cmdList->Reset(frameCtx.commandAllocator.Get(), m_pso->Get()),
        "CommandList::Reset"
    );

    RecordCommands(backBufferIndex);

    // Close before submission — an open command list cannot be executed.
    ThrowIfFailed(m_cmdList->Close(), "CommandList::Close");

    // Submit to the GPU and get back the fence value to wait on next cycle.
    frameCtx.fenceValue = m_commandQueue->ExecuteCommandList(m_cmdList.Get());

    // Present the rendered frame (vsync = true → 60 Hz cap).
    m_swapChain->Present(true);
}

// =============================================================================
// RecordCommands
// =============================================================================
void Renderer::RecordCommands(uint32_t backBufferIndex) {
    ID3D12GraphicsCommandList* cmd = m_cmdList.Get();

    // ---- Transition: PRESENT → RENDER_TARGET --------------------------------
    // The back buffer starts in PRESENT state (the display compositor is using it).
    // We must transition it to RENDER_TARGET before clearing or drawing into it.
    const D3D12_RESOURCE_BARRIER toRT = MakeTransitionBarrier(
        m_swapChain->GetBackBuffer(backBufferIndex),
        D3D12_RESOURCE_STATE_PRESENT,
        D3D12_RESOURCE_STATE_RENDER_TARGET
    );
    cmd->ResourceBarrier(1u, &toRT);

    // ---- Set Render Target ---------------------------------------------------
    // OMSetRenderTargets binds up to 8 colour RTVs and (optionally) a DSV.
    // We bind one RTV and no DSV (no depth testing in this demo).
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_swapChain->GetRTV(backBufferIndex);
    cmd->OMSetRenderTargets(1u, &rtv, FALSE, nullptr);

    // ---- Clear Render Target ------------------------------------------------
    // ClearRenderTargetView fills the entire back buffer with a solid colour.
    // Using a dark blue-grey background makes the coloured quad pop visually.
    static constexpr float k_clearColor[4] = { 0.10f, 0.12f, 0.15f, 1.0f };
    cmd->ClearRenderTargetView(rtv, k_clearColor, 0u, nullptr);

    // ---- Pipeline State & Root Signature ------------------------------------
    // SetPipelineState switches to our compiled PSO (shaders, blend, raster, etc.).
    // SetGraphicsRootSignature tells the GPU which resources the shaders expect.
    // Both calls are required before any draw call.
    cmd->SetPipelineState(m_pso->Get());
    cmd->SetGraphicsRootSignature(m_rootSignature->Get());

    // ---- Viewport & Scissor -------------------------------------------------
    // These are dynamic state in DX12 — they must be set every time the
    // command list is reset (they do NOT persist between command list recordings).
    cmd->RSSetViewports(1u, &m_viewport);
    cmd->RSSetScissorRects(1u, &m_scissorRect);

    // ---- Input Assembly (IA) ------------------------------------------------
    // IASetPrimitiveTopology: each set of 3 indices forms an independent triangle.
    // IASetVertexBuffers: bind our quad vertex buffer at input slot 0.
    // IASetIndexBuffer: bind our quad index buffer (uint16_t indices).
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->IASetVertexBuffers(0u, 1u, &m_vbView);
    cmd->IASetIndexBuffer(&m_ibView);

    // ---- Draw ---------------------------------------------------------------
    // DrawIndexedInstanced(IndexCountPerInstance, InstanceCount, StartIndex,
    //                      BaseVertexLocation, StartInstanceLocation)
    //
    //   6 indices → 2 triangles → 1 quad
    //   1 instance (no instancing in this demo)
    cmd->DrawIndexedInstanced(m_indexCount, 1u, 0u, 0, 0u);

    // ---- Transition: RENDER_TARGET → PRESENT --------------------------------
    // After drawing, transition back to PRESENT state so DXGI can display it.
    // Forgetting this barrier produces a debug-layer error and may cause tearing.
    const D3D12_RESOURCE_BARRIER toPresent = MakeTransitionBarrier(
        m_swapChain->GetBackBuffer(backBufferIndex),
        D3D12_RESOURCE_STATE_RENDER_TARGET,
        D3D12_RESOURCE_STATE_PRESENT
    );
    cmd->ResourceBarrier(1u, &toPresent);
}

// =============================================================================
// OnResize (IWindowCallback)
// =============================================================================
void Renderer::OnResize(uint32_t newWidth, uint32_t newHeight) {
    if (newWidth == m_width && newHeight == m_height) return;

    m_width  = newWidth;
    m_height = newHeight;

    // The GPU must be completely idle before we resize the swap chain.
    // If any command list is still reading from the back buffers, the
    // ResizeBuffers() call will fail with DXGI_ERROR_DEVICE_REMOVED or similar.
    m_commandQueue->Flush();

    // Reset all frame context fence values — after Flush() the GPU is idle,
    // so all previously-submitted work is guaranteed complete.
    for (auto& ctx : m_frameContexts) {
        ctx.fenceValue = 0u;
    }

    m_swapChain->Resize(m_device->GetDevice(), newWidth, newHeight);
    UpdateViewportScissor();

    std::println("[Renderer] Resized to {}x{}", newWidth, newHeight);
}
