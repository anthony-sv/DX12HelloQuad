// =============================================================================
// RootSignature.cpp — Root signature creation
// =============================================================================

#include "RootSignature.hpp"

// =============================================================================
// Constructor
// =============================================================================
RootSignature::RootSignature(ID3D12Device* device) {
    // ---- Define the root signature layout -----------------------------------
    // For the Hello Quad demo: no root parameters (no CBVs, SRVs, UAVs).
    // The only flag we set is ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT, which is
    // required when vertex/index buffers are fed via the IA stage (IASetVertexBuffers
    // / IASetIndexBuffer). Omitting this flag would prevent those calls.
    //
    // Design note: In a real renderer you would add root parameters here for:
    //   • Per-object transform matrices (root constants or root CBV)
    //   • Material textures (descriptor table pointing to SRV heap)
    //   • Per-frame camera data (root CBV)

    D3D12_ROOT_SIGNATURE_DESC rsDesc{};
    rsDesc.NumParameters     = 0u;       // No root parameters
    rsDesc.pParameters       = nullptr;
    rsDesc.NumStaticSamplers = 0u;       // No static samplers either
    rsDesc.pStaticSamplers   = nullptr;
    rsDesc.Flags             =
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        // This flag costs nothing (it is the default expectation for DX12
        // graphics pipelines) but must be set explicitly to permit IA input.

    // ---- Serialise the description into a binary blob -----------------------
    // D3D12SerializeRootSignature converts the descriptor struct into an
    // opaque blob that CreateRootSignature can consume. The "Version_1" suffix
    // means we use root signature format 1.0; "1_1" adds descriptor volatility
    // hints for driver optimisation but is overkill for this demo.
    ComPtr<ID3DBlob> serialised;
    ComPtr<ID3DBlob> errorBlob;

    const HRESULT hr = ::D3D12SerializeRootSignature(
        &rsDesc,
        D3D_ROOT_SIGNATURE_VERSION_1,
        &serialised,
        &errorBlob
    );

    if (FAILED(hr)) {
        // The error blob carries a human-readable description of what went wrong.
        const std::string errMsg = errorBlob
            ? std::string(static_cast<const char*>(errorBlob->GetBufferPointer()),
                          errorBlob->GetBufferSize())
            : std::format("(HRESULT 0x{:08X})", static_cast<uint32_t>(hr));
        throw DX12Exception(hr, std::format("D3D12SerializeRootSignature: {}", errMsg));
    }

    ThrowIfFailed(
        device->CreateRootSignature(
            0u,                             // NodeMask: single-GPU
            serialised->GetBufferPointer(),
            serialised->GetBufferSize(),
            IID_PPV_ARGS(&m_rootSignature)
        ),
        "CreateRootSignature"
    );
}
