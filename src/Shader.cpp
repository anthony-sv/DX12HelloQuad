// =============================================================================
// Shader.cpp — HLSL runtime compilation
// =============================================================================

#include "Shader.hpp"

// =============================================================================
// Embedded HLSL Source
// =============================================================================
//
// Both the vertex shader and pixel shader live in the same HLSL file because
// they share the VSInput/VSOutput struct definitions.
//
// Why embed HLSL in the .cpp instead of a separate .hlsl file?
//   → Self-contained demo: one executable, no loose files to deploy.
//   → The shader is short enough that embedding does not harm readability.
//   A production renderer would load pre-compiled DXIL blobs from disk.
//
// Raw string literal R"HLSL(...)HLSL" lets us write multi-line strings
// without escaping quotes or newlines — a C++11 feature that is perfect
// for embedded DSL (Domain Specific Language) code.
// =============================================================================

static constexpr char k_quadHLSL[] = R"HLSL(
// ============================================================
// DX12HelloQuad — Quad.hlsl
//
// A simple vertex-coloured quad shader.
// No textures, no constant buffers, no lighting.
// The goal is to prove the DX12 pipeline is working end-to-end.
// ============================================================

// --- Vertex Input Layout ---
// This must match the D3D12_INPUT_ELEMENT_DESC array in PipelineState.cpp.
// HLSL semantics (POSITION, COLOR) are matched against the "SemanticName"
// field in D3D12_INPUT_ELEMENT_DESC at pipeline creation time.
struct VSInput {
    float3 position : POSITION;  // Model-space vertex position
    float4 color    : COLOR;     // Per-vertex RGBA colour
};

// --- Vertex → Pixel Interpolants ---
// The GPU rasteriser linearly interpolates these values across each triangle.
// SV_Position is a system-value semantic that must be set by the vertex shader;
// it provides clip-space coordinates for rasterisation.
struct VSOutput {
    float4 positionCS : SV_Position;  // Clip-space position (required)
    float4 color      : COLOR;        // Interpolated per-pixel colour
};

// --- Vertex Shader ---
// "VSMain" is our chosen entry point (see Shader construction in Renderer.cpp).
//
// For this demo, vertices are already provided in NDC (Normalized Device
// Coordinates):  x ∈ [-1, +1], y ∈ [-1, +1], z ∈ [0, +1].
// The GPU rasteriser expects clip-space coordinates, where NDC is obtained by
// dividing by w. Since w=1.0f here, NDC == clip-space, so no transform needed.
//
// In a real renderer you would multiply by:
//   World × View × Projection  (passed via a constant buffer)
VSOutput VSMain(VSInput input) {
    VSOutput output;
    output.positionCS = float4(input.position, 1.0f); // xyz in NDC, w = 1
    output.color      = input.color;
    return output;
}

// --- Pixel Shader ---
// Called once per rasterised pixel. Receives linearly-interpolated VSOutput.
// SV_Target is the render-target output semantic.
// We just pass the interpolated colour straight through — the GPU blends
// the four corner colours across the quad automatically.
float4 PSMain(VSOutput input) : SV_Target {
    return input.color;
}
)HLSL";

// =============================================================================
// Constructor
// =============================================================================
Shader::Shader(std::string_view hlslSource, std::string_view entryPoint, Stage stage) {
    // Compile flags:
    //   D3DCOMPILE_ENABLE_STRICTNESS — reject deprecated syntax; good practice
    //   D3DCOMPILE_DEBUG             — embed debug info in Debug builds
    //   D3DCOMPILE_SKIP_OPTIMIZATION — disable optimiser in Debug for step-through
    //   D3DCOMPILE_OPTIMIZATION_LEVEL3 — maximum optimisation in Release

#ifdef DX12_ENABLE_DEBUG_LAYER
    constexpr UINT k_compileFlags =
        D3DCOMPILE_ENABLE_STRICTNESS |
        D3DCOMPILE_DEBUG             |
        D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    constexpr UINT k_compileFlags =
        D3DCOMPILE_ENABLE_STRICTNESS |
        D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

    ComPtr<ID3DBlob> errorBlob;

    const HRESULT hr = ::D3DCompile(
        hlslSource.data(),          // Pointer to HLSL source text
        hlslSource.size(),          // Length in bytes (no null terminator)
        nullptr,                    // Optional source file name (for error messages)
        nullptr,                    // No #define macros
        nullptr,                    // No #include handler (no #include in our shaders)
        entryPoint.data(),          // Entry point function name
        StageToProfile(stage).data(), // Target profile: "vs_5_1" or "ps_5_1"
        k_compileFlags,
        0u,                         // Effect compile flags (not applicable here)
        &m_blob,
        &errorBlob
    );

    if (FAILED(hr)) {
        // Extract the compiler's error/warning log from the error blob.
        // This typically includes file, line number, and a description like:
        //   "error X3000: syntax error: unexpected token ';'"
        const std::string errMsg = errorBlob
            ? std::string(static_cast<const char*>(errorBlob->GetBufferPointer()),
                          errorBlob->GetBufferSize())
            : "(no error details)";

        throw DX12Exception(
            hr,
            std::format("D3DCompile [{}]: {}", entryPoint, errMsg)
        );
    }

    // Even on success, D3DCompile may write warnings into errorBlob.
    if (errorBlob && errorBlob->GetBufferSize() > 0) {
        std::println("[Shader] Warning for '{}': {}",
                     entryPoint,
                     std::string_view(
                         static_cast<const char*>(errorBlob->GetBufferPointer()),
                         errorBlob->GetBufferSize()));
    }
}

// =============================================================================
// GetBytecode
// =============================================================================
D3D12_SHADER_BYTECODE Shader::GetBytecode() const noexcept {
    return {
        .pShaderBytecode = m_blob->GetBufferPointer(),
        .BytecodeLength  = m_blob->GetBufferSize()
    };
}

// =============================================================================
// GetQuadHLSL — File-scoped accessor for the embedded shader source
// =============================================================================
// We expose this as a free function so Renderer.cpp can retrieve the shared
// HLSL source without it leaking into a header.
[[nodiscard]] std::string_view GetQuadHLSL() noexcept { return k_quadHLSL; }
