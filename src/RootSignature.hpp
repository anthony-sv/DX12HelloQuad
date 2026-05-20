#pragma once
// =============================================================================
// RootSignature.hpp
//
// Wraps an ID3D12RootSignature — the descriptor of what GPU resources
// (constant buffers, textures, samplers) a shader pipeline can access.
//
// What is a Root Signature?
// -------------------------
//   Think of the root signature as a function prototype for your shaders:
//   it declares the *types* of inputs (CBVs, SRVs, UAVs, samplers, inline
//   constants) without binding the actual data. Binding happens per draw call.
//
//   Root signatures contain "root parameters", each one being either:
//     • Root constant   — up to 4KB of inline data (fastest, no indirection)
//     • Root descriptor — a GPU virtual address (one indirection)
//     • Descriptor table — a range of descriptors in a heap (one indirection
//                          for the table, N indirections for N descriptors)
//
//   For this demo, our quad shader uses NO resources (it samples no textures
//   and has no constant buffers). We create an *empty* root signature with
//   D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT to permit
//   using the Input Assembler stage (vertex/index buffers).
//
//   This is the minimum valid root signature for a draw call with vertex data.
// =============================================================================

#include "DX12Common.hpp"

class RootSignature {
public:
    // -------------------------------------------------------------------------
    // Construction
    // -------------------------------------------------------------------------

    /// Create an empty root signature that allows the Input Assembler.
    /// @throws DX12Exception on serialisation or creation failure.
    explicit RootSignature(ID3D12Device* device);

    ~RootSignature() = default;

    RootSignature(const RootSignature&)            = delete;
    RootSignature& operator=(const RootSignature&) = delete;

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    [[nodiscard]] ID3D12RootSignature* Get() const noexcept { return m_rootSignature.Get(); }

private:
    ComPtr<ID3D12RootSignature> m_rootSignature;
};
