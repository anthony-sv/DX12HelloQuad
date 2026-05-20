// =============================================================================
// GpuBuffer.cpp — GPU buffer resource creation and upload
// =============================================================================

#include "GpuBuffer.hpp"

// =============================================================================
// Helper: build a D3D12_RESOURCE_DESC for a buffer resource
// =============================================================================
// A buffer resource has Dimension=BUFFER, Width=byteSize, everything else
// at minimal values. This helper avoids repeating the verbose setup.
static D3D12_RESOURCE_DESC MakeBufferDesc(UINT64 byteSize) noexcept {
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension          = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Alignment          = 0u;            // 0 → use default (64KB for most buffers)
    desc.Width              = byteSize;
    desc.Height             = 1u;
    desc.DepthOrArraySize   = 1u;
    desc.MipLevels          = 1u;
    desc.Format             = DXGI_FORMAT_UNKNOWN; // Buffers have no pixel format
    desc.SampleDesc         = { 1u, 0u };          // No MSAA
    desc.Layout             = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; // Buffers are always row-major
    desc.Flags              = D3D12_RESOURCE_FLAG_NONE;
    return desc;
}

// =============================================================================
// GpuBuffer::Upload (static factory)
// =============================================================================
GpuBuffer GpuBuffer::Upload(
    ID3D12Device*              device,
    ID3D12GraphicsCommandList* cmdList,
    std::span<const std::byte> data)
{
    GpuBuffer result;
    result.m_byteSize = static_cast<UINT64>(data.size_bytes());

    const D3D12_RESOURCE_DESC bufferDesc = MakeBufferDesc(result.m_byteSize);

    // ---- Step 1: Create the final (DEFAULT heap) buffer ----------------------
    // D3D12_HEAP_TYPE_DEFAULT lives in dedicated GPU VRAM.
    // It cannot be mapped for CPU writes, so we need a staging buffer.
    {
        D3D12_HEAP_PROPERTIES defaultHeap{};
        defaultHeap.Type                 = D3D12_HEAP_TYPE_DEFAULT;
        defaultHeap.CPUPageProperty      = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        defaultHeap.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        defaultHeap.CreationNodeMask     = 1u;
        defaultHeap.VisibleNodeMask      = 1u;

        // Initial state COPY_DEST: the GPU will copy data into this resource.
        // After the copy we transition it to VERTEX_AND_CONSTANT_BUFFER or
        // INDEX_BUFFER (done at the call site, below).
        ThrowIfFailed(
            device->CreateCommittedResource(
                &defaultHeap,
                D3D12_HEAP_FLAG_NONE,
                &bufferDesc,
                D3D12_RESOURCE_STATE_COPY_DEST,   // Initial state
                nullptr,                           // No optimised clear value for buffers
                IID_PPV_ARGS(&result.m_resource)
            ),
            "CreateCommittedResource (DEFAULT heap buffer)"
        );
    }

    // ---- Step 2: Create the upload (staging) buffer -------------------------
    // D3D12_HEAP_TYPE_UPLOAD resides in write-combined memory visible to both
    // the CPU and GPU. It is mapped, filled from the CPU, then used as the
    // source for a GPU-side copy command.
    {
        D3D12_HEAP_PROPERTIES uploadHeap{};
        uploadHeap.Type                 = D3D12_HEAP_TYPE_UPLOAD;
        uploadHeap.CPUPageProperty      = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        uploadHeap.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        uploadHeap.CreationNodeMask     = 1u;
        uploadHeap.VisibleNodeMask      = 1u;

        // Upload resources must start in (and stay in) GENERIC_READ state.
        ThrowIfFailed(
            device->CreateCommittedResource(
                &uploadHeap,
                D3D12_HEAP_FLAG_NONE,
                &bufferDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ, // CPU can write, GPU can read
                nullptr,
                IID_PPV_ARGS(&result.m_uploadBuffer)
            ),
            "CreateCommittedResource (UPLOAD heap buffer)"
        );
    }

    // ---- Step 3: Map the upload buffer and copy CPU data into it ------------
    // Map() returns a CPU pointer to the upload buffer's backing memory.
    // The D3D12_RANGE { 0, 0 } tells the runtime we will NOT READ from the map
    // (write-only access), which can allow some driver optimisations.
    {
        void* mapped = nullptr;
        const D3D12_RANGE readRange{ 0u, 0u }; // No CPU-side read
        ThrowIfFailed(
            result.m_uploadBuffer->Map(0u, &readRange, &mapped),
            "Map upload buffer"
        );

        std::memcpy(mapped, data.data(), data.size_bytes());

        // Unmap with a written range that covers the whole buffer.
        // Passing nullptr = "I wrote everything" (equivalent to { 0, byteSize }).
        result.m_uploadBuffer->Unmap(0u, nullptr);
    }

    // ---- Step 4: Record the GPU copy command --------------------------------
    // CopyBufferRegion is a fast DMA copy from upload → default heap.
    // It is recorded into cmdList now and executed when the caller submits it.
    cmdList->CopyBufferRegion(
        result.m_resource.Get(),       // Destination: DEFAULT heap buffer
        0u,                            // Destination byte offset
        result.m_uploadBuffer.Get(),   // Source: UPLOAD heap buffer
        0u,                            // Source byte offset
        result.m_byteSize              // Number of bytes to copy
    );

    // ---- Step 5: Transition to a GPU-readable state -------------------------
    // After the copy, the resource must be in the correct read state.
    // We use the bitwise OR of VERTEX_AND_CONSTANT_BUFFER | INDEX_BUFFER so
    // the same GpuBuffer can serve as either a vertex buffer or an index buffer
    // without a second barrier. Both states are read-only and can be combined.
    //
    // Note: GPU-Based Validation (enabled in debug builds) WILL catch it if you
    // bind a resource as an index buffer while it is in
    // VERTEX_AND_CONSTANT_BUFFER-only state, so this combined state is essential.
    constexpr D3D12_RESOURCE_STATES k_finalState =
        D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER |
        D3D12_RESOURCE_STATE_INDEX_BUFFER;

    D3D12_RESOURCE_BARRIER barrier = MakeTransitionBarrier(
        result.m_resource.Get(),
        D3D12_RESOURCE_STATE_COPY_DEST,
        k_finalState
    );
    cmdList->ResourceBarrier(1u, &barrier);

    return result;
}

// =============================================================================
// GetGpuVirtualAddress
// =============================================================================
D3D12_GPU_VIRTUAL_ADDRESS GpuBuffer::GetGpuVirtualAddress() const noexcept {
    assert(m_resource && "GpuBuffer::GetGpuVirtualAddress called on empty buffer");
    return m_resource->GetGPUVirtualAddress();
}
