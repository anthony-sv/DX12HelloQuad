#pragma once
// =============================================================================
// GpuBuffer.hpp
//
// Manages a GPU-resident buffer (vertex buffer, index buffer, or any raw data).
//
// D3D12 Resource Upload Pattern
// ==============================
//   GPU-resident resources live in "DEFAULT heap" memory — fast GPU VRAM that
//   the CPU cannot write to directly. To initialise a DEFAULT heap resource,
//   you must go through an "UPLOAD heap" — a staging buffer in write-combined
//   CPU-visible memory (slower for the GPU, but writable from the CPU).
//
//   Steps:
//     1. Allocate an UPLOAD heap resource large enough for your data.
//     2. Map it (get a CPU pointer), memcpy your data, unmap it.
//     3. Allocate a DEFAULT heap resource (the final GPU-side buffer).
//     4. Record CopyBufferRegion() in a command list: UPLOAD → DEFAULT.
//     5. Record a resource barrier: COPY_DEST → VERTEX_AND_CONSTANT_BUFFER.
//     6. Close and execute the command list.
//     7. Fence-wait until the GPU finishes the copy.
//     8. Release the UPLOAD heap resource (it's no longer needed).
//
//   GpuBuffer::Upload() encapsulates steps 1–5. Steps 6–8 are the caller's
//   responsibility because multiple uploads can share a single command list.
//
// Ownership and Lifetime
// ----------------------
//   - The upload buffer (step 1) must stay alive until the GPU finishes the
//     copy. Call ReleaseUploadBuffer() AFTER WaitForFenceValue().
//   - The GPU buffer (step 3) stays alive for the lifetime of GpuBuffer.
//
// View Helpers
// ------------
//   Rather than baking stride/format into GpuBuffer (which would conflate
//   geometry knowledge with memory management), we provide free functions:
//   MakeVertexBufferView() and MakeIndexBufferView() that the caller
//   uses with the appropriate parameters.
// =============================================================================

#include "DX12Common.hpp"

class GpuBuffer {
public:
    // -------------------------------------------------------------------------
    // Factory
    // -------------------------------------------------------------------------

    /// Upload CPU data to a GPU-side DEFAULT heap buffer.
    ///
    /// Records the copy command into `cmdList`. The caller must:
    ///   1. Close and execute `cmdList` on a command queue.
    ///   2. Wait for the fence value returned by ExecuteCommandList().
    ///   3. Call ReleaseUploadBuffer() on this object.
    ///
    /// @param device   D3D12 device for resource creation.
    /// @param cmdList  Open (recording) command list.
    /// @param data     Span over the bytes to upload.
    ///
    /// @throws DX12Exception on any D3D12 failure.
    [[nodiscard]] static GpuBuffer Upload(
        ID3D12Device*              device,
        ID3D12GraphicsCommandList* cmdList,
        std::span<const std::byte> data
    );

    // Default-constructible for use in aggregates; an empty GpuBuffer is not valid.
    GpuBuffer() = default;

    ~GpuBuffer() = default;

    GpuBuffer(const GpuBuffer&)            = delete;
    GpuBuffer& operator=(const GpuBuffer&) = delete;

    GpuBuffer(GpuBuffer&&)            = default;
    GpuBuffer& operator=(GpuBuffer&&) = default;

    // -------------------------------------------------------------------------
    // Lifetime Management
    // -------------------------------------------------------------------------

    /// Release the temporary upload-heap staging buffer.
    /// Call this after the GPU copy is confirmed complete (fence waited).
    void ReleaseUploadBuffer() noexcept { m_uploadBuffer.Reset(); }

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    [[nodiscard]] ID3D12Resource*          GetResource()       const noexcept { return m_resource.Get(); }
    [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS GetGpuVirtualAddress() const noexcept;
    [[nodiscard]] UINT64                   GetByteSize()       const noexcept { return m_byteSize; }
    [[nodiscard]] bool                     IsValid()           const noexcept { return m_resource != nullptr; }

private:
    ComPtr<ID3D12Resource> m_resource;      ///< GPU-side DEFAULT heap buffer
    ComPtr<ID3D12Resource> m_uploadBuffer;  ///< Temporary CPU→GPU staging buffer
    UINT64                 m_byteSize = 0u;
};

// =============================================================================
// View Factory Free Functions
// =============================================================================
// These are intentionally NOT methods on GpuBuffer: a buffer has no intrinsic
// knowledge of whether it's a vertex buffer or index buffer. The caller provides
// the stride / format, keeping concerns separated.

/// Construct a D3D12_VERTEX_BUFFER_VIEW that points into `buffer`.
/// @param strideInBytes  sizeof(Vertex) for your specific vertex type.
[[nodiscard]] inline D3D12_VERTEX_BUFFER_VIEW
MakeVertexBufferView(const GpuBuffer& buffer, UINT strideInBytes) noexcept {
    return {
        .BufferLocation = buffer.GetGpuVirtualAddress(),
        .SizeInBytes    = static_cast<UINT>(buffer.GetByteSize()),
        .StrideInBytes  = strideInBytes,
    };
}

/// Construct a D3D12_INDEX_BUFFER_VIEW that points into `buffer`.
/// @param format  DXGI_FORMAT_R16_UINT (uint16_t) or DXGI_FORMAT_R32_UINT (uint32_t).
[[nodiscard]] inline D3D12_INDEX_BUFFER_VIEW
MakeIndexBufferView(const GpuBuffer& buffer, DXGI_FORMAT format) noexcept {
    return {
        .BufferLocation = buffer.GetGpuVirtualAddress(),
        .SizeInBytes    = static_cast<UINT>(buffer.GetByteSize()),
        .Format         = format,
    };
}
