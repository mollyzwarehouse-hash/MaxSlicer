#include "d3d11_viewport.hpp"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <iterator>
#include <limits>
#include <vector>
#include <utility>
#include <sstream>
#include <iomanip>

using Microsoft::WRL::ComPtr;
using namespace DirectX;

namespace ms {
namespace {
// Keep this as an array: sizeof(shaderSrc) must report the full HLSL source size,
// not the size of a pointer. D3DCompile receives sizeof(shaderSrc) - 1 below.
constexpr char shaderSrc[]=R"(
cbuffer SceneCB : register(b0) { float4x4 mvp; float4 tint; float4 previewParams; float4 temperatureParams; float4 layerParams; };
struct VSIn { float3 position : POSITION; float3 normal : NORMAL; float temperature : TEXCOORD1; float layerZ : TEXCOORD2; };
struct VSOut { float4 position : SV_POSITION; float3 normal : NORMAL; float3 worldPos : TEXCOORD0; float temperature : TEXCOORD1; float layerZ : TEXCOORD2; };
VSOut VSMain(VSIn i) { VSOut o; o.worldPos=i.position; o.position=mul(float4(i.position,1),mvp); o.normal=i.normal; o.temperature=i.temperature; o.layerZ=i.layerZ; return o; }
float3 beadOffset(float3 radial) { float3 offset=radial*(0.22*previewParams.x); offset.y*=0.5; return offset; }
float3 beadNormal(float3 radial) { radial.y*=2.0; return normalize(radial); }
[maxvertexcount(40)]
void GSMain(line VSOut input[2], inout TriangleStream<VSOut> output) {
    float3 delta=input[1].worldPos-input[0].worldPos;
    float lengthDelta=length(delta);
    if(lengthDelta<0.00001) return;
    float3 axis=delta/lengthDelta;
    float3 reference=abs(axis.y)<0.9?float3(0,1,0):float3(1,0,0);
    float3 side=normalize(cross(axis,reference));
    float3 up=normalize(cross(axis,side));
    const float radius=0.22*previewParams.x;
    float3 start=input[0].worldPos-axis*radius*0.15;
    float3 end=input[1].worldPos+axis*radius*0.15;
    const float pi=3.14159265359;
    for(int i=0;i<6;i++) {
        float a0=(2.0*pi*i)/6.0;
        float a1=(2.0*pi*(i+1))/6.0;
        float3 n0=side*cos(a0)+up*sin(a0);
        float3 n1=side*cos(a1)+up*sin(a1);
        VSOut v;
        v.worldPos=start+beadOffset(n0);v.position=mul(float4(v.worldPos,1),mvp);v.normal=beadNormal(n0);v.temperature=input[0].temperature;v.layerZ=input[0].layerZ;output.Append(v);
        v.worldPos=end+beadOffset(n0);v.position=mul(float4(v.worldPos,1),mvp);v.normal=beadNormal(n0);v.temperature=input[1].temperature;v.layerZ=input[1].layerZ;output.Append(v);
        v.worldPos=start+beadOffset(n1);v.position=mul(float4(v.worldPos,1),mvp);v.normal=beadNormal(n1);v.temperature=input[0].temperature;v.layerZ=input[0].layerZ;output.Append(v);
        v.worldPos=end+beadOffset(n1);v.position=mul(float4(v.worldPos,1),mvp);v.normal=beadNormal(n1);v.temperature=input[1].temperature;v.layerZ=input[1].layerZ;output.Append(v);
        output.RestartStrip();
    }
    VSOut cap;
    cap.worldPos=start;cap.position=mul(float4(start,1),mvp);cap.normal=-axis;cap.temperature=input[0].temperature;cap.layerZ=input[0].layerZ;output.Append(cap);
    for(int capStartIndex=0;capStartIndex<=6;capStartIndex++) {
        float angle=(2.0*pi*capStartIndex)/6.0;
        float3 radial=side*cos(angle)+up*sin(angle);
        cap.worldPos=start+beadOffset(radial);cap.position=mul(float4(cap.worldPos,1),mvp);cap.temperature=input[0].temperature;cap.layerZ=input[0].layerZ;output.Append(cap);
    }
    output.RestartStrip();
    cap.worldPos=end;cap.position=mul(float4(end,1),mvp);cap.normal=axis;cap.temperature=input[1].temperature;cap.layerZ=input[1].layerZ;output.Append(cap);
    for(int capEndIndex=0;capEndIndex<=6;capEndIndex++) {
        float angle=(2.0*pi*capEndIndex)/6.0;
        float3 radial=side*cos(angle)+up*sin(angle);
        cap.worldPos=end+beadOffset(radial);cap.position=mul(float4(cap.worldPos,1),mvp);cap.temperature=input[1].temperature;cap.layerZ=input[1].layerZ;output.Append(cap);
    }
    output.RestartStrip();
}
float4 PSMain(VSOut i) : SV_TARGET {
    if(layerParams.z>0.5&&(i.layerZ<layerParams.x||i.layerZ>layerParams.y)) discard;
    if(previewParams.y>0.5) {
        float coordinate=previewParams.y<1.5?i.worldPos.x:(previewParams.y<2.5?-i.worldPos.z:i.worldPos.y);
        if((previewParams.w>0.5&&coordinate<previewParams.z)||(previewParams.w<=0.5&&coordinate>previewParams.z))discard;
    }
    float3 lightDirection=normalize(float3(-0.45,0.82,-0.35));
    float diffuse=saturate(dot(normalize(i.normal),lightDirection));
    float light=0.30+0.70*diffuse;
    float3 color=tint.rgb;
    if(temperatureParams.x>0.5&&i.temperature>0.0) {
        float range=temperatureParams.z-temperatureParams.y;
        float t=range>0.001?saturate((i.temperature-temperatureParams.y)/range):0.5;
        float3 cold=float3(0.05,0.20,1.0);
        float3 cool=float3(0.0,0.9,0.95);
        float3 warm=float3(1.0,0.9,0.05);
        float3 hot=float3(1.0,0.08,0.02);
        color=t<0.33?lerp(cold,cool,t/0.33):(t<0.66?lerp(cool,warm,(t-0.33)/0.33):lerp(warm,hot,(t-0.66)/0.34));
    }
    return float4(color*light,tint.a);
}
)";
XMMATRIX worldFor(const MeshModel& m) {
    return XMMatrixScaling(m.scale.x,m.scale.y,m.scale.z)
        * XMMatrixRotationX(radians(m.rotation.x)) * XMMatrixRotationY(radians(m.rotation.y)) * XMMatrixRotationZ(radians(m.rotation.z))
        * XMMatrixTranslation(m.position.x,m.position.y,m.position.z) * XMMatrixRotationX(-XM_PIDIV2);
}
}
namespace {
std::string hresultText(HRESULT hr) {
    std::ostringstream out;
    out << "0x" << std::uppercase << std::hex << std::setw(8) << std::setfill('0')
        << static_cast<unsigned long>(hr);
    return out.str();
}
std::string blobText(ID3DBlob* blob) {
    if (!blob || !blob->GetBufferPointer() || blob->GetBufferSize() == 0) return {};
    return std::string(static_cast<const char*>(blob->GetBufferPointer()), blob->GetBufferSize());
}
}
bool D3D11Viewport::initialize(ID3D11Device* d,ID3D11DeviceContext* c) {
    lastError_.clear();
    if (!d || !c) {
        lastError_ = "Direct3D device or immediate context is null.";
        return false;
    }
    device_=d;
    context_=c;
    return createPipeline();
}
bool D3D11Viewport::createPipeline() {
    const UINT compileFlags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;
    ComPtr<ID3DBlob> vs,gs,ps,errors;
    HRESULT hr = D3DCompile(shaderSrc, sizeof(shaderSrc) - 1, "MaxSliceViewport.hlsl", nullptr, nullptr,
                            "VSMain", "vs_4_0", compileFlags, 0, &vs, &errors);
    if (FAILED(hr)) {
        lastError_ = "Vertex shader compilation failed (" + hresultText(hr) + ").";
        const auto detail = blobText(errors.Get());
        if (!detail.empty()) lastError_ += "\n" + detail;
        return false;
    }
    errors.Reset();
    hr=D3DCompile(shaderSrc,sizeof(shaderSrc)-1,"MaxSliceViewport.hlsl",nullptr,nullptr,
                  "GSMain","gs_4_0",compileFlags,0,&gs,&errors);
    if(FAILED(hr)) {
        lastError_="Geometry shader compilation failed ("+hresultText(hr)+").";
        const auto detail=blobText(errors.Get());
        if(!detail.empty())lastError_+="\n"+detail;
        return false;
    }
    errors.Reset();
    hr = D3DCompile(shaderSrc, sizeof(shaderSrc) - 1, "MaxSliceViewport.hlsl", nullptr, nullptr,
                    "PSMain", "ps_4_0", compileFlags, 0, &ps, &errors);
    if (FAILED(hr)) {
        lastError_ = "Pixel shader compilation failed (" + hresultText(hr) + ").";
        const auto detail = blobText(errors.Get());
        if (!detail.empty()) lastError_ += "\n" + detail;
        return false;
    }
    auto fail = [this](const char* stage, HRESULT result) {
        lastError_ = std::string(stage) + " failed (" + hresultText(result) + ").";
        return false;
    };
    hr = device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vertexShader_);
    if (FAILED(hr)) return fail("CreateVertexShader", hr);
    hr=device_->CreateGeometryShader(gs->GetBufferPointer(),gs->GetBufferSize(),nullptr,&geometryShader_);
    if(FAILED(hr))return fail("CreateGeometryShader",hr);
    hr = device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&pixelShader_);
    if (FAILED(hr)) return fail("CreatePixelShader", hr);
    const D3D11_INPUT_ELEMENT_DESC layout[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",1,DXGI_FORMAT_R32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",2,DXGI_FORMAT_R32_FLOAT,0,28,D3D11_INPUT_PER_VERTEX_DATA,0}
    };
    hr = device_->CreateInputLayout(layout,static_cast<UINT>(std::size(layout)),vs->GetBufferPointer(),vs->GetBufferSize(),&inputLayout_);
    if (FAILED(hr)) return fail("CreateInputLayout", hr);
    D3D11_BUFFER_DESC cb{}; cb.ByteWidth=sizeof(ConstantBuffer); cb.Usage=D3D11_USAGE_DEFAULT; cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    hr = device_->CreateBuffer(&cb,nullptr,&constantBuffer_);
    if (FAILED(hr)) return fail("CreateBuffer (scene constants)", hr);
    D3D11_RASTERIZER_DESC rs{}; rs.FillMode=D3D11_FILL_SOLID; rs.CullMode=D3D11_CULL_NONE; rs.DepthClipEnable=TRUE; rs.MultisampleEnable=FALSE;
    hr = device_->CreateRasterizerState(&rs,&rasterState_);
    if (FAILED(hr)) return fail("CreateRasterizerState", hr);
    D3D11_DEPTH_STENCIL_DESC ds{}; ds.DepthEnable=TRUE; ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL; ds.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    hr = device_->CreateDepthStencilState(&ds,&depthState_);
    if (FAILED(hr)) return fail("CreateDepthStencilState", hr);
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0].BlendEnable=TRUE;
    blend.RenderTarget[0].SrcBlend=D3D11_BLEND_SRC_ALPHA;
    blend.RenderTarget[0].DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp=D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].SrcBlendAlpha=D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOpAlpha=D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    hr=device_->CreateBlendState(&blend,&previewBlendState_);
    if(FAILED(hr))return fail("CreateBlendState (toolpath preview)",hr);
    return true;
}
bool D3D11Viewport::createTarget(int w,int h) {
    if(w<=0||h<=0)return false;
    if(w==width_&&h==height_&&targetRtv_)return true;
    targetRtv_.Reset(); targetSrv_.Reset(); targetTexture_.Reset(); depthDsv_.Reset(); depthTexture_.Reset();
    auto fail = [this](const char* stage, HRESULT hr) {
        lastError_ = std::string(stage) + " failed (" + hresultText(hr) + ").";
        return false;
    };
    D3D11_TEXTURE2D_DESC td{};
    td.Width=static_cast<UINT>(w); td.Height=static_cast<UINT>(h); td.MipLevels=1; td.ArraySize=1;
    td.Format=DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count=1; td.Usage=D3D11_USAGE_DEFAULT;
    td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    HRESULT hr=device_->CreateTexture2D(&td,nullptr,&targetTexture_);
    if(FAILED(hr))return fail("CreateTexture2D (viewport colour)",hr);
    hr=device_->CreateRenderTargetView(targetTexture_.Get(),nullptr,&targetRtv_);
    if(FAILED(hr))return fail("CreateRenderTargetView (viewport colour)",hr);
    hr=device_->CreateShaderResourceView(targetTexture_.Get(),nullptr,&targetSrv_);
    if(FAILED(hr))return fail("CreateShaderResourceView (viewport colour)",hr);

    // Try common depth formats in order; some older/virtual adapters do not expose D24S8.
    const DXGI_FORMAT depthFormats[]={DXGI_FORMAT_D24_UNORM_S8_UINT,DXGI_FORMAT_D32_FLOAT,DXGI_FORMAT_D16_UNORM};
    HRESULT depthError=E_FAIL;
    for(const auto format:depthFormats) {
        td.Format=format;
        td.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        depthTexture_.Reset(); depthDsv_.Reset();
        hr=device_->CreateTexture2D(&td,nullptr,&depthTexture_);
        if(FAILED(hr)){depthError=hr;continue;}
        hr=device_->CreateDepthStencilView(depthTexture_.Get(),nullptr,&depthDsv_);
        if(SUCCEEDED(hr))break;
        depthError=hr;
        depthTexture_.Reset();
    }
    if(!depthDsv_)return fail("CreateDepthStencilView (all supported depth formats)",depthError);
    width_=w;height_=h;lastError_.clear(); return true;
}
void D3D11Viewport::invalidateModel(std::uint64_t id){meshes_.erase(id);}
void D3D11Viewport::clearModels(){meshes_.clear();}
void D3D11Viewport::drawLines(const std::vector<GpuVertex>& v,const XMMATRIX& vp,const XMFLOAT4& tint) {
    if(v.empty())return;
    const std::size_t required=v.size()*sizeof(GpuVertex);
    if(!lineBuffer_||required>lineBufferCapacity_) {
        std::size_t capacity=4096;
        while(capacity<required) capacity*=2;
        if(capacity>static_cast<std::size_t>(std::numeric_limits<UINT>::max()))return;
        D3D11_BUFFER_DESC bd{};bd.ByteWidth=static_cast<UINT>(capacity);bd.Usage=D3D11_USAGE_DYNAMIC;bd.BindFlags=D3D11_BIND_VERTEX_BUFFER;bd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        ComPtr<ID3D11Buffer> replacement;
        if(FAILED(device_->CreateBuffer(&bd,nullptr,&replacement)))return;
        lineBuffer_=std::move(replacement);lineBufferCapacity_=capacity;
    }
    D3D11_MAPPED_SUBRESOURCE map{};if(FAILED(context_->Map(lineBuffer_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map)))return;
    std::memcpy(map.pData,v.data(),required);context_->Unmap(lineBuffer_.Get(),0);
    ConstantBuffer cb{};XMStoreFloat4x4(&cb.mvp,XMMatrixTranspose(vp));cb.tint=tint;cb.previewParams={1.0f,0.0f,0.0f,1.0f};context_->UpdateSubresource(constantBuffer_.Get(),0,nullptr,&cb,0,0);
    UINT stride=sizeof(GpuVertex),offset=0;ID3D11Buffer* vb=lineBuffer_.Get();context_->IASetVertexBuffers(0,1,&vb,&stride,&offset);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);context_->Draw(static_cast<UINT>(v.size()),0);
}
void buildCameraMatrices(const ViewCamera& camera,int w,int h,XMMATRIX& view,XMMATRIX& projection) {
    const Vec3 target=camera.target;
    const float cp=std::cos(camera.pitch),sp=std::sin(camera.pitch);
    const XMVECTOR eye=XMVectorSet(target.x+std::sin(camera.yaw)*cp*camera.distance,target.y+sp*camera.distance,target.z+std::cos(camera.yaw)*cp*camera.distance,1);
    const XMVECTOR at=XMVectorSet(target.x,target.y,target.z,1);
    const XMVECTOR up=XMVectorSet(0,1,0,0);
    view=XMMatrixLookAtLH(eye,at,up);
    const float nearPlane=std::max(0.005f,std::min(0.1f,camera.distance*0.001f));
    const float aspect=h>0?static_cast<float>(w)/static_cast<float>(h):1.0f;
    projection=XMMatrixPerspectiveFovLH(XMConvertToRadians(45.0f),aspect,nearPlane,std::max(3000.0f,camera.distance*4.0f));
}
void D3D11Viewport::drawMesh(const MeshModel& m,GpuMesh& gpu,const XMMATRIX& viewProjection,const XMFLOAT4& tint) {
    if(!m.visible||m.vertices.empty()) return;
    if(!gpu.vertexBuffer||gpu.sourceSize!=m.vertices.size()) {
        std::vector<GpuVertex> vertices;
        vertices.reserve(m.vertices.size());
        for(std::size_t i=0;i+2<m.vertices.size();i+=3) {
            const auto a=m.vertices[i],b=m.vertices[i+1],c=m.vertices[i+2];
            const Vec3 u=b-a,v=c-a;
            Vec3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            const float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
            if(len>1e-8f)n=n*(1.0f/len);else n={0,0,1};
            const Vec3 worldNormal{n.x,n.z,-n.y};
            vertices.push_back({{a.x,a.y,a.z},{worldNormal.x,worldNormal.y,worldNormal.z}});
            vertices.push_back({{b.x,b.y,b.z},{worldNormal.x,worldNormal.y,worldNormal.z}});
            vertices.push_back({{c.x,c.y,c.z},{worldNormal.x,worldNormal.y,worldNormal.z}});
        }
        if(vertices.empty()||vertices.size()>static_cast<std::size_t>(std::numeric_limits<UINT>::max()/sizeof(GpuVertex)))return;
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth=static_cast<UINT>(vertices.size()*sizeof(GpuVertex));
        bd.Usage=D3D11_USAGE_IMMUTABLE;
        bd.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem=vertices.data();
        gpu.vertexBuffer.Reset();
        if(FAILED(device_->CreateBuffer(&bd,&init,&gpu.vertexBuffer)))return;
        gpu.vertexCount=static_cast<UINT>(vertices.size());
        gpu.sourceSize=m.vertices.size();
    }
    ConstantBuffer cbData{};
    const XMMATRIX worldViewProjection=XMMatrixMultiply(worldFor(m),viewProjection);
    XMStoreFloat4x4(&cbData.mvp,XMMatrixTranspose(worldViewProjection));
    cbData.tint=tint;
    cbData.previewParams={1.0f,0.0f,0.0f,1.0f};
    context_->UpdateSubresource(constantBuffer_.Get(),0,nullptr,&cbData,0,0);
    UINT stride=sizeof(GpuVertex),offset=0;
    ID3D11Buffer* vb=gpu.vertexBuffer.Get();
    context_->IASetVertexBuffers(0,1,&vb,&stride,&offset);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->Draw(gpu.vertexCount,0);
}
void D3D11Viewport::render(const std::vector<MeshModel>& models,const MeshModel* buildPlate,const GCodeInfo* preview,const PreviewPalette& palette,const BuildPlateViewSettings& plateSettings,const ViewCamera& camera,int w,int h) {
    if(!device_||!context_||!vertexShader_||!pixelShader_||!constantBuffer_)return;
    if(!createTarget(w,h))return;
    // The DX11 ImGui backend may still have this SRV bound from the previous
    // frame. Unbind it before using the same texture as an output target.
    ID3D11ShaderResourceView* nullSrv=nullptr;context_->PSSetShaderResources(0,1,&nullSrv);
    ID3D11RenderTargetView* rtv=targetRtv_.Get();context_->OMSetRenderTargets(1,&rtv,depthDsv_.Get());
    const float clear[4]={0.045f,0.055f,0.075f,1};context_->ClearRenderTargetView(rtv,clear);context_->ClearDepthStencilView(depthDsv_.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);
    D3D11_VIEWPORT viewportDesc{};viewportDesc.Width=static_cast<float>(w);viewportDesc.Height=static_cast<float>(h);viewportDesc.MinDepth=0;viewportDesc.MaxDepth=1;context_->RSSetViewports(1,&viewportDesc);
    context_->RSSetState(rasterState_.Get());context_->OMSetDepthStencilState(depthState_.Get(),0);
    context_->IASetInputLayout(inputLayout_.Get());context_->VSSetShader(vertexShader_.Get(),nullptr,0);context_->GSSetShader(nullptr,nullptr,0);context_->PSSetShader(pixelShader_.Get(),nullptr,0);
    ID3D11Buffer* cb=constantBuffer_.Get();context_->VSSetConstantBuffers(0,1,&cb);context_->GSSetConstantBuffers(0,1,&cb);context_->PSSetConstantBuffers(0,1,&cb);
    XMMATRIX view,proj;
    buildCameraMatrices(camera,w,h,view,proj);
    const XMMATRIX viewProjection=XMMatrixMultiply(view,proj);
    if(plateSettings.showGrid) {
        std::vector<GpuVertex> plateLines;
        const int spacing=std::clamp(plateSettings.gridSpacingMm,1,100);
        for(int x=0;x<=300;x+=spacing) {
            plateLines.push_back({{static_cast<float>(x),0,0},{0,1,0}});
            plateLines.push_back({{static_cast<float>(x),0,-250},{0,1,0}});
        }
        for(int y=0;y<=250;y+=spacing) {
            plateLines.push_back({{0,0,-static_cast<float>(y)},{0,1,0}});
            plateLines.push_back({{300,0,-static_cast<float>(y)},{0,1,0}});
        }
        const GpuVertex border[]={{{0,0,0},{0,1,0}},{{300,0,0},{0,1,0}},{{300,0,0},{0,1,0}},{{300,0,-250},{0,1,0}},{{300,0,-250},{0,1,0}},{{0,0,-250},{0,1,0}},{{0,0,-250},{0,1,0}},{{0,0,0},{0,1,0}}};
        plateLines.insert(plateLines.end(),std::begin(border),std::end(border));
        const float brightness=std::clamp(plateSettings.gridBrightness,0.0f,1.5f);
        drawLines(plateLines,viewProjection,{0.52f*brightness,0.61f*brightness,0.76f*brightness,1});
    }
    if(buildPlate&&plateSettings.showBuildPlateModel) drawMesh(*buildPlate,buildPlateGpu_,viewProjection,{0.40f,0.46f,0.56f,1});
    if(plateSettings.showMeasurements) {
        std::vector<GpuVertex> minorLines,majorLines;
        std::vector<GpuVertex> worldTextLines;
        const int increment=std::clamp(plateSettings.measurementIncrementMm,5,50);
        const int majorInterval=std::max(50,increment*5);
        const int labelInterval=std::max(100,increment*10);
        auto pointOnAxis=[](int axis,float value) {
            if(axis==0) return DirectX::XMFLOAT3{value,0.18f,0.0f};
            if(axis==1) return DirectX::XMFLOAT3{0.0f,0.18f,-value};
            return DirectX::XMFLOAT3{0.0f,0.18f+value,0.0f};
        };
        auto addLine=[](std::vector<GpuVertex>& lines,const DirectX::XMFLOAT3& a,const DirectX::XMFLOAT3& b) {
            lines.push_back({{a.x,a.y,a.z},{0,1,0}});
            lines.push_back({{b.x,b.y,b.z},{0,1,0}});
        };
        auto glyphRows=[](char value) {
            std::array<unsigned char,5> rows{};
            switch(static_cast<char>(std::toupper(static_cast<unsigned char>(value)))) {
            case '0': rows={7,5,5,5,7}; break;
            case '1': rows={2,6,2,2,7}; break;
            case '2': rows={7,1,7,4,7}; break;
            case '3': rows={7,1,7,1,7}; break;
            case '4': rows={5,5,7,1,1}; break;
            case '5': rows={7,4,7,1,7}; break;
            case '6': rows={7,4,7,5,7}; break;
            case '7': rows={7,1,1,2,2}; break;
            case '8': rows={7,5,7,5,7}; break;
            case '9': rows={7,5,7,1,7}; break;
            case '.': rows={0,0,0,0,2}; break;
            case '-': rows={0,0,7,0,0}; break;
            case 'X': rows={5,5,2,5,5}; break;
            case 'Y': rows={5,5,2,2,2}; break;
            case 'Z': rows={7,1,2,4,7}; break;
            case 'M': rows={5,7,7,5,5}; break;
            case 'C': rows={7,4,4,4,7}; break;
            case 'I': rows={7,2,2,2,7}; break;
            case 'N': rows={5,7,7,7,5}; break;
            default: break;
            }
            return rows;
        };
        auto formatWorldMeasurement=[&](int value) {
            std::ostringstream text;
            if(plateSettings.unitIndex==1) text<<std::fixed<<std::setprecision(1)<<static_cast<float>(value)/10.0f<<" cm";
            else if(plateSettings.unitIndex==2) text<<std::fixed<<std::setprecision(2)<<static_cast<float>(value)/25.4f<<" in";
            else text<<value<<" mm";
            return text.str();
        };
        auto addWorldText=[&](int axis,int value,const std::string& text) {
            const DirectX::XMFLOAT3 anchor=axis==0
                ?DirectX::XMFLOAT3{static_cast<float>(value),0.20f,-12.0f}
                :(axis==1?DirectX::XMFLOAT3{12.0f,0.20f,-static_cast<float>(value)}
                         :DirectX::XMFLOAT3{18.0f,0.20f+static_cast<float>(value),0.0f});
            const DirectX::XMFLOAT3 horizontal{1.0f,0.0f,0.0f};
            const DirectX::XMFLOAT3 vertical=axis==2?DirectX::XMFLOAT3{0.0f,1.0f,0.0f}:DirectX::XMFLOAT3{0.0f,0.0f,-1.0f};
            constexpr float cell=1.0f;
            const float textWidth=static_cast<float>(text.size()*4-1)*cell;
            const float left=-textWidth*0.5f;
            for(std::size_t character=0;character<text.size();character++) {
                const auto rows=glyphRows(text[character]);
                for(int row=0;row<5;row++) for(int column=0;column<3;column++) {
                    if((rows[static_cast<std::size_t>(row)]&(1u<<(2-column)))==0) continue;
                    const float horizontalOffset=left+(static_cast<float>(character*4+static_cast<std::size_t>(column)))*cell;
                    const float verticalOffset=(2.0f-static_cast<float>(row))*cell;
                    const DirectX::XMFLOAT3 start{
                        anchor.x+horizontal.x*horizontalOffset+vertical.x*verticalOffset,
                        anchor.y+horizontal.y*horizontalOffset+vertical.y*verticalOffset,
                        anchor.z+horizontal.z*horizontalOffset+vertical.z*verticalOffset
                    };
                    const DirectX::XMFLOAT3 end{
                        start.x+horizontal.x*0.8f*cell,
                        start.y+horizontal.y*0.8f*cell,
                        start.z+horizontal.z*0.8f*cell
                    };
                    addLine(worldTextLines,start,end);
                }
            }
        };
        for(int axis=0;axis<3;axis++) {
            if(!plateSettings.measurementAxes[static_cast<std::size_t>(axis)]) continue;
            const int maximum=axis==1?250:300;
            const int firstLabel=axis==0?0:(maximum>=labelInterval?labelInterval:maximum);
            addLine(majorLines,pointOnAxis(axis,0.0f),pointOnAxis(axis,static_cast<float>(maximum)));
            auto addMark=[&](int value) {
                const bool major=value%majorInterval==0||value==maximum;
                const float length=major?8.0f:4.0f;
                DirectX::XMFLOAT3 end=pointOnAxis(axis,static_cast<float>(value));
                if(axis==0) end.z-=length;
                else end.x+=length;
                addLine(major?majorLines:minorLines,pointOnAxis(axis,static_cast<float>(value)),end);
            };
            for(int value=0;value<=maximum;value+=increment) addMark(value);
            if(maximum%increment!=0) addMark(maximum);
            if(!plateSettings.textFollowsCamera) {
                auto addLabel=[&](int value) {
                    std::string label=formatWorldMeasurement(value);
                    if(value==firstLabel) label=std::string(1,"XYZ"[axis])+" "+label;
                    addWorldText(axis,value,label);
                };
                for(int value=0;value<=maximum;value+=increment)
                    if(value%labelInterval==0||value==maximum) addLabel(value);
                if(maximum%increment!=0) addLabel(maximum);
            }
        }
        const float blendFactor[4]={0,0,0,0};
        context_->OMSetBlendState(previewBlendState_.Get(),blendFactor,0xffffffff);
        XMFLOAT4 measurementTint{
            plateSettings.measurementColor[0],
            plateSettings.measurementColor[1],
            plateSettings.measurementColor[2],
            plateSettings.measurementColor[3]*plateSettings.measurementOpacity/100.0f
        };
        drawLines(minorLines,viewProjection,measurementTint);
        drawLines(majorLines,viewProjection,measurementTint);
        drawLines(worldTextLines,viewProjection,measurementTint);
        context_->OMSetBlendState(nullptr,nullptr,0xffffffff);
    }
    if(preview) {
        const auto* data=preview->segments.data();const auto count=preview->segments.size();
        if(data!=previewData_||count!=previewSegmentCount_) {
            previewData_=data;previewSegmentCount_=count;
            for(auto& buffer:previewBuffers_)buffer.Reset();
            previewVertexCounts_.fill(0);
            std::array<std::vector<GpuVertex>,static_cast<std::size_t>(GCodeFeature::Count)> lines;
            std::array<std::size_t,static_cast<std::size_t>(GCodeFeature::Count)> vertexCounts{};
            for(const auto& segment:preview->segments) {
                const auto feature=segment.extrusion?segment.feature:GCodeFeature::Travel;
                const auto index=static_cast<std::size_t>(feature);
                if(index<vertexCounts.size()) vertexCounts[index]+=2;
            }
            for(std::size_t i=0;i<lines.size();i++) lines[i].reserve(vertexCounts[i]);
            for(const auto& segment:preview->segments) {
                const auto feature=segment.extrusion?segment.feature:GCodeFeature::Travel;
                const auto index=static_cast<std::size_t>(feature);
                if(index>=lines.size())continue;
                lines[index].push_back({{segment.from.x,segment.from.z,-segment.from.y},{0,1,0},segment.nozzleTemperature,segment.layerZ});
                lines[index].push_back({{segment.to.x,segment.to.z,-segment.to.y},{0,1,0},segment.nozzleTemperature,segment.layerZ});
            }
            for(std::size_t i=0;i<lines.size();i++) {
                if(lines[i].empty()||lines[i].size()>static_cast<std::size_t>(std::numeric_limits<UINT>::max()/sizeof(GpuVertex)))continue;
                D3D11_BUFFER_DESC bd{};bd.ByteWidth=static_cast<UINT>(lines[i].size()*sizeof(GpuVertex));bd.Usage=D3D11_USAGE_IMMUTABLE;bd.BindFlags=D3D11_BIND_VERTEX_BUFFER;
                D3D11_SUBRESOURCE_DATA init{};init.pSysMem=lines[i].data();
                if(SUCCEEDED(device_->CreateBuffer(&bd,&init,&previewBuffers_[i])))previewVertexCounts_[i]=static_cast<UINT>(lines[i].size());
            }
        }
        const float blendFactor[4]={0,0,0,0};
        context_->OMSetBlendState(previewBlendState_.Get(),blendFactor,0xffffffff);
        context_->GSSetShader(geometryShader_.Get(),nullptr,0);
        for(std::size_t i=0;i<previewBuffers_.size();i++) {
            if(!palette.enabled[i]||!previewBuffers_[i]||!previewVertexCounts_[i])continue;
            context_->OMSetDepthStencilState(depthState_.Get(),0);
            const auto& color=palette.colors[i];
            ConstantBuffer cbData{};XMStoreFloat4x4(&cbData.mvp,XMMatrixTranspose(viewProjection));cbData.tint={color[0],color[1],color[2],color[3]};cbData.previewParams={palette.beadScale,static_cast<float>(palette.sectionAxis),palette.sectionPosition,palette.keepPositiveSide?1.0f:0.0f};cbData.temperatureParams={palette.temperatureMode?1.0f:0.0f,preview->minNozzleTemperature,preview->maxNozzleTemperature,0.0f};cbData.layerParams={palette.layerMinZ,palette.layerMaxZ,palette.layerFilterEnabled?1.0f:0.0f,0.0f};context_->UpdateSubresource(constantBuffer_.Get(),0,nullptr,&cbData,0,0);
            UINT stride=sizeof(GpuVertex),offset=0;ID3D11Buffer* vb=previewBuffers_[i].Get();context_->IASetVertexBuffers(0,1,&vb,&stride,&offset);context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);context_->Draw(previewVertexCounts_[i],0);
        }
        context_->OMSetBlendState(nullptr,nullptr,0xffffffff);
        context_->OMSetDepthStencilState(depthState_.Get(),0);
        context_->GSSetShader(nullptr,nullptr,0);
    } else {
        for(const auto& m:models) {
            auto& gpu=meshes_[m.id];
            const XMFLOAT4 tint=m.selected?XMFLOAT4(0.98f,0.58f,0.22f,1):XMFLOAT4(0.37f,0.66f,0.91f,1);
            drawMesh(m,gpu,viewProjection,tint);
        }
    }
    ID3D11RenderTargetView* nullTarget=nullptr;context_->OMSetRenderTargets(1,&nullTarget,nullptr);
}
}
