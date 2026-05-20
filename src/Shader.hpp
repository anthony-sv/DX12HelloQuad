#pragma once
// =============================================================================
// Shader.hpp
//
// Compiles HLSL source code at runtime and exposes the resulting bytecode.
//
// Why Runtime Compilation?
// ------------------------
//   Offline compilation with dxc.exe is preferred for shipping titles (faster
//   startup, smaller deliverables, Shader Model 6.x support). However, for a
//   self-contained demo where we embed HLSL as a string literal, runtime
//   compilation via D3DCompile() is the simplest approach:
//     • No asset pipeline or build step required
//     • Works immediately from Visual Studio F5
//     • D3DCompile supports HLSL Shader Model 5.1, which is fully valid for D3D12
//
//   In production you would replace this class with an asset loader that reads
//   pre-compiled DXIL/DXBC blobs from disk.
//
// D3DCompile API
// --------------
//   D3DCompile compiles HLSL text into DXBC (DirectX Bytecode) — the binary
//   format understood by DX12 drivers.
//
//   Key parameters:
//     pSrcData   : pointer to the HLSL source (char array)
//     SrcDataSize: number of bytes (NOT the null-terminator count)
//     pEntrypoint: the name of the HLSL function to compile (e.g. "VSMain")
//     pTarget    : shader profile (e.g. "vs_5_1", "ps_5_1")
//
//   The "5_1" suffix means Shader Model 5.1, the last model supported by
//   d3dcompiler.dll. For SM 6.x you need DXC (dxcompiler.dll).
// =============================================================================

#include "DX12Common.hpp"

class Shader {
public:
    // -------------------------------------------------------------------------
    // Types
    // -------------------------------------------------------------------------

    enum class Stage {
        Vertex, ///< Vertex shader — executed once per vertex
        Pixel,  ///< Pixel (fragment) shader — executed once per rasterised pixel
    };

    // -------------------------------------------------------------------------
    // Construction
    // -------------------------------------------------------------------------

    /// Compile HLSL source at runtime.
    ///
    /// @param hlslSource  Null-terminated HLSL source code string.
    /// @param entryPoint  Name of the shader entry-point function.
    /// @param stage       Shader stage (Vertex or Pixel).
    ///
    /// @throws DX12Exception if compilation fails (error log is included in the
    ///         exception message so you can see exactly which line failed).
    Shader(std::string_view hlslSource, std::string_view entryPoint, Stage stage);

    ~Shader() = default;

    Shader(const Shader&)            = delete;
    Shader& operator=(const Shader&) = delete;

    Shader(Shader&&)            = default;
    Shader& operator=(Shader&&) = default;

    // -------------------------------------------------------------------------
    // Accessors
    // -------------------------------------------------------------------------

    /// D3D12_SHADER_BYTECODE points into the compiled blob.
    /// The Shader object must stay alive as long as the PSO that references it.
    [[nodiscard]] D3D12_SHADER_BYTECODE GetBytecode() const noexcept;

private:
    /// Maps Stage to the "target profile" string expected by D3DCompile.
    static constexpr std::string_view StageToProfile(Stage stage) noexcept {
        return stage == Stage::Vertex ? "vs_5_1" : "ps_5_1";
    }

    ComPtr<ID3DBlob> m_blob; ///< Compiled bytecode — kept alive by ComPtr
};
