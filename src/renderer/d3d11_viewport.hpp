#pragma once
#include "core/gcode.hpp"
#include "core/mesh.hpp"
#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <array>
#include <unordered_map>
#include <string>

namespace ms {
struct PreviewPalette {
    std::array<std::array<float,4>,static_cast<std::size_t>(GCodeFeature::Count)> colors{{
        {0.72f,0.76f,0.82f,1.00f},
        {1.00f,0.43f,0.18f,1.00f},
        {0.20f,0.67f,1.00f,1.00f},
        {0.25f,0.82f,0.45f,1.00f},
        {0.69f,0.43f,0.96f,1.00f},
        {1.00f,0.82f,0.20f,1.00f},
        {0.20f,0.88f,0.88f,1.00f},
        {0.78f,0.48f,0.88f,1.00f},
        {1.00f,0.30f,0.56f,1.00f},
        {0.78f,0.82f,0.88f,1.00f}
    }};
    std::array<bool,static_cast<std::size_t>(GCodeFeature::Count)> enabled{{
        true,true,true,true,true,true,true,true,true,false
    }};
    float beadScale{1.2f};
    bool temperatureMode{};
    int sectionAxis{};
    float sectionPosition{150.0f};
    bool keepPositiveSide{true};
    bool layerFilterEnabled{};
    float layerMinZ{};
    float layerMaxZ{};
};
struct BuildPlateViewSettings {
    std::array<float,4> measurementColor{0.98f,0.78f,0.40f,1.0f};
    std::array<bool,3> measurementAxes{{true,true,false}};
    bool showGrid{true};
    bool showBuildPlateModel{true};
    bool showMeasurements{true};
    bool textFollowsCamera{true};
    float measurementOpacity{100.0f};
    float gridBrightness{1.0f};
    int gridSpacingMm{10};
    int measurementIncrementMm{10};
    int unitIndex{};
    int cameraButtonIndex{};
};
struct ViewCamera {
    float yaw{0.72f};
    float pitch{0.48f};
    float distance{650.0f};
    Vec3 target{150.0f,85.0f,-125.0f};
};
void buildCameraMatrices(const ViewCamera& camera,int width,int height,DirectX::XMMATRIX& view,DirectX::XMMATRIX& projection);
class D3D11Viewport {
public:
    bool initialize(ID3D11Device* device, ID3D11DeviceContext* context);
    void render(const std::vector<MeshModel>& models,const MeshModel* buildPlate,const GCodeInfo* preview,const PreviewPalette& palette,const BuildPlateViewSettings& plateSettings,const ViewCamera& camera,int width,int height);
    ID3D11ShaderResourceView* texture() const { return targetSrv_.Get(); }
    void invalidateModel(std::uint64_t id);
    void clearModels();
    const std::string& lastError() const { return lastError_; }
private:
    struct GpuVertex { DirectX::XMFLOAT3 position; DirectX::XMFLOAT3 normal; float temperature{}; float layerZ{}; };
    struct GpuMesh { Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer; UINT vertexCount{}; std::size_t sourceSize{}; };
    struct ConstantBuffer {
        DirectX::XMFLOAT4X4 mvp;
        DirectX::XMFLOAT4 tint;
        DirectX::XMFLOAT4 previewParams;
        DirectX::XMFLOAT4 temperatureParams;
        DirectX::XMFLOAT4 layerParams;
    };
    bool createTarget(int width,int height);
    bool createPipeline();
    void drawMesh(const MeshModel& model,GpuMesh& gpu,const DirectX::XMMATRIX& viewProjection,const DirectX::XMFLOAT4& tint);
    void drawLines(const std::vector<GpuVertex>& vertices,const DirectX::XMMATRIX& viewProjection,const DirectX::XMFLOAT4& tint);
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader_;
    Microsoft::WRL::ComPtr<ID3D11GeometryShader> geometryShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constantBuffer_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterState_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthState_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> previewBlendState_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> targetTexture_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> targetRtv_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> targetSrv_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> depthTexture_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthDsv_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> lineBuffer_;
    std::array<Microsoft::WRL::ComPtr<ID3D11Buffer>,static_cast<std::size_t>(GCodeFeature::Count)> previewBuffers_;
    std::array<UINT,static_cast<std::size_t>(GCodeFeature::Count)> previewVertexCounts_{};
    GpuMesh buildPlateGpu_;
    std::size_t lineBufferCapacity_{};
    const GCodeSegment* previewData_{};
    std::size_t previewSegmentCount_{};
    std::unordered_map<std::uint64_t,GpuMesh> meshes_;
    int width_{},height_{};
    std::string lastError_;
};
}
