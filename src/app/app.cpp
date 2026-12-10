#include "app.hpp"
#include "core/project.hpp"
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <ImGuizmo.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <sstream>
#include <string_view>
#include <utility>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
using Microsoft::WRL::ComPtr;

namespace ms {
namespace {
constexpr wchar_t WindowClassName[]=L"MaxSliceNativeWindow";
LRESULT CALLBACK WindowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(ImGui_ImplWin32_WndProcHandler(hwnd,msg,wp,lp))return 1;
    switch(msg){case WM_SIZE:return 0;case WM_GETMINMAXINFO:{auto* info=reinterpret_cast<MINMAXINFO*>(lp);info->ptMinTrackSize.x=1220;info->ptMinTrackSize.y=740;return 0;}case WM_DESTROY:PostQuitMessage(0);return 0;default:return DefWindowProcW(hwnd,msg,wp,lp);}
}
std::wstring widen(const std::string& s) {
    if(s.empty())return {}; const int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,nullptr,0); if(n<=1)return std::wstring(s.begin(),s.end());
    std::wstring out(static_cast<std::size_t>(n),L'\0');MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,out.data(),n);out.pop_back();return out;
}
std::string narrow(const std::wstring& s) {
    if(s.empty())return {}; const int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),-1,nullptr,0,nullptr,nullptr);if(n<=1)return {};
    std::string out(static_cast<std::size_t>(n),'\0');WideCharToMultiByte(CP_UTF8,0,s.c_str(),-1,out.data(),n,nullptr,nullptr);out.pop_back();return out;
}
std::wstring quote(const std::wstring& s){return L"\""+s+L"\"";}
std::wstring openFileDialog(HWND owner,const wchar_t* filter,const wchar_t* title,bool multi=false,const wchar_t* defaultExt=nullptr) {
    std::vector<wchar_t> buffer(65536,L'\0'); OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=owner;ofn.lpstrFilter=filter;ofn.lpstrFile=buffer.data();ofn.nMaxFile=static_cast<DWORD>(buffer.size());ofn.lpstrTitle=title;ofn.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|(multi?OFN_ALLOWMULTISELECT:0);ofn.lpstrDefExt=defaultExt;
    if(!GetOpenFileNameW(&ofn))return {};return buffer.data();
}
std::vector<std::filesystem::path> openFilesDialog(HWND owner,const wchar_t* filter,const wchar_t* title) {
    std::vector<wchar_t> buffer(65536,L'\0');OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=owner;ofn.lpstrFilter=filter;ofn.lpstrFile=buffer.data();ofn.nMaxFile=static_cast<DWORD>(buffer.size());ofn.lpstrTitle=title;ofn.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_ALLOWMULTISELECT;
    if(!GetOpenFileNameW(&ofn))return {};
    std::vector<std::filesystem::path> paths;const wchar_t* p=buffer.data();std::filesystem::path directory=p;p+=std::wcslen(p)+1;
    if(*p==L'\0'){paths.push_back(directory);return paths;}
    while(*p){paths.push_back(directory/p);p+=std::wcslen(p)+1;}return paths;
}
std::wstring saveFileDialog(HWND owner,const wchar_t* filter,const wchar_t* title,const wchar_t* ext) {
    std::vector<wchar_t> buffer(32768,L'\0');OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=owner;ofn.lpstrFilter=filter;ofn.lpstrFile=buffer.data();ofn.nMaxFile=static_cast<DWORD>(buffer.size());ofn.lpstrTitle=title;ofn.lpstrDefExt=ext;ofn.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetSaveFileNameW(&ofn))return {};return buffer.data();
}
std::wstring environmentValue(const wchar_t* name) {
    wchar_t* raw=nullptr;
    std::size_t length=0;
    if(_wdupenv_s(&raw,&length,name)!=0 || raw==nullptr)return {};
    std::wstring value(raw);
    std::free(raw);
    return value;
}
std::string detectEngine(const std::filesystem::path& projectRoot) {
    std::vector<std::filesystem::path> consoleCandidates,guiCandidates;
    const auto programFiles=environmentValue(L"ProgramFiles");
    const auto programFilesX86=environmentValue(L"ProgramFiles(x86)");
    const auto localAppData=environmentValue(L"LOCALAPPDATA");
    if(!programFiles.empty()) {
        consoleCandidates.emplace_back(std::filesystem::path(programFiles)/L"Prusa3D/PrusaSlicer/prusa-slicer-console.exe");
        guiCandidates.emplace_back(std::filesystem::path(programFiles)/L"Prusa3D/PrusaSlicer/prusa-slicer.exe");
    }
    if(!programFilesX86.empty()) {
        consoleCandidates.emplace_back(std::filesystem::path(programFilesX86)/L"Prusa3D/PrusaSlicer/prusa-slicer-console.exe");
        guiCandidates.emplace_back(std::filesystem::path(programFilesX86)/L"Prusa3D/PrusaSlicer/prusa-slicer.exe");
    }
    if(!localAppData.empty()) {
        consoleCandidates.emplace_back(std::filesystem::path(localAppData)/L"Programs/Prusa3D/PrusaSlicer/prusa-slicer-console.exe");
        guiCandidates.emplace_back(std::filesystem::path(localAppData)/L"Programs/Prusa3D/PrusaSlicer/prusa-slicer.exe");
    }
    if(!projectRoot.empty()) {
        std::error_code error;
        const auto bundled=projectRoot/L"tools/PrusaSlicer";
        for(std::filesystem::recursive_directory_iterator it(bundled,std::filesystem::directory_options::skip_permission_denied,error),end;
            !error&&it!=end;it.increment(error)) {
            if(!it->is_regular_file(error)||error) { error.clear(); continue; }
            const auto name=it->path().filename().wstring();
            if(_wcsicmp(name.c_str(),L"prusa-slicer-console.exe")==0) consoleCandidates.emplace_back(it->path());
            else if(_wcsicmp(name.c_str(),L"prusa-slicer.exe")==0) guiCandidates.emplace_back(it->path());
        }
    }
    std::array<wchar_t,32768> searchResult{};
    for(const auto* name:{L"prusa-slicer-console.exe",L"prusa-slicer.exe"}) {
        const DWORD length=SearchPathW(nullptr,name,nullptr,static_cast<DWORD>(searchResult.size()),searchResult.data(),nullptr);
        if(length&&length<searchResult.size()) {
            if(_wcsicmp(name,L"prusa-slicer-console.exe")==0) consoleCandidates.emplace_back(searchResult.data());
            else guiCandidates.emplace_back(searchResult.data());
        }
    }
    for(const auto& file:consoleCandidates) {
        std::error_code error;
        if(std::filesystem::is_regular_file(file,error)&&!error) return narrow(file.wstring());
    }
    for(const auto& file:guiCandidates) {
        std::error_code error;
        if(std::filesystem::is_regular_file(file,error)&&!error) return narrow(file.wstring());
    }
    return {};
}
void styleImGui() {
    auto& s=ImGui::GetStyle();s.WindowRounding=7;s.ChildRounding=6;s.FrameRounding=5;s.PopupRounding=6;s.ScrollbarRounding=8;s.GrabRounding=5;s.WindowPadding={14,12};s.FramePadding={9,6};s.ItemSpacing={8,7};s.WindowBorderSize=1;s.FrameBorderSize=0;
    auto& c=s.Colors;c[ImGuiCol_WindowBg]={0.055f,0.065f,0.085f,1};c[ImGuiCol_ChildBg]={0.075f,0.087f,0.112f,1};c[ImGuiCol_PopupBg]={0.08f,0.09f,0.12f,0.98f};c[ImGuiCol_Border]={0.16f,0.19f,0.24f,1};c[ImGuiCol_FrameBg]={0.12f,0.14f,0.18f,1};c[ImGuiCol_FrameBgHovered]={0.18f,0.22f,0.28f,1};c[ImGuiCol_FrameBgActive]={0.20f,0.25f,0.32f,1};c[ImGuiCol_TitleBg]={0.045f,0.055f,0.072f,1};c[ImGuiCol_TitleBgActive]={0.07f,0.085f,0.11f,1};c[ImGuiCol_Button]={0.13f,0.18f,0.25f,1};c[ImGuiCol_ButtonHovered]={0.20f,0.30f,0.41f,1};c[ImGuiCol_ButtonActive]={0.13f,0.37f,0.55f,1};c[ImGuiCol_Header]={0.13f,0.23f,0.34f,1};c[ImGuiCol_HeaderHovered]={0.17f,0.32f,0.46f,1};c[ImGuiCol_HeaderActive]={0.12f,0.37f,0.55f,1};c[ImGuiCol_CheckMark]={0.30f,0.74f,0.98f,1};c[ImGuiCol_SliderGrab]={0.24f,0.61f,0.85f,1};c[ImGuiCol_SliderGrabActive]={0.35f,0.75f,0.98f,1};c[ImGuiCol_Separator]={0.17f,0.20f,0.25f,1};
}
void frameCameraOnToolpath(ViewCamera& camera,const GCodeInfo& gcode) {
    Bounds bounds;
    if(gcode.pathBounds.valid) {
        bounds.include({gcode.pathBounds.min.x,gcode.pathBounds.min.z,-gcode.pathBounds.max.y});
        bounds.include({gcode.pathBounds.max.x,gcode.pathBounds.max.z,-gcode.pathBounds.min.y});
    } else {
        for(const auto& segment:gcode.segments) {
            bounds.include({segment.from.x,segment.from.z,-segment.from.y});
            bounds.include({segment.to.x,segment.to.z,-segment.to.y});
        }
    }
    if(!bounds.valid) return;
    camera.target=bounds.center();
    const Vec3 size=bounds.size();
    const float radius=0.5f*std::sqrt(size.x*size.x+size.y*size.y+size.z*size.z);
    const float fitDistance=radius/std::sin(radians(22.5f))*1.15f;
    camera.distance=std::clamp(fitDistance,150.0f,2200.0f);
}
void frameCameraOnModel(ViewCamera& camera,const MeshModel& model) {
    const Bounds bounds=model.worldBounds();
    if(!bounds.valid) return;
    const Vec3 center=bounds.center();
    camera.target={center.x,center.z,-center.y};
    const Vec3 size=bounds.size();
    const float radius=0.5f*std::sqrt(size.x*size.x+size.y*size.y+size.z*size.z);
    camera.distance=std::clamp(radius/std::sin(radians(22.5f))*1.15f,0.05f,3000.0f);
}
ImVec4 temperatureColor(float t) {
    const ImVec4 cold{0.05f,0.20f,1.0f,1.0f};
    const ImVec4 cool{0.0f,0.9f,0.95f,1.0f};
    const ImVec4 warm{1.0f,0.9f,0.05f,1.0f};
    const ImVec4 hot{1.0f,0.08f,0.02f,1.0f};
    if(t<0.33f) {
        const float u=t/0.33f;
        return {cold.x+(cool.x-cold.x)*u,cold.y+(cool.y-cold.y)*u,cold.z+(cool.z-cold.z)*u,1.0f};
    }
    if(t<0.66f) {
        const float u=(t-0.33f)/0.33f;
        return {cool.x+(warm.x-cool.x)*u,cool.y+(warm.y-cool.y)*u,cool.z+(warm.z-cool.z)*u,1.0f};
    }
    const float u=(t-0.66f)/0.34f;
    return {warm.x+(hot.x-warm.x)*u,warm.y+(hot.y-warm.y)*u,warm.z+(hot.z-warm.z)*u,1.0f};
}
DirectX::XMFLOAT3 measurementAxisPoint(int axis,float value) {
    if(axis==0) return {value,0.20f,-12.0f};
    if(axis==1) return {12.0f,0.20f,-value};
    return {18.0f,0.20f+value,0.0f};
}
int measurementAxisMaximum(int axis) { return axis==1?250:300; }
std::string formatMeasurement(float millimeters,int unitIndex) {
    std::ostringstream text;
    if(unitIndex==1) text<<std::fixed<<std::setprecision(1)<<millimeters/10.0f<<" cm";
    else if(unitIndex==2) text<<std::fixed<<std::setprecision(2)<<millimeters/25.4f<<" in";
    else text<<std::fixed<<std::setprecision(0)<<millimeters<<" mm";
    return text.str();
}
float dot(const Vec3& a,const Vec3& b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec3 cross(const Vec3& a,const Vec3& b) {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
Vec3 normalize(const Vec3& value) {
    const float length=std::sqrt(dot(value,value));
    return length>1.0e-8f?value*(1.0f/length):Vec3{};
}
Vec3 transformModelPoint(const DirectX::XMMATRIX& transform,const Vec3& vertex) {
    DirectX::XMFLOAT3 result{};
    DirectX::XMStoreFloat3(&result,DirectX::XMVector3TransformCoord(
        DirectX::XMVectorSet(vertex.x,vertex.y,vertex.z,1.0f),transform));
    return {result.x,result.y,result.z};
}
bool rayTriangle(const Vec3& origin,const Vec3& direction,const Vec3& a,const Vec3& b,const Vec3& c,float& distance) {
    const Vec3 edge1=b-a,edge2=c-a;
    const Vec3 p=cross(direction,edge2);
    const float determinant=dot(edge1,p);
    if(std::abs(determinant)<1.0e-8f) return false;
    const float inverse=1.0f/determinant;
    const Vec3 fromA=origin-a;
    const float u=dot(fromA,p)*inverse;
    if(u<0.0f||u>1.0f) return false;
    const Vec3 q=cross(fromA,edge1);
    const float v=dot(direction,q)*inverse;
    if(v<0.0f||u+v>1.0f) return false;
    distance=dot(edge2,q)*inverse;
    return distance>0.0f;
}
bool putFaceOnBed(MeshModel& model,const ViewCamera& camera,int width,int height,const ImVec2& viewportMin,const ImVec2& mouse) {
    if(width<=0||height<=0||model.vertices.size()<3) return false;
    DirectX::XMMATRIX view,projection;
    buildCameraMatrices(camera,width,height,view,projection);
    const float mouseX=mouse.x-viewportMin.x,mouseY=mouse.y-viewportMin.y;
    const DirectX::XMMATRIX renderToBuild=DirectX::XMMatrixRotationX(DirectX::XM_PIDIV2);
    DirectX::XMVECTOR nearPoint=DirectX::XMVector3Unproject(
        DirectX::XMVectorSet(mouseX,mouseY,0.0f,1.0f),0.0f,0.0f,static_cast<float>(width),static_cast<float>(height),
        0.0f,1.0f,projection,view,DirectX::XMMatrixIdentity());
    DirectX::XMVECTOR farPoint=DirectX::XMVector3Unproject(
        DirectX::XMVectorSet(mouseX,mouseY,1.0f,1.0f),0.0f,0.0f,static_cast<float>(width),static_cast<float>(height),
        0.0f,1.0f,projection,view,DirectX::XMMatrixIdentity());
    nearPoint=DirectX::XMVector3TransformCoord(nearPoint,renderToBuild);
    farPoint=DirectX::XMVector3TransformCoord(farPoint,renderToBuild);
    DirectX::XMFLOAT3 nearData{},farData{};
    DirectX::XMStoreFloat3(&nearData,nearPoint);
    DirectX::XMStoreFloat3(&farData,farPoint);
    const Vec3 origin{nearData.x,nearData.y,nearData.z};
    const Vec3 direction=normalize({farData.x-nearData.x,farData.y-nearData.y,farData.z-nearData.z});
    if(dot(direction,direction)<0.5f) return false;

    const DirectX::XMMATRIX modelTransform=DirectX::XMMatrixScaling(model.scale.x,model.scale.y,model.scale.z)
        *DirectX::XMMatrixRotationX(radians(model.rotation.x))
        *DirectX::XMMatrixRotationY(radians(model.rotation.y))
        *DirectX::XMMatrixRotationZ(radians(model.rotation.z))
        *DirectX::XMMatrixTranslation(model.position.x,model.position.y,model.position.z);
    float nearest=std::numeric_limits<float>::max();
    Vec3 faceA{},faceB{},faceC{};
    bool hit=false;
    for(std::size_t i=0;i+2<model.vertices.size();i+=3) {
        const Vec3 a=transformModelPoint(modelTransform,model.vertices[i]);
        const Vec3 b=transformModelPoint(modelTransform,model.vertices[i+1]);
        const Vec3 c=transformModelPoint(modelTransform,model.vertices[i+2]);
        float distance{};
        if(rayTriangle(origin,direction,a,b,c,distance)&&distance<nearest) {
            nearest=distance;
            faceA=a;
            faceB=b;
            faceC=c;
            hit=true;
        }
    }
    if(!hit) return false;

    Vec3 normal=normalize(cross(faceB-faceA,faceC-faceA));
    if(dot(normal,normal)<0.5f) return false;
    const Vec3 faceCenter=(faceA+faceB+faceC)*(1.0f/3.0f);
    const Bounds bounds=model.worldBounds();
    if(bounds.valid&&dot(normal,faceCenter-bounds.center())<0.0f) normal=normal*(-1.0f);
    const Vec3 target{0.0f,0.0f,-1.0f};
    Vec3 axis=cross(normal,target);
    const float axisLength=std::sqrt(dot(axis,axis));
    const float cosine=std::clamp(dot(normal,target),-1.0f,1.0f);
    DirectX::XMMATRIX delta=DirectX::XMMatrixIdentity();
    if(axisLength>1.0e-6f) {
        axis=axis*(1.0f/axisLength);
        delta=DirectX::XMMatrixRotationAxis(DirectX::XMVectorSet(axis.x,axis.y,axis.z,0.0f),std::atan2(axisLength,cosine));
    } else if(cosine<0.0f) {
        axis=normalize(cross(normal,{1.0f,0.0f,0.0f}));
        if(dot(axis,axis)<0.5f) axis=normalize(cross(normal,{0.0f,1.0f,0.0f}));
        delta=DirectX::XMMatrixRotationAxis(DirectX::XMVectorSet(axis.x,axis.y,axis.z,0.0f),DirectX::XM_PI);
    }

    const DirectX::XMMATRIX rotation=DirectX::XMMatrixRotationX(radians(model.rotation.x))
        *DirectX::XMMatrixRotationY(radians(model.rotation.y))
        *DirectX::XMMatrixRotationZ(radians(model.rotation.z))*delta;
    DirectX::XMFLOAT4X4 rotationData{};
    DirectX::XMStoreFloat4x4(&rotationData,rotation);
    const float sinY=std::clamp(-rotationData._13,-1.0f,1.0f);
    const float y=std::asin(sinY);
    const float cosY=std::cos(y);
    float x{},z{};
    if(std::abs(cosY)>1.0e-5f) {
        x=std::atan2(rotationData._23,rotationData._33);
        z=std::atan2(rotationData._12,rotationData._11);
    } else {
        z=std::atan2(-rotationData._21,rotationData._22);
    }
    model.rotation={x*180.0f/DirectX::XM_PI,y*180.0f/DirectX::XM_PI,z*180.0f/DirectX::XM_PI};

    const Vec3 offset=faceCenter-model.position;
    DirectX::XMVECTOR rotatedOffset=DirectX::XMVector3TransformNormal(
        DirectX::XMVectorSet(offset.x,offset.y,offset.z,0.0f),delta);
    DirectX::XMFLOAT3 rotatedData{};
    DirectX::XMStoreFloat3(&rotatedData,rotatedOffset);
    const Vec3 rotatedCenter=model.position+Vec3{rotatedData.x,rotatedData.y,rotatedData.z};
    model.position+=Vec3{faceCenter.x-rotatedCenter.x,faceCenter.y-rotatedCenter.y,-rotatedCenter.z};
    return true;
}
std::string formatDuration(double seconds) {
    if(!std::isfinite(seconds)||seconds<0.0) return "Unavailable";
    const auto total=static_cast<std::uint64_t>(std::llround(seconds));
    const auto days=total/86400;
    const auto hours=(total%86400)/3600;
    const auto minutes=(total%3600)/60;
    const auto remainder=total%60;
    std::ostringstream out;
    if(days) out<<days<<"d ";
    out<<std::setfill('0')<<std::setw(2)<<hours<<":"<<std::setw(2)<<minutes<<":"<<std::setw(2)<<remainder;
    return out.str();
}
}
int MaxSliceApp::run(HINSTANCE instance,int showCommand) {
    instance_=instance;
    std::array<wchar_t,32768> modulePath{};
    const DWORD moduleLength=GetModuleFileNameW(nullptr,modulePath.data(),static_cast<DWORD>(modulePath.size()));
    if(moduleLength==0||moduleLength>=modulePath.size()) {
        MessageBoxW(nullptr,L"MaxSlice could not determine its project folder for startup configuration.",L"MaxSlice startup error",MB_OK|MB_ICONERROR);
        return 1;
    }
    executablePath_=std::filesystem::path(modulePath.data());
    projectRoot_=executablePath_.parent_path();
    for(auto candidate=projectRoot_;!candidate.empty();candidate=candidate.parent_path()) {
        std::error_code error;
        if(std::filesystem::is_regular_file(candidate/L"CMakeLists.txt",error)&&!error) {
            projectRoot_=candidate;
            break;
        }
        if(candidate.parent_path()==candidate) break;
    }
    ImGui_ImplWin32_EnableDpiAwareness();
    if(!createWindow(instance,showCommand))return 1;
    if(!createDevice()){
        const std::string message = deviceError_.empty() ? "Direct3D 11 device creation failed." : deviceError_;
        const std::wstring wide = widen(message);
        MessageBoxW(hwnd_, wide.c_str(), L"MaxSlice - Graphics initialization failed", MB_OK | MB_ICONERROR);
        shutdown();return 1;
    }
    IMGUI_CHECKVERSION();ImGui::CreateContext();ImGuiIO& io=ImGui::GetIO();io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;io.IniFilename="MaxSliceNative.ini";styleImGui();
    imguiWin32Initialized_=ImGui_ImplWin32_Init(hwnd_);
    if(imguiWin32Initialized_) imguiDx11Initialized_=ImGui_ImplDX11_Init(device_.Get(),context_.Get());
    if(!imguiWin32Initialized_||!imguiDx11Initialized_){
        const char* failedBackend = !imguiWin32Initialized_ ? "Win32" : "Direct3D 11";
        const std::wstring message = widen(std::string("Dear ImGui could not initialize its ") + failedBackend + " backend.");
        MessageBoxW(hwnd_, message.c_str(), L"MaxSlice - UI initialization failed", MB_OK | MB_ICONERROR);
        shutdown();return 2;
    }
    if(!viewport_.initialize(device_.Get(),context_.Get())){
        setError("Could not initialize the Direct3D 11 viewport.\n" + viewport_.lastError());
        viewportErrorReported_=true;
    }
    try {
        buildPlateModel_=loadMesh(executablePath_.parent_path()/L"assets"/L"qidi_xmax_original_bed.stl");
        buildPlateModel_.position={150.0f,125.0f,-0.5f};
        buildPlateModel_.visible=true;
        buildPlateLoaded_=true;
    } catch(const std::exception& e) {
        setError(std::string("Could not load the QIDI X-MAX build plate model: ")+e.what());
    }
    enginePath_=detectEngine(projectRoot_);
    if(enginePath_.empty()) startPrusaSlicerSetup();
    MSG msg{};while(running_) {while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);if(msg.message==WM_QUIT)running_=false;}if(!running_)break;pollSliceJob();pollQidiTask();pollPrusaSlicerSetup();frame();}
    shutdown();return static_cast<int>(msg.wParam);
}
bool MaxSliceApp::createWindow(HINSTANCE instance,int showCommand) {
    WNDCLASSEXW wc{sizeof(wc)};wc.style=CS_CLASSDC;wc.lpfnWndProc=WindowProc;wc.hInstance=instance;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.lpszClassName=WindowClassName;
    if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    hwnd_=CreateWindowW(WindowClassName,L"MaxSlice Native 2.0.2 | QIDI X-MAX Original",WS_OVERLAPPEDWINDOW,100,60,1600,980,nullptr,nullptr,instance,nullptr);
    if(!hwnd_){UnregisterClassW(WindowClassName,instance);return false;}
    ShowWindow(hwnd_,showCommand);UpdateWindow(hwnd_);return true;
}
bool MaxSliceApp::createDevice() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount=2;
    sd.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow=hwnd_;
    sd.SampleDesc.Count=1;
    sd.Windowed=TRUE;
    const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_1};
    D3D_FEATURE_LEVEL level{};
    UINT flags=0;
#ifdef _DEBUG
    flags|=D3D11_CREATE_DEVICE_DEBUG;
#endif
    HRESULT hr=E_FAIL;
    auto attempt = [&](D3D_DRIVER_TYPE driver, DXGI_SWAP_EFFECT effect, UINT createFlags) {
        swapChain_.Reset(); device_.Reset(); context_.Reset();
        sd.SwapEffect=effect;
        return D3D11CreateDeviceAndSwapChain(nullptr,driver,nullptr,createFlags,levels,2,D3D11_SDK_VERSION,
                                             &sd,&swapChain_,&device_,&level,&context_);
    };
    // Try hardware with the modern flip model, then legacy blt-model swap chain.
    hr=attempt(D3D_DRIVER_TYPE_HARDWARE,DXGI_SWAP_EFFECT_FLIP_DISCARD,flags);
    if(FAILED(hr)&&flags!=0)hr=attempt(D3D_DRIVER_TYPE_HARDWARE,DXGI_SWAP_EFFECT_FLIP_DISCARD,0);
    if(FAILED(hr))hr=attempt(D3D_DRIVER_TYPE_HARDWARE,DXGI_SWAP_EFFECT_DISCARD,0);
    // WARP is a software renderer fallback for machines with broken/outdated graphics drivers.
    if(FAILED(hr))hr=attempt(D3D_DRIVER_TYPE_WARP,DXGI_SWAP_EFFECT_DISCARD,0);
    if(FAILED(hr)) {
        std::ostringstream out;
        out << "D3D11CreateDeviceAndSwapChain failed with HRESULT 0x" << std::uppercase << std::hex
            << std::setw(8) << std::setfill('0') << static_cast<unsigned long>(hr)
            << ". Update the graphics driver and verify that Windows has a Direct3D 11-capable adapter.";
        deviceError_=out.str();
        return false;
    }
    if(!createMainTarget()) {
        deviceError_="The D3D11 device was created, but the main swap-chain render target could not be created.";
        return false;
    }
    return true;
}
bool MaxSliceApp::createMainTarget() {
    ComPtr<ID3D11Texture2D> bb;
    if(FAILED(swapChain_->GetBuffer(0,IID_PPV_ARGS(&bb))))return false;
    if(FAILED(device_->CreateRenderTargetView(bb.Get(),nullptr,&mainRtv_)))return false;
    RECT r{};GetClientRect(hwnd_,&r);swapWidth_=r.right-r.left;swapHeight_=r.bottom-r.top;
    return true;
}
void MaxSliceApp::frame() {
    RECT client{};GetClientRect(hwnd_,&client);const int cw=client.right-client.left,ch=client.bottom-client.top;
    if(cw<=0||ch<=0)return;
    if(cw!=swapWidth_||ch!=swapHeight_) {
        context_->OMSetRenderTargets(0,nullptr,nullptr);mainRtv_.Reset();
        if(FAILED(swapChain_->ResizeBuffers(0,static_cast<UINT>(cw),static_cast<UINT>(ch),DXGI_FORMAT_UNKNOWN,0))||!createMainTarget())return;
    }
    if(!mainRtv_)return;
    ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ImGui::NewFrame();ImGuizmo::BeginFrame();drawUi();
    ImGui::Render();const float clear[4]={0.045f,0.052f,0.068f,1};context_->OMSetRenderTargets(1,mainRtv_.GetAddressOf(),nullptr);context_->ClearRenderTargetView(mainRtv_.Get(),clear);ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());swapChain_->Present(1,0);
}
void MaxSliceApp::drawUi() {
    // The app owns the full client area; avoid viewport/docking-only ImGui APIs.
    ImGui::SetNextWindowPos(ImVec2(0.0f,0.0f));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("MaxSliceRoot",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus|ImGuiWindowFlags_NoNavFocus);
    drawToolbar();const float availableY=ImGui::GetContentRegionAvail().y;const float bottomH=std::min(170.0f,std::max(110.0f,availableY*0.25f));const float totalW=ImGui::GetContentRegionAvail().x;const float h=std::max(180.0f,availableY-bottomH-8);const float left=315,right=310;const float center=std::max(280.0f,totalW-left-right-16);
    ImGui::BeginChild("Objects",ImVec2(left,h),ImGuiChildFlags_Borders,ImGuiWindowFlags_AlwaysVerticalScrollbar);drawObjectsPanel(left);ImGui::EndChild();ImGui::SameLine();ImGui::BeginChild("Viewport",ImVec2(center,h),ImGuiChildFlags_Borders);drawViewportPanel(center);ImGui::EndChild();ImGui::SameLine();ImGui::BeginChild("Settings",ImVec2(right,h),ImGuiChildFlags_Borders);drawSettingsPanel(right);ImGui::EndChild();
    ImGui::BeginChild("Bottom",ImVec2(0,bottomH),ImGuiChildFlags_Borders);drawBottomPanel();ImGui::EndChild();
    drawPrinterStoragePopup();
    ImGui::End();
    drawGCodeNodeEditor();
    if(!error_.empty()){ImGui::OpenPopup("MaxSlice error");}if(ImGui::BeginPopupModal("MaxSlice error",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){ImGui::TextWrapped("%s",error_.c_str());if(ImGui::Button("Close")){error_.clear();ImGui::CloseCurrentPopup();}ImGui::EndPopup();}
}
void MaxSliceApp::drawToolbar() {
    ImGui::BeginGroup();ImGui::TextColored({0.40f,0.76f,0.98f,1},"MAXSLICE");ImGui::SameLine();ImGui::TextDisabled("NATIVE  /  QIDI X-MAX ORIGINAL");ImGui::EndGroup();ImGui::SameLine(0,30);
    if(ImGui::Button("Open project"))openProject();ImGui::SameLine();if(ImGui::Button("Save project"))saveProject();    ImGui::SameLine();
    ImGui::BeginDisabled(!slicedGCodeAvailable_);
    if(ImGui::Button("G-code nodes"))gcodeNodeEditorOpen_=true;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("|");ImGui::SameLine();
    if(ImGui::Button("Auto arrange")&&!models_.empty()){arrangeModels(models_);status_="Models arranged on the build plate.";}ImGui::SameLine();
    ImGui::TextDisabled("300 × 250 × 300 mm");ImGui::SameLine();ImGui::TextDisabled("%.0f FPS",ImGui::GetIO().Framerate);ImGui::SameLine();
    if(enginePath_.empty()) {
        ImGui::TextColored({1,0.68f,0.32f,1},slicerSetupBusy_?"Setting up PrusaSlicer...":"PrusaSlicer unavailable");
        if(!slicerSetupBusy_) {
            ImGui::SameLine();
            if(ImGui::SmallButton("Retry setup")) startPrusaSlicerSetup();
        }
    } else ImGui::TextColored({0.35f,0.78f,0.52f,1},"PrusaSlicer ready");
    ImGui::SameLine();
    if(ImGui::Button("##PrinterStorageFolder",ImVec2(34,28))) ImGui::OpenPopup("Printer storage");
    const ImVec2 iconMin=ImGui::GetItemRectMin();
    ImDrawList* drawList=ImGui::GetWindowDrawList();
    const ImU32 folderColor=ImGui::GetColorU32(ImVec4(0.94f,0.66f,0.25f,1.0f));
    drawList->AddRectFilled(ImVec2(iconMin.x+7,iconMin.y+11),ImVec2(iconMin.x+27,iconMin.y+22),folderColor,2.0f);
    drawList->AddRectFilled(ImVec2(iconMin.x+8,iconMin.y+7),ImVec2(iconMin.x+17,iconMin.y+13),folderColor,2.0f);
    drawList->AddRect(ImVec2(iconMin.x+7,iconMin.y+10),ImVec2(iconMin.x+27,iconMin.y+22),ImGui::GetColorU32(ImGuiCol_Border),2.0f);
    if(ImGui::IsItemHovered()) ImGui::SetTooltip("Open printer storage");
    ImGui::Separator();
}
void MaxSliceApp::drawObjectsPanel(float) {
    ImGui::Text("OBJECTS");
    ImGui::SameLine();
    ImGui::TextDisabled("%zu models",models_.size());
    if(ImGui::Button("Import models",ImVec2(-1,0))) importModels();

    const float listHeight=std::clamp(ImGui::GetContentRegionAvail().y*0.28f,90.0f,165.0f);
    if(ImGui::BeginTable("objectsTable",2,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_ScrollY,ImVec2(0,listHeight))) {
        ImGui::TableSetupColumn("Model",ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Visible",ImGuiTableColumnFlags_WidthFixed,52);
        ImGui::TableHeadersRow();
        for(std::size_t i=0;i<models_.size();i++) {
            auto& model=models_[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if(ImGui::Selectable(model.name.c_str(),model.selected)) {
                for(auto& other:models_) other.selected=false;
                model.selected=true;
            }
            if(ImGui::BeginPopupContextItem("ModelProperties")) {
                const Bounds bounds=model.worldBounds();
                const Vec3 size=bounds.size();
                ImGui::TextUnformatted(model.name.c_str());
                ImGui::Separator();
                ImGui::Text("Triangles: %zu",model.vertices.size()/3);
                ImGui::Text("Vertices: %zu",model.vertices.size());
                ImGui::Text("Size: %.2f × %.2f × %.2f mm",size.x,size.y,size.z);
                ImGui::Text("Position: %.2f, %.2f, %.2f",model.position.x,model.position.y,model.position.z);
                ImGui::Text("Rotation: %.2f, %.2f, %.2f°",model.rotation.x,model.rotation.y,model.rotation.z);
                ImGui::Text("Scale: %.3f, %.3f, %.3f",model.scale.x,model.scale.y,model.scale.z);
                ImGui::TextWrapped("Source: %s",model.source.string().c_str());
                ImGui::EndPopup();
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::Checkbox("##visible",&model.visible);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    const auto selected=std::find_if(models_.begin(),models_.end(),[](const MeshModel& model){return model.selected;});
    const int selectedIndex=selected==models_.end()?-1:static_cast<int>(selected-models_.begin());
    ImGui::SeparatorText("TRANSFORM");
    if(selectedIndex>=0) {
        const char* axes[]={"X","Y","Z"};
        const ImGuiDir negativeDirections[]={ImGuiDir_Left,ImGuiDir_Down,ImGuiDir_Down};
        const ImGuiDir positiveDirections[]={ImGuiDir_Right,ImGuiDir_Up,ImGuiDir_Up};
        auto drawVectorControls=[&](const char* label,Vec3& values,float step,float minimum,float maximum) {
            ImGui::TextDisabled("%s",label);
            const std::string tableId=std::string("##")+label+"Controls";
            if(!ImGui::BeginTable(tableId.c_str(),4,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_BordersInnerV)) return;
            ImGui::TableSetupColumn("Axis",ImGuiTableColumnFlags_WidthFixed,22.0f);
            ImGui::TableSetupColumn("##minus",ImGuiTableColumnFlags_WidthFixed,28.0f);
            ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("##plus",ImGuiTableColumnFlags_WidthFixed,28.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(2.0f,2.0f));
            for(int axis=0;axis<3;axis++) {
                float& component=axis==0?values.x:(axis==1?values.y:values.z);
                ImGui::TableNextRow();
                ImGui::PushID(axis);
                ImGui::TableSetColumnIndex(0);
                ImGui::TextDisabled("%s",axes[axis]);
                ImGui::TableSetColumnIndex(1);
                if(ImGui::ArrowButton("##minus",negativeDirections[axis])) component=std::clamp(component-step,minimum,maximum);
                ImGui::TableSetColumnIndex(2);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                ImGui::DragFloat("##value",&component,step,minimum,maximum,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                ImGui::TableSetColumnIndex(3);
                if(ImGui::ArrowButton("##plus",positiveDirections[axis])) component=std::clamp(component+step,minimum,maximum);
                ImGui::PopID();
            }
            ImGui::PopStyleVar();
            ImGui::EndTable();
        };
        drawVectorControls("Position",models_[selectedIndex].position,0.5f,-300.0f,600.0f);
        drawVectorControls("Rotation",models_[selectedIndex].rotation,1.0f,-360.0f,360.0f);
        drawVectorControls("Scale",models_[selectedIndex].scale,0.05f,0.01f,20.0f);
        if(ImGui::Button("Center on bed",ImVec2(118,0))) centerOnBed(models_[selectedIndex]);
        ImGui::SameLine();
        if(ImGui::Button("Drop to bed",ImVec2(118,0))) dropToBed(models_[selectedIndex]);
        ImGui::Spacing();
        ImGui::BeginDisabled(!models_[selectedIndex].visible||showGcode_);
        if(ImGui::Button(facePlacementActive_?"Cancel face pick":"Put on face",ImVec2(-1,0))) {
            facePlacementActive_=!facePlacementActive_;
            status_=facePlacementActive_?"Click a face on the selected model to place it on the build plate.":"Face placement cancelled.";
        }
        ImGui::EndDisabled();
        if(ImGui::Button("Frame object",ImVec2(-1,0))) frameCameraOnModel(camera_,models_[selectedIndex]);
        ImGui::Spacing();
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputInt("Copies to add",&copyCount_,1,5);
        copyCount_=std::clamp(copyCount_,1,50);
        if(ImGui::Button("Randomly place copies",ImVec2(-1,0))) {
            const std::size_t created=addRandomCopies(models_,static_cast<std::size_t>(selectedIndex),copyCount_);
            status_=created==static_cast<std::size_t>(copyCount_)
                ?"Added "+std::to_string(created)+" randomly placed, non-overlapping copies."
                :"Added "+std::to_string(created)+" of "+std::to_string(copyCount_)+" copies; no more non-overlapping plate positions were available.";
        }
        if(ImGui::Button("Best-print orientation + copies",ImVec2(-1,0))) {
            const std::size_t created=addOrientedCopies(models_,static_cast<std::size_t>(selectedIndex),copyCount_);
            status_=created==static_cast<std::size_t>(copyCount_)
                ?"Oriented the selected object using its largest face and arranged "+std::to_string(created)+" copies."
                :(created>0?"Oriented the selected object and arranged "+std::to_string(created)+" of "+std::to_string(copyCount_)+" requested copies."
                           :"Could not orient and fit the selected object and copies on the build plate.");
        }
    } else {
        ImGui::TextDisabled("Select a model to edit its position, rotation and scale.");
    }

    if(models_.size()>0) {
        ImGui::Spacing();
        ImGui::SeparatorText("PLATE STATUS");
        const auto problems=checkBuildVolume(models_);
        if(problems.empty()) ImGui::TextColored({0.35f,0.80f,0.55f,1},"All visible models fit.");
        else {
            ImGui::TextColored({1,0.55f,0.35f,1},"%zu model(s) outside build volume",problems.size());
            for(const auto& problem:problems) ImGui::BulletText("%s",problem.c_str());
        }
    }
    if(selectedIndex>=0) {
        ImGui::Spacing();
        if(ImGui::Button("Duplicate",ImVec2(112,0))) {
            auto copy=models_[selectedIndex];
            copy.id=static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
            copy.name+=" copy";
            copy.position.x+=8;
            copy.position.y+=8;
            copy.selected=true;
            models_[selectedIndex].selected=false;
            models_.push_back(std::move(copy));
        }
        ImGui::SameLine();
        if(ImGui::Button("Remove",ImVec2(112,0))) {
            viewport_.invalidateModel(models_[selectedIndex].id);
            models_.erase(models_.begin()+selectedIndex);
        }
    }
}
void MaxSliceApp::resetLayerPreview() {
    layerHeights_.clear();
    for(const auto& segment:gcode_.segments)
        if(segment.extrusion) layerHeights_.push_back(segment.layerZ);
    std::sort(layerHeights_.begin(),layerHeights_.end());
    layerHeights_.erase(std::unique(layerHeights_.begin(),layerHeights_.end(),[](float a,float b) {
        return std::abs(a-b)<0.001f;
    }),layerHeights_.end());
    currentLayerIndex_=0;
    currentLayerOnly_=false;
    layerPlayback_=false;
    layerPlaybackElapsed_=0.0f;
}
void MaxSliceApp::drawViewportPanel(float) {
    bool openBuildPlateSettings=false;
    bool openPreviewOptions=false;
    if(facePlacementActive_) {
        const auto selected=std::find_if(models_.begin(),models_.end(),[](const MeshModel& model){return model.selected&&model.visible;});
        if(showGcode_||selected==models_.end()) {
            facePlacementActive_=false;
            status_="Face placement cancelled because no visible model is selected.";
        }
    }
    ImGui::Text("BUILD PLATE");
    if(!gcode_.segments.empty()) {
        ImGui::SameLine();
        if(ImGui::SmallButton(showGcode_?"Toolpath preview: ON":"Toolpath preview: OFF")) {
            showGcode_=!showGcode_;
            if(!showGcode_) layerPlayback_=false;
        }
    }
    ImGui::SameLine();
    if(models_.empty()) ImGui::BeginDisabled();
    if(ImGui::SmallButton("Frame object")) {
        auto model=std::find_if(models_.begin(),models_.end(),[](const MeshModel& item){return item.selected&&item.visible;});
        if(model==models_.end()) model=std::find_if(models_.begin(),models_.end(),[](const MeshModel& item){return item.visible;});
        if(model!=models_.end()) frameCameraOnModel(camera_,*model);
    }
    if(models_.empty()) ImGui::EndDisabled();
    ImGui::SameLine();
    if(ImGui::SmallButton("Reset view"))camera_={};
    ImGui::SameLine();
    ImGui::TextDisabled("Right-click plate for options");
    if(showGcode_&&!gcode_.segments.empty()&&!layerHeights_.empty()) {
        if(layerPlayback_) {
            layerPlaybackElapsed_+=ImGui::GetIO().DeltaTime;
            const float secondsPerLayer=1.0f/std::max(layerPlaybackSpeed_,0.1f);
            while(layerPlaybackElapsed_>=secondsPerLayer) {
                layerPlaybackElapsed_-=secondsPerLayer;
                if(currentLayerIndex_+1>=static_cast<int>(layerHeights_.size())) {
                    currentLayerIndex_=static_cast<int>(layerHeights_.size())-1;
                    layerPlayback_=false;
                    layerPlaybackElapsed_=0.0f;
                    break;
                }
                ++currentLayerIndex_;
            }
        }
        currentLayerIndex_=std::clamp(currentLayerIndex_,0,static_cast<int>(layerHeights_.size())-1);
        ImGui::Separator();
        ImGui::TextUnformatted("Layer");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if(ImGui::SliderInt("##Layer",&currentLayerIndex_,0,static_cast<int>(layerHeights_.size())-1,"%d")) {
            layerPlayback_=false;
            layerPlaybackElapsed_=0.0f;
        }
        if(ImGui::SmallButton("Previous")) {
            layerPlayback_=false;
            currentLayerIndex_=std::max(0,currentLayerIndex_-1);
        }
        ImGui::SameLine();
        if(ImGui::SmallButton(layerPlayback_?"Pause":"Play")) {
            if(layerPlayback_) layerPlayback_=false;
            else {
                if(currentLayerIndex_>=static_cast<int>(layerHeights_.size())-1) currentLayerIndex_=0;
                layerPlaybackElapsed_=0.0f;
                layerPlayback_=true;
            }
        }
        ImGui::SameLine();
        if(ImGui::SmallButton("Next")) {
            layerPlayback_=false;
            currentLayerIndex_=std::min(static_cast<int>(layerHeights_.size())-1,currentLayerIndex_+1);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Current layer only",&currentLayerOnly_);
        ImGui::TextUnformatted("Playback speed");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        ImGui::SliderFloat("##LayerPlaybackSpeed",&layerPlaybackSpeed_,1.0f,30.0f,"%.0f layers/s");
        const float selectedLayerZ=layerHeights_[static_cast<std::size_t>(currentLayerIndex_)];
        previewPalette_.layerFilterEnabled=true;
        previewPalette_.layerMinZ=currentLayerOnly_?selectedLayerZ-0.001f:layerHeights_.front()-0.001f;
        previewPalette_.layerMaxZ=selectedLayerZ+0.001f;
        ImGui::Text("Layer %d / %d  |  Z %.2f mm",currentLayerIndex_+1,static_cast<int>(layerHeights_.size()),selectedLayerZ);
        if(gcode_.previewTruncated) ImGui::TextColored({1.0f,0.68f,0.32f,1},"Layer playback is limited to the previewed portion of this file.");
    } else {
        previewPalette_.layerFilterEnabled=false;
        layerPlayback_=false;
    }
    auto gizmoModel=std::find_if(models_.begin(),models_.end(),[](const MeshModel& model){return model.selected&&model.visible;});
    const bool showTransformGizmo=gizmoModel!=models_.end()&&!showGcode_;
    if(showTransformGizmo) {
        ImGui::TextDisabled("Transform gizmo:");
        ImGui::SameLine();
        if(ImGui::RadioButton("Move",gizmoMode_==GizmoMode::Translate)) gizmoMode_=GizmoMode::Translate;
        ImGui::SameLine();
        if(ImGui::RadioButton("Rotate",gizmoMode_==GizmoMode::Rotate)) gizmoMode_=GizmoMode::Rotate;
        ImGui::SameLine();
        if(ImGui::RadioButton("Scale",gizmoMode_==GizmoMode::Scale)) gizmoMode_=GizmoMode::Scale;
    }
    ImVec2 avail=ImGui::GetContentRegionAvail();avail.x=std::max(120.0f,avail.x);avail.y=std::max(120.0f,avail.y);
    const int viewportWidth=static_cast<int>(avail.x),viewportHeight=static_cast<int>(avail.y);
    viewport_.render(models_,buildPlateLoaded_?&buildPlateModel_:nullptr,showGcode_&&!gcode_.segments.empty()?&gcode_:nullptr,previewPalette_,plateViewSettings_,camera_,viewportWidth,viewportHeight);
    if(!viewport_.lastError().empty() && !viewportErrorReported_ && error_.empty()) {
        setError("The 3D viewport could not create its render target.\n" + viewport_.lastError());
        viewportErrorReported_=true;
    }
    ImVec2 imageMin{};
    if(viewport_.texture()) {
        ImGui::Image(ImTextureRef((ImTextureID)(intptr_t)viewport_.texture()),avail,ImVec2(0,0),ImVec2(1,1));
        imageMin=ImGui::GetItemRectMin();
        if(ImGui::BeginPopupContextItem("Build plate view menu",ImGuiPopupFlags_MouseButtonRight)) {
            ImGui::TextDisabled("BUILD PLATE");
            ImGui::Separator();
            if(ImGui::MenuItem("Build plate settings...")) openBuildPlateSettings=true;
            if(ImGui::MenuItem("Preview options...")) openPreviewOptions=true;
            if(!gcode_.segments.empty()) {
                if(ImGui::MenuItem(showGcode_?"Hide toolpath preview":"Show toolpath preview")) {
                    showGcode_=!showGcode_;
                    if(!showGcode_) layerPlayback_=false;
                }
            }
            ImGui::EndPopup();
        }
        if(openBuildPlateSettings) ImGui::OpenPopup("Build plate view settings");
        if(openPreviewOptions) ImGui::OpenPopup("Preview options");
        ImGui::SetNextWindowSize(ImVec2(320.0f,0.0f),ImGuiCond_Appearing);
        if(ImGui::BeginPopup("Build plate view settings")) {
            ImGui::TextUnformatted("BUILD PLATE VIEW");
            ImGui::SeparatorText("Measurements");
            ImGui::Checkbox("Show measurements",&plateViewSettings_.showMeasurements);
            ImGui::BeginDisabled(!plateViewSettings_.showMeasurements);
            ImGui::SliderInt("Increment (mm)",&plateViewSettings_.measurementIncrementMm,5,50);
            static constexpr const char* unitNames[]={"Millimeters (mm)","Centimeters (cm)","Inches (in)"};
            plateViewSettings_.unitIndex=std::clamp(plateViewSettings_.unitIndex,0,2);
            ImGui::Combo("Units",&plateViewSettings_.unitIndex,unitNames,3);
            ImGui::Checkbox("Text follows camera",&plateViewSettings_.textFollowsCamera);
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("On: labels face the camera. Off: labels stay aligned to the ruler plane and rotate with the plate.");
            ImGui::SliderFloat("Opacity (%)",&plateViewSettings_.measurementOpacity,5.0f,100.0f,"%.0f%%",ImGuiSliderFlags_AlwaysClamp);
            plateViewSettings_.measurementOpacity=std::clamp(plateViewSettings_.measurementOpacity,5.0f,100.0f);
            ImGui::ColorEdit3("Ruler color",plateViewSettings_.measurementColor.data());
            ImGui::TextDisabled("Show axes:");
            ImGui::SameLine();
            ImGui::Checkbox("X",&plateViewSettings_.measurementAxes[0]);
            ImGui::SameLine();
            ImGui::Checkbox("Y",&plateViewSettings_.measurementAxes[1]);
            ImGui::SameLine();
            ImGui::Checkbox("Z",&plateViewSettings_.measurementAxes[2]);
            ImGui::EndDisabled();
            ImGui::SeparatorText("Build plate");
            ImGui::Checkbox("Show simple grid",&plateViewSettings_.showGrid);
            ImGui::SliderInt("Grid spacing (mm)",&plateViewSettings_.gridSpacingMm,2,50);
            ImGui::SliderFloat("Grid brightness",&plateViewSettings_.gridBrightness,0.0f,1.5f,"%.2fx");
            ImGui::Checkbox("Show QIDI build plate model",&plateViewSettings_.showBuildPlateModel);
            ImGui::SeparatorText("Camera controls");
            static constexpr const char* cameraButtonNames[]={"Middle mouse button (current)","Right mouse button"};
            plateViewSettings_.cameraButtonIndex=std::clamp(plateViewSettings_.cameraButtonIndex,0,1);
            ImGui::Combo("Orbit / pan button",&plateViewSettings_.cameraButtonIndex,cameraButtonNames,2);
            ImGui::TextDisabled("Hold Shift while dragging to pan; drag without Shift to orbit.");
            ImGui::EndPopup();
        }
        ImGui::SetNextWindowSize(ImVec2(300.0f,460.0f),ImGuiCond_Appearing);
        if(ImGui::BeginPopup("Preview options")) {
            static constexpr const char* featureNames[]={"Other","Outer wall","Inner wall","Infill","Solid infill","Top surface","Bottom surface","Support","Bridge","Travel"};
            static constexpr const char* sectionOptions[]={"Off","X-axis cut","Y-axis cut","Z-axis cut"};
            ImGui::Text("TOOLPATH PREVIEW");
            ImGui::Separator();
            ImGui::SliderFloat("Bead thickness",&previewPalette_.beadScale,0.2f,2.0f,"%.2fx");
            ImGui::Checkbox("Color by nozzle temperature",&previewPalette_.temperatureMode);
            if(previewPalette_.temperatureMode) {
                if(gcode_.hasNozzleTemperature) {
                    ImGui::Text("Commanded nozzle temperature");
                    const ImVec2 origin=ImGui::GetCursorScreenPos();
                    const float width=ImGui::GetContentRegionAvail().x;
                    constexpr int steps=48;
                    for(int i=0;i<steps;i++) {
                        const float t0=static_cast<float>(i)/steps;
                        const float t1=static_cast<float>(i+1)/steps;
                        const ImVec4 color=temperatureColor((t0+t1)*0.5f);
                        ImGui::GetWindowDrawList()->AddRectFilled(
                            {origin.x+width*t0,origin.y},
                            {origin.x+width*t1,origin.y+12.0f},
                            ImGui::ColorConvertFloat4ToU32(color));
                    }
                    ImGui::Dummy({width,12.0f});
                    ImGui::Text("%.0f °C",gcode_.minNozzleTemperature);
                    ImGui::SameLine(ImGui::GetCursorPosX()+std::max(0.0f,width-80.0f));
                    ImGui::Text("%.0f °C",gcode_.maxNozzleTemperature);
                } else {
                    ImGui::TextWrapped("This G-code has no M104/M109 nozzle setpoints.");
                }
            }
            ImGui::Combo("Section axis",&previewPalette_.sectionAxis,sectionOptions,4);
            if(previewPalette_.sectionAxis!=0) {
                const float axisMaximum=previewPalette_.sectionAxis==2?250.0f:300.0f;
                previewPalette_.sectionPosition=std::clamp(previewPalette_.sectionPosition,0.0f,axisMaximum);
                ImGui::SliderFloat("Cut position",&previewPalette_.sectionPosition,0.0f,axisMaximum,"%.1f mm");
                const char* sideLabel=previewPalette_.sectionAxis==1?"Keep +X side":(previewPalette_.sectionAxis==2?"Keep +Y side":"Keep +Z side");
                ImGui::Checkbox(sideLabel,&previewPalette_.keepPositiveSide);
            }
            ImGui::SeparatorText("FEATURES");
            ImGui::BeginChild("PreviewFeatureList",ImVec2(0,190),ImGuiChildFlags_Borders);
            for(std::size_t i=0;i<previewPalette_.colors.size();i++) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::Checkbox("##enabled",&previewPalette_.enabled[i]);
                ImGui::SameLine();
                ImGui::TextUnformatted(featureNames[i]);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(64.0f);
                ImGui::ColorEdit4("##color",previewPalette_.colors[i].data(),ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_AlphaBar);
                ImGui::PopID();
            }
            ImGui::EndChild();
            ImGui::EndPopup();
        }
        DirectX::XMMATRIX rulerView,rulerProjection;
        buildCameraMatrices(camera_,viewportWidth,viewportHeight,rulerView,rulerProjection);
        const ImVec4 rulerColor{
            plateViewSettings_.measurementColor[0],
            plateViewSettings_.measurementColor[1],
            plateViewSettings_.measurementColor[2],
            plateViewSettings_.measurementColor[3]*plateViewSettings_.measurementOpacity/100.0f
        };
        const ImU32 rulerTextColor=ImGui::GetColorU32(rulerColor);
        const float rulerFontSize=ImGui::GetFontSize()*0.78f;
        const int rulerIncrement=std::clamp(plateViewSettings_.measurementIncrementMm,5,50);
        const int rulerLabelInterval=std::max(100,rulerIncrement*10);
        static constexpr const char* axisNames[]={"X","Y","Z"};
        auto drawRulerText=[&](const std::string& text,float screenX,float screenY) {
            const ImVec2 size=ImGui::CalcTextSize(text.c_str());
            ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(),rulerFontSize,
                ImVec2(imageMin.x+screenX-size.x*0.5f,imageMin.y+screenY-size.y*0.5f),rulerTextColor,text.c_str());
        };
        if(plateViewSettings_.showMeasurements&&plateViewSettings_.textFollowsCamera) {
            for(int axis=0;axis<3;axis++) {
                if(!plateViewSettings_.measurementAxes[static_cast<std::size_t>(axis)]) continue;
                const int maximum=measurementAxisMaximum(axis);
                const int firstLabel=axis==0?0:(maximum>=rulerLabelInterval?rulerLabelInterval:maximum);
                auto addLabel=[&](int value) {
                    std::string label=formatMeasurement(static_cast<float>(value),plateViewSettings_.unitIndex);
                    if(value==firstLabel) label=std::string(axisNames[axis])+" "+label;
                    const DirectX::XMFLOAT3 anchor=measurementAxisPoint(axis,static_cast<float>(value));
                    const DirectX::XMVECTOR projected=DirectX::XMVector3Project(
                        DirectX::XMVectorSet(anchor.x,anchor.y,anchor.z,1.0f),
                        0.0f,0.0f,static_cast<float>(viewportWidth),static_cast<float>(viewportHeight),
                        0.0f,1.0f,rulerProjection,rulerView,DirectX::XMMatrixIdentity());
                    DirectX::XMFLOAT3 screen{};
                    DirectX::XMStoreFloat3(&screen,projected);
                    if(screen.z<0.0f||screen.z>1.0f||screen.x<0.0f||screen.x>=viewportWidth||
                       screen.y<0.0f||screen.y>=viewportHeight) return;
                    drawRulerText(label,screen.x,screen.y);
                };
                for(int value=0;value<=maximum;value+=rulerIncrement)
                    if(value%rulerLabelInterval==0||value==maximum) addLabel(value);
                if(maximum%rulerIncrement!=0) addLabel(maximum);
            }
        }
        if(showTransformGizmo) {
            DirectX::XMMATRIX view,projection;
            buildCameraMatrices(camera_,viewportWidth,viewportHeight,view,projection);
            const DirectX::XMMATRIX gizmoView=DirectX::XMMatrixRotationX(-radians(90.0f))*view;
            const Vec3 localPivot=gizmoModel->localBounds.valid
                ?gizmoModel->localBounds.max+Vec3{0.5f,0.5f,0.5f}:Vec3{};
            const auto pivotOffsetFor=[&](float scaleX,float scaleY,float scaleZ,const Vec3& rotation) {
                return rotateXYZ({localPivot.x*scaleX,localPivot.y*scaleY,localPivot.z*scaleZ},rotation);
            };
            const Vec3 initialPivotOffset=pivotOffsetFor(gizmoModel->scale.x,gizmoModel->scale.y,gizmoModel->scale.z,gizmoModel->rotation);
            const Vec3 gizmoPosition=gizmoModel->position+initialPivotOffset;
            const DirectX::XMMATRIX modelMatrix=DirectX::XMMatrixScaling(gizmoModel->scale.x,gizmoModel->scale.y,gizmoModel->scale.z)
                *DirectX::XMMatrixRotationX(radians(gizmoModel->rotation.x))
                *DirectX::XMMatrixRotationY(radians(gizmoModel->rotation.y))
                *DirectX::XMMatrixRotationZ(radians(gizmoModel->rotation.z))
                *DirectX::XMMatrixTranslation(gizmoPosition.x,gizmoPosition.y,gizmoPosition.z);
            DirectX::XMFLOAT4X4 viewData{},projectionData{},modelData{};
            DirectX::XMStoreFloat4x4(&viewData,gizmoView);
            DirectX::XMStoreFloat4x4(&projectionData,projection);
            DirectX::XMStoreFloat4x4(&modelData,modelMatrix);
            ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
            ImGuizmo::SetRect(imageMin.x,imageMin.y,avail.x,avail.y);
            ImGuizmo::SetOrthographic(false);
            const ImGuizmo::OPERATION operation=gizmoMode_==GizmoMode::Translate?ImGuizmo::TRANSLATE:
                gizmoMode_==GizmoMode::Rotate?ImGuizmo::ROTATE:ImGuizmo::SCALE;
            if(ImGuizmo::Manipulate(&viewData._11,&projectionData._11,operation,ImGuizmo::LOCAL,&modelData._11)) {
                float translation[3]{},rotation[3]{},scale[3]{};
                ImGuizmo::DecomposeMatrixToComponents(&modelData._11,translation,rotation,scale);
                const bool valid=std::all_of(std::begin(translation),std::end(translation),[](float value){return std::isfinite(value);})&&
                    std::all_of(std::begin(rotation),std::end(rotation),[](float value){return std::isfinite(value);})&&
                    std::all_of(std::begin(scale),std::end(scale),[](float value){return std::isfinite(value);});
                if(valid) {
                    const Vec3 nextRotation{rotation[0],rotation[1],rotation[2]};
                    const Vec3 nextScale{
                        std::clamp(std::abs(scale[0]),0.01f,20.0f),
                        std::clamp(std::abs(scale[1]),0.01f,20.0f),
                        std::clamp(std::abs(scale[2]),0.01f,20.0f)
                    };
                    const Vec3 nextPivotOffset=pivotOffsetFor(nextScale.x,nextScale.y,nextScale.z,nextRotation);
                    gizmoModel->position={translation[0]-nextPivotOffset.x,translation[1]-nextPivotOffset.y,translation[2]-nextPivotOffset.z};
                    gizmoModel->rotation=nextRotation;
                    gizmoModel->scale=nextScale;
                }
            }
        }
        if(facePlacementActive_&&!showGcode_) {
            ImGui::GetWindowDrawList()->AddText(ImVec2(imageMin.x+12.0f,imageMin.y+42.0f),
                ImGui::GetColorU32(ImVec4(1.0f,0.78f,0.30f,1.0f)),"FACE PICK: click a face on the selected model");
        }
    } else {
        ImGui::BeginChild("ViewportUnavailable",avail,false,ImGuiWindowFlags_NoScrollbar);
        ImGui::TextWrapped("3D viewport unavailable.\n%s",viewport_.lastError().c_str());
        ImGui::EndChild();
    }
    const bool viewportHovered=viewport_.texture()&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopup)&&
        ImGui::IsMouseHoveringRect(imageMin,ImVec2(imageMin.x+avail.x,imageMin.y+avail.y));
    if(facePlacementActive_&&ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        facePlacementActive_=false;
        status_="Face placement cancelled.";
    }
    if(facePlacementActive_&&!showGcode_&&viewportHovered&&ImGui::IsMouseClicked(ImGuiMouseButton_Left)&&
       !ImGuizmo::IsOver()&&!ImGuizmo::IsUsing()) {
        auto selected=std::find_if(models_.begin(),models_.end(),[](const MeshModel& model){return model.selected&&model.visible;});
        if(selected!=models_.end()&&putFaceOnBed(*selected,camera_,viewportWidth,viewportHeight,imageMin,ImGui::GetIO().MousePos)) {
            facePlacementActive_=false;
            status_="Selected face placed on the build plate.";
        } else {
            status_="No model face was hit. Click a visible face or cancel face placement.";
        }
    }
    if(viewportHovered&&!ImGuizmo::IsOver()&&!ImGuizmo::IsUsing()) {
        const ImGuiMouseButton cameraButton=plateViewSettings_.cameraButtonIndex==1
            ?ImGuiMouseButton_Right:ImGuiMouseButton_Middle;
        if(ImGui::IsMouseDragging(cameraButton)){
            const auto d=ImGui::GetIO().MouseDelta;
            const bool pan=ImGui::IsKeyDown(ImGuiKey_LeftShift)||ImGui::IsKeyDown(ImGuiKey_RightShift);
            if(pan) {
                const float scale=camera_.distance/800.0f;
                const float sinYaw=std::sin(camera_.yaw),cosYaw=std::cos(camera_.yaw);
                const float sinPitch=std::sin(camera_.pitch),cosPitch=std::cos(camera_.pitch);
                const Vec3 screenRight{-cosYaw,0.0f,sinYaw};
                const Vec3 screenUp{-sinYaw*sinPitch,cosPitch,-cosYaw*sinPitch};
                camera_.target=camera_.target+screenRight*(-d.x*scale)+screenUp*(d.y*scale);
            } else {
                camera_.yaw-=d.x*0.006f;
                camera_.pitch=std::clamp(camera_.pitch+d.y*0.006f,-1.35f,1.35f);
            }
        }
        const float wheel=ImGui::GetIO().MouseWheel;if(wheel!=0)camera_.distance=std::clamp(camera_.distance*std::pow(0.88f,wheel),0.05f,3000.0f);
    }
}
void MaxSliceApp::drawSettingsPanel(float) {
    ImGui::Text("PRINT SETTINGS");
    const float sliceButtonHeight=40.0f;
    ImGui::BeginChild("SettingsContent",ImVec2(0,-sliceButtonHeight-ImGui::GetStyle().ItemSpacing.y),false);
    const auto& mats=materials();settings_.materialIndex=std::clamp(settings_.materialIndex,0,static_cast<int>(mats.size())-1);settings_.qualityIndex=std::clamp(settings_.qualityIndex,0,static_cast<int>(qualityNames().size())-1);
    if(ImGui::CollapsingHeader("Printer")) {
        ImGui::Text("QIDI X-MAX Original");
        ImGui::TextDisabled("300 × 250 × 300 mm | Marlin | 1 extruder | 1.75 mm filament");
        ImGui::TextDisabled("0.4 mm nozzle default | 2 mm retraction baseline");
        ImGui::TextWrapped("Verify firmware limits and start/end G-code before printing.");
        const char* nozzles[]={"0.2 mm","0.4 mm","0.6 mm","0.8 mm"};
        const int nozzleIndex=settings_.nozzle<=0.2f?0:(settings_.nozzle<=0.4f?1:(settings_.nozzle<=0.6f?2:3));
        if(ImGui::BeginCombo("Nozzle",nozzles[nozzleIndex])) {
            for(int i=0;i<4;i++) if(ImGui::Selectable(nozzles[i],i==nozzleIndex)) settings_.nozzle=0.2f+0.2f*i;
            ImGui::EndCombo();
        }
        ImGui::DragFloat("Z offset",&settings_.zOffset,0.01f,-2.0f,2.0f,"%.2f mm",ImGuiSliderFlags_AlwaysClamp);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Applied to every generated Z coordinate. Adjust in small steps and test the first layer.");
        ImGui::TextDisabled("Lower/negative = closer to bed; higher/positive = farther away.");
    }
    if(ImGui::CollapsingHeader("Material")) {
        if(ImGui::BeginCombo("Filament",mats[settings_.materialIndex].name)) {
            for(int i=0;i<static_cast<int>(mats.size());i++) if(ImGui::Selectable(mats[i].name,settings_.materialIndex==i)) {
                settings_.materialIndex=i;
                const auto& material=mats[i];
                settings_.nozzleTemperature=material.nozzle;
                settings_.firstLayerNozzleTemperature=material.firstNozzle;
                settings_.bedTemperature=material.bed;
                settings_.firstLayerBedTemperature=material.firstBed;
                settings_.minFanSpeed=material.fan;
                settings_.maxFanSpeed=100;
            }
            ImGui::EndCombo();
        }
    }
    if(ImGui::CollapsingHeader("Quality")) {
        if(ImGui::BeginCombo("Layer profile",qualityNames()[settings_.qualityIndex])) {
            for(int i=0;i<static_cast<int>(qualityNames().size());i++) if(ImGui::Selectable(qualityNames()[i],settings_.qualityIndex==i)) settings_.qualityIndex=i;
            ImGui::EndCombo();
        }
    }
    if(ImGui::CollapsingHeader("Temperature")) {
        ImGui::SliderInt("Nozzle",&settings_.nozzleTemperature,150,300,"%d °C");
        ImGui::SliderInt("First layer nozzle",&settings_.firstLayerNozzleTemperature,150,300,"%d °C");
        ImGui::SliderInt("Bed",&settings_.bedTemperature,0,120,"%d °C");
        ImGui::SliderInt("First layer bed",&settings_.firstLayerBedTemperature,0,120,"%d °C");
        ImGui::Checkbox("Adaptive feature temperature / flow",&settings_.adaptiveFeatureTuning);
        if(settings_.adaptiveFeatureTuning) {
            ImGui::TextWrapped("Uses slicer feature tags. Temperature changes are estimates; verify settings with a test print.");
            ImGui::SliderInt("Overhang temp offset",&settings_.overhangTemperatureOffset,-20,10,"%d °C");
            ImGui::SliderInt("Bridge temp offset",&settings_.bridgeTemperatureOffset,-20,10,"%d °C");
            ImGui::SliderInt("Overhang flow",&settings_.overhangFlowPercent,50,120,"%d%%");
            ImGui::SliderInt("Bridge flow",&settings_.bridgeFlowPercent,50,120,"%d%%");
        }
    }
    if(ImGui::CollapsingHeader("Structure")) {
        ImGui::SliderFloat("Infill",&settings_.infill,0,100,"%.0f%%");
        ImGui::SliderInt("Wall loops",&settings_.walls,1,8);
        ImGui::SliderFloat("Brim",&settings_.brim,0,15,"%.1f mm");
    }
    if(ImGui::CollapsingHeader("Supports")) {
        ImGui::Checkbox("Generate supports",&settings_.supports);
        if(settings_.supports) {
            ImGui::Checkbox("Build plate only",&settings_.supportsBuildPlateOnly);
            ImGui::SliderInt("Overhang angle",&settings_.supportAngle,0,80,"%d°");
        }
    }
    if(ImGui::CollapsingHeader("Cooling")) {
        ImGui::Checkbox("Enable part cooling",&settings_.coolingEnabled);
        ImGui::BeginDisabled(!settings_.coolingEnabled);
        ImGui::SliderInt("Fan off first layers",&settings_.fanOffFirstLayers,0,10);
        ImGui::SliderInt("Minimum fan",&settings_.minFanSpeed,0,settings_.maxFanSpeed,"%d%%");
        ImGui::SliderInt("Maximum fan",&settings_.maxFanSpeed,settings_.minFanSpeed,100,"%d%%");
        ImGui::EndDisabled();
    }
    if(ImGui::CollapsingHeader("Speed")) {
        ImGui::SliderFloat("Wall",&settings_.wallSpeed,15,100,"%.0f mm/s");
        ImGui::SliderFloat("Infill speed",&settings_.infillSpeed,15,120,"%.0f mm/s");
        ImGui::SliderFloat("Travel",&settings_.travelSpeed,30,180,"%.0f mm/s");
    }
    ImGui::EndChild();
    const bool ready=!sliceBusy_&&!models_.empty()&&!enginePath_.empty();
    if(!ready) ImGui::BeginDisabled();
    if(ImGui::Button(sliceBusy_?"Slicing...":"Slice plate",ImVec2(-1,sliceButtonHeight))) slicePlate();
    if(!ready) ImGui::EndDisabled();
}
void MaxSliceApp::drawGCodeNodeEditor() {
    if(!gcodeNodeEditorOpen_||!slicedGCodeAvailable_) return;
    ImGui::SetNextWindowSize(ImVec2(1160.0f,800.0f),ImGuiCond_Appearing);
    if(!ImGui::Begin("Sliced G-code Feature Editor",&gcodeNodeEditorOpen_)) {
        ImGui::End();
        return;
    }

    ImGui::TextDisabled("Nodes are feature sections from the current slice. Links preserve original print order.");
    int lastLayer=-1;
    bool hasSetup=false;
    for(const auto& node:slicedGCodeNodes_) {
        if(node.layer<0) hasSetup=true;
        else lastLayer=std::max(lastLayer,node.layer);
    }
    if(gcodeNodeLayerFilter_>lastLayer) gcodeNodeLayerFilter_=lastLayer;
    std::string layerPreview=gcodeNodeLayerFilter_<0?"Print setup":"Layer "+std::to_string(gcodeNodeLayerFilter_);
    const int previousLayerFilter=gcodeNodeLayerFilter_;
    if(ImGui::BeginCombo("Layer",layerPreview.c_str())) {
        if(hasSetup&&ImGui::Selectable("Print setup",gcodeNodeLayerFilter_<0)) gcodeNodeLayerFilter_=-1;
        for(int layer=0;layer<=lastLayer;layer++) {
            const std::string label="Layer "+std::to_string(layer);
            if(ImGui::Selectable(label.c_str(),gcodeNodeLayerFilter_==layer)) gcodeNodeLayerFilter_=layer;
        }
        ImGui::EndCombo();
    }
    if(previousLayerFilter!=gcodeNodeLayerFilter_) selectedGCodeNodeId_=-1;
    ImGui::SameLine();
    const bool hasEdits=std::any_of(slicedGCodeNodes_.begin(),slicedGCodeNodes_.end(),
        [](const GCodeNode& node){return node.modified;});
    ImGui::BeginDisabled(!hasEdits);
    if(ImGui::Button("Apply edits to sliced G-code")) {
        auto temporary=currentGcode_;
        temporary+=L".nodeedit.tmp";
        try {
            writeGCodeNodeEdits(currentGcode_,temporary,slicedGCodeNodes_);
            auto updatedPreview=parseGCode(temporary);
            auto updatedNodes=buildGCodeNodeGraph(temporary);
            if(!MoveFileExW(temporary.c_str(),currentGcode_.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
                const DWORD error=GetLastError();
                throw std::runtime_error("Could not replace the sliced file with edited G-code. Windows error "+std::to_string(error));
            }
            gcode_=std::move(updatedPreview);
            slicedGCodeNodes_=std::move(updatedNodes);
            resetLayerPreview();
            showGcode_=true;
            status_="Feature edits applied to the sliced G-code and preview.";
        } catch(const std::exception& e) {
            std::error_code cleanupError;
            std::filesystem::remove(temporary,cleanupError);
            setError(std::string("Could not apply G-code node edits: ")+e.what());
        }
    }
    ImGui::EndDisabled();

    const float availableHeight=ImGui::GetContentRegionAvail().y;
    const float canvasHeight=std::clamp(availableHeight-210.0f,240.0f,430.0f);
    if(ImGui::BeginChild("GCodeGraphCanvas",ImVec2(0,canvasHeight),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollWithMouse)) {
        const ImVec2 canvasMin=ImGui::GetCursorScreenPos();
        const ImVec2 canvasSize=ImGui::GetContentRegionAvail();
        const ImVec2 canvasMax(canvasMin.x+canvasSize.x,canvasMin.y+canvasSize.y);
        ImDrawList* draw=ImGui::GetWindowDrawList();
        draw->PushClipRect(canvasMin,canvasMax,true);
        draw->AddRectFilled(canvasMin,canvasMax,IM_COL32(13,17,24,255));
        const float gridStep=36.0f*gcodeCanvasZoom_;
        for(float x=canvasMin.x+std::fmod(gcodeCanvasPanX_,gridStep);x<canvasMax.x;x+=gridStep)
            draw->AddLine(ImVec2(x,canvasMin.y),ImVec2(x,canvasMax.y),IM_COL32(34,42,54,170));
        for(float y=canvasMin.y+std::fmod(gcodeCanvasPanY_,gridStep);y<canvasMax.y;y+=gridStep)
            draw->AddLine(ImVec2(canvasMin.x,y),ImVec2(canvasMax.x,y),IM_COL32(34,42,54,170));
        const std::string laneLabel=gcodeNodeLayerFilter_<0?"PRINT SETUP NODES":"LAYER "+std::to_string(gcodeNodeLayerFilter_)+"  /  FEATURE FLOW";
        draw->AddText(ImVec2(canvasMin.x+16.0f,canvasMin.y+16.0f),IM_COL32(83,190,255,255),laneLabel.c_str());
        const float nodeWidth=240.0f*gcodeCanvasZoom_;
        const float nodeHeight=78.0f*gcodeCanvasZoom_;
        auto nodeScreenPos=[&](const GCodeNode& node) {
            return ImVec2(canvasMin.x+gcodeCanvasPanX_+node.x*gcodeCanvasZoom_,
                          canvasMin.y+gcodeCanvasPanY_+node.y*gcodeCanvasZoom_);
        };
        std::vector<GCodeNode*> visibleNodes;
        for(auto& node:slicedGCodeNodes_) if(node.layer==gcodeNodeLayerFilter_) visibleNodes.push_back(&node);
        for(std::size_t i=1;i<visibleNodes.size();i++) {
            const ImVec2 from=nodeScreenPos(*visibleNodes[i-1]),to=nodeScreenPos(*visibleNodes[i]);
            const ImVec2 p0(from.x+nodeWidth,from.y+nodeHeight*0.5f),p3(to.x,to.y+nodeHeight*0.5f);
            const float bend=std::max(40.0f,std::abs(p3.x-p0.x)*0.45f);
            draw->AddBezierCubic(p0,ImVec2(p0.x+bend,p0.y),ImVec2(p3.x-bend,p3.y),p3,
                                 IM_COL32(71,181,255,230),3.0f);
        }
        for(const auto* node:visibleNodes) {
            const ImVec2 pos=nodeScreenPos(*node),max(pos.x+nodeWidth,pos.y+nodeHeight);
            const bool selected=node->id==selectedGCodeNodeId_;
            const ImU32 accent=node->modified?IM_COL32(255,190,85,255):IM_COL32(71,181,255,255);
            draw->AddRectFilled(pos,max,IM_COL32(27,34,45,250),8.0f);
            draw->AddRectFilled(pos,ImVec2(max.x,pos.y+27.0f*gcodeCanvasZoom_),
                                selected?accent:IM_COL32(44,59,76,255),8.0f,ImDrawFlags_RoundCornersTop);
            draw->AddRect(pos,max,selected?accent:IM_COL32(61,74,91,255),8.0f,0,selected?2.0f:1.0f);
            draw->AddCircleFilled(ImVec2(pos.x,max.y-nodeHeight*0.5f),5.0f,accent);
            draw->AddCircleFilled(ImVec2(max.x,pos.y+nodeHeight*0.5f),5.0f,accent);
            draw->PushClipRect(pos,max,true);
            draw->AddText(ImVec2(pos.x+10.0f,pos.y+6.0f),IM_COL32(246,249,252,255),node->title.c_str());
            const std::string sizeLabel=std::to_string(node->sourceLength)+" bytes"+
                (node->modified?"  -  modified":"  -  click to edit");
            draw->AddText(ImVec2(pos.x+10.0f,pos.y+43.0f*gcodeCanvasZoom_),
                          IM_COL32(177,190,208,255),sizeLabel.c_str());
            draw->PopClipRect();
        }
        bool nodeHovered=false;
        for(auto* node:visibleNodes) {
            const ImVec2 pos=nodeScreenPos(*node),max(pos.x+nodeWidth,pos.y+27.0f*gcodeCanvasZoom_);
            if(max.x<canvasMin.x||pos.x>canvasMax.x||max.y<canvasMin.y||pos.y>canvasMax.y) continue;
            ImGui::SetCursorScreenPos(pos);
            ImGui::PushID(node->id);
            ImGui::InvisibleButton("FeatureNode",ImVec2(nodeWidth,27.0f*gcodeCanvasZoom_));
            nodeHovered=nodeHovered||ImGui::IsItemHovered();
            if(ImGui::IsItemClicked(ImGuiMouseButton_Left)) selectedGCodeNodeId_=node->id;
            if(ImGui::IsItemActive()&&ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                node->x+=ImGui::GetIO().MouseDelta.x/gcodeCanvasZoom_;
                node->y+=ImGui::GetIO().MouseDelta.y/gcodeCanvasZoom_;
            }
            ImGui::PopID();
        }
        const bool hovered=ImGui::IsWindowHovered();
        const ImVec2 mouse=ImGui::GetIO().MousePos;
        if(hovered&&ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
            gcodeCanvasPanX_+=ImGui::GetIO().MouseDelta.x;
            gcodeCanvasPanY_+=ImGui::GetIO().MouseDelta.y;
        }
        if(hovered&&ImGui::GetIO().MouseWheel!=0.0f) {
            const float oldZoom=gcodeCanvasZoom_;
            gcodeCanvasZoom_=std::clamp(oldZoom*std::pow(1.12f,ImGui::GetIO().MouseWheel),0.75f,1.7f);
            const float worldX=(mouse.x-canvasMin.x-gcodeCanvasPanX_)/oldZoom;
            const float worldY=(mouse.y-canvasMin.y-gcodeCanvasPanY_)/oldZoom;
            gcodeCanvasPanX_=mouse.x-canvasMin.x-worldX*gcodeCanvasZoom_;
            gcodeCanvasPanY_=mouse.y-canvasMin.y-worldY*gcodeCanvasZoom_;
        }
        if(hovered&&ImGui::IsMouseClicked(ImGuiMouseButton_Left)&&!nodeHovered)
            selectedGCodeNodeId_=-1;
        draw->PopClipRect();
    }
    ImGui::EndChild();
    ImGui::TextDisabled("Drag headers to arrange. Middle-drag pans; wheel zooms. Feature order remains the sliced-file order.");

    ImGui::SeparatorText("FEATURE INSPECTOR");
    auto selectedNode=std::find_if(slicedGCodeNodes_.begin(),slicedGCodeNodes_.end(),
        [&](const GCodeNode& node){return node.id==selectedGCodeNodeId_;});
    if(selectedNode!=slicedGCodeNodes_.end()) {
        ImGui::Text("%s  |  %llu source bytes",selectedNode->title.c_str(),
                    static_cast<unsigned long long>(selectedNode->sourceLength));
        try {
            readGCodeNode(currentGcode_,*selectedNode);
            std::vector<char> code(std::max<std::size_t>(8192,
                std::min<std::size_t>(static_cast<std::size_t>(MaxEditableGCodeNodeBytes)+1,
                                      selectedNode->commands.size()+65536)),0);
            std::copy(selectedNode->commands.begin(),selectedNode->commands.end(),code.begin());
            if(ImGui::InputTextMultiline("Feature G-code",code.data(),code.size(),ImVec2(-1,118.0f),
                                         ImGuiInputTextFlags_AllowTabInput)) {
                selectedNode->commands=code.data();
                selectedNode->modified=true;
            }
        } catch(const std::exception& e) {
            ImGui::TextWrapped("%s",e.what());
        }
    } else {
        ImGui::TextDisabled("Select a feature node to inspect or edit its source G-code.");
    }
    ImGui::TextDisabled("Review edited motion and extrusion commands before printing.");
    ImGui::End();
}
void MaxSliceApp::drawPrinterStoragePopup() {
    if(ImGui::IsPopupOpen("Printer storage")) ImGui::SetNextWindowSize(ImVec2(620,520),ImGuiCond_Appearing);
    if(!ImGui::BeginPopupModal("Printer storage",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::BeginDisabled(qidiBusy_);
    const bool addressChanged=ImGui::InputText("Printer IPv4",qidiAddress_.data(),qidiAddress_.size(),ImGuiInputTextFlags_CharsDecimal|ImGuiInputTextFlags_CharsNoBlank);
    ImGui::SameLine();
    if(ImGui::Button("Connect / refresh")) startQidiTask(QidiTask::RefreshStorage);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(qidiBusy_);
    if(ImGui::Button("Find printer on LAN")) startQidiTask(QidiTask::DiscoverPrinters);
    ImGui::EndDisabled();
    if(addressChanged) {
        qidiConnected_=false;
        qidiFiles_.clear();
        qidiSelectedFile_.clear();
        qidiPrinterStatus_.clear();
    }
    if(!qidiDiscoveredPrinters_.empty()) {
        const char* preview=qidiSelectedDiscoveredAddress_.empty()?"Select a discovered printer":qidiSelectedDiscoveredAddress_.c_str();
        if(ImGui::BeginCombo("Discovered printers",preview)) {
            for(const auto& printer:qidiDiscoveredPrinters_) {
                const bool selected=qidiSelectedDiscoveredAddress_==printer.ipv4Address;
                if(ImGui::Selectable(printer.ipv4Address.c_str(),selected)) {
                    qidiAddress_.fill('\0');
                    std::copy(printer.ipv4Address.begin(),printer.ipv4Address.end(),qidiAddress_.begin());
                    qidiSelectedDiscoveredAddress_=printer.ipv4Address;
                    qidiDiscoveryDetails_=printer.response;
                    qidiConnected_=false;
                    qidiFiles_.clear();
                    qidiSelectedFile_.clear();
                    qidiPrinterStatus_.clear();
                }
                if(selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        if(!qidiDiscoveryDetails_.empty()) ImGui::TextWrapped("Discovery response: %s",qidiDiscoveryDetails_.c_str());
    }
    if(qidiBusy_) {
        const float pulse=static_cast<float>(std::fmod(ImGui::GetTime(),1.0));
        ImGui::ProgressBar(pulse,ImVec2(-1,8),"Printer operation...");
    }
    ImGui::TextColored(qidiConnected_?ImVec4(0.35f,0.80f,0.55f,1):ImVec4(1.0f,0.68f,0.32f,1),"%s",qidiStatus_.c_str());
    ImGui::BeginDisabled(!qidiConnected_||qidiBusy_);
    if(ImGui::Button("Refresh live status (M4000)")) startQidiTask(QidiTask::RefreshStatus);
    ImGui::EndDisabled();
    if(!qidiPrinterStatus_.empty()) ImGui::TextWrapped("Printer status: %s",qidiPrinterStatus_.c_str());
    ImGui::BeginChild("QidiStorageFileList",ImVec2(0,300),ImGuiChildFlags_Borders);
    if(qidiFiles_.empty()) ImGui::TextDisabled("Connect to view printer SD-card files.");
    for(const auto& file:qidiFiles_) {
        std::string label=file.name;
        if(file.sizeBytes>0) label+="  ("+std::to_string(file.sizeBytes/1024)+" KB)";
        if(ImGui::Selectable(label.c_str(),qidiSelectedFile_==file.name)) qidiSelectedFile_=file.name;
    }
    ImGui::EndChild();

    std::string selectedExtension=std::filesystem::path(qidiSelectedFile_).extension().string();
    std::transform(selectedExtension.begin(),selectedExtension.end(),selectedExtension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    const bool selectedIsStlOrGcode=selectedExtension==".stl"||selectedExtension==".gcode";
    std::size_t clearableFiles=0;
    for(const auto& file:qidiFiles_) {
        std::string extension=std::filesystem::path(file.name).extension().string();
        std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        if(extension==".stl"||extension==".gcode") ++clearableFiles;
    }
    ImGui::BeginDisabled(!qidiConnected_||qidiBusy_||!selectedIsStlOrGcode);
    if(ImGui::Button("Delete selected file")) ImGui::OpenPopup("Confirm printer file deletion");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!qidiConnected_||qidiBusy_||selectedExtension!=".gcode");
    if(ImGui::Button("Start selected G-code")) ImGui::OpenPopup("Confirm printer print start");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!qidiConnected_||qidiBusy_||clearableFiles==0);
    if(ImGui::Button("Clear STL + G-code")) ImGui::OpenPopup("Confirm printer storage clear");
    ImGui::EndDisabled();

    if(ImGui::BeginPopupModal("Confirm printer file deletion",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Permanently delete %s from printer storage?",qidiSelectedFile_.c_str());
        if(ImGui::Button("Delete file")) {
            startQidiTask(QidiTask::DeleteFile,qidiSelectedFile_);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(ImGui::BeginPopupModal("Confirm printer print start",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Start printing %s on the connected printer?",qidiSelectedFile_.c_str());
        if(ImGui::Button("Start print")) {
            startQidiTask(QidiTask::StartPrint,qidiSelectedFile_);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(ImGui::BeginPopupModal("Confirm printer storage clear",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Permanently delete all %zu listed STL and G-code files? Other file types will be left untouched.",clearableFiles);
        ImGui::TextWrapped("This cannot be undone. Continue only if the printer is idle and these files are no longer needed.");
        if(ImGui::Button("Delete all listed STL/G-code")) {
            startQidiTask(QidiTask::ClearStorage);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if(ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(ImGui::Button("Close")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
void MaxSliceApp::drawBottomPanel() {
    if(ImGui::Button("Load G-code")) {
        const wchar_t filter[]=L"G-code files\0*.gcode;*.g\0All files\0*.*\0\0";
        const auto path=openFileDialog(hwnd_,filter,L"Load G-code preview");
        if(!path.empty()) { try { currentGcode_=std::filesystem::path(path);gcode_=parseGCode(currentGcode_);slicedGCodeAvailable_=false;slicedGCodeNodes_.clear();gcodeNodeEditorOpen_=false;resetLayerPreview();frameCameraOnToolpath(camera_,gcode_);showGcode_=true;status_="G-code preview loaded."; } catch(const std::exception& e) { setError(e.what()); } }
    }
    if(!currentGcode_.empty()&&!gcode_.segments.empty()) {
        ImGui::SameLine();
        if(ImGui::Button("Save G-code copy")) {
            const wchar_t filter[]=L"G-code\0*.gcode\0\0";
            const auto destination=saveFileDialog(hwnd_,filter,L"Save G-code copy",L"gcode");
            if(!destination.empty()) {
                try {
                    std::filesystem::copy_file(currentGcode_,std::filesystem::path(destination),std::filesystem::copy_options::overwrite_existing);
                    status_="G-code copy saved.";
                } catch(const std::exception& e) { setError(std::string("Could not save G-code copy: ")+e.what()); }
            }
        }
        ImGui::SameLine();
        std::string extension=currentGcode_.extension().string();
        std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        ImGui::BeginDisabled(!qidiConnected_||qidiBusy_||extension!=".gcode");
        if(ImGui::Button(qidiBusy_?"Printer busy...":"Upload & start print")) startQidiTask(QidiTask::UploadAndPrint,currentGcode_.string());
        ImGui::EndDisabled();
        if(extension!=".gcode") {
            ImGui::SameLine();
            ImGui::TextDisabled("Upload needs a .gcode file");
        }
    }
    ImGui::SameLine();ImGui::Text("ACTIVITY");ImGui::SameLine();ImGui::TextDisabled("%s",status_.c_str());
    if(sliceBusy_)ImGui::ProgressBar(static_cast<float>(std::fmod(ImGui::GetTime(),1.0)),ImVec2(-1,7),"Slicing in background...");
    if(slicerSetupBusy_) {
        const auto phase=slicerSetupProgress_.phase.load();
        const auto received=slicerSetupProgress_.bytesReceived.load();
        const auto total=slicerSetupProgress_.bytesTotal.load();
        if(phase==PrusaSetupPhase::Downloading&&total>0) {
            const float fraction=std::clamp(static_cast<float>(static_cast<double>(received)/static_cast<double>(total)),0.0f,1.0f);
            ImGui::ProgressBar(fraction,ImVec2(-1,7),"Downloading official PrusaSlicer...");
        } else {
            const char* label=phase==PrusaSetupPhase::Extracting?"Extracting PrusaSlicer...":"Checking official release...";
            ImGui::ProgressBar(static_cast<float>(std::fmod(ImGui::GetTime(),1.0)),ImVec2(-1,7),label);
        }
        ImGui::SameLine();
        if(ImGui::SmallButton("Cancel download")) slicerSetupCancel_=true;
    }
    if(!currentGcode_.empty()&&!gcode_.segments.empty()) {
        ImGui::Text("G-code: %s  |  %d layers  |  %.1f mm filament  |  %.1f mm Z  |  %llu moves",currentGcode_.filename().string().c_str(),gcode_.layers,gcode_.filamentMm,gcode_.maxZ,static_cast<unsigned long long>(gcode_.moves));
        if(gcode_.previewTruncated) ImGui::TextColored({1.0f,0.68f,0.32f,1},"Preview limit reached: showing the first %zu moves continuously.",gcode_.segments.size());
        ImGui::SameLine();
        if(ImGui::SmallButton("Show preview")) showGcode_=true;
        if(gcode_.hasEstimatedPrintTime) {
            const std::string duration=formatDuration(gcode_.estimatedPrintTimeSeconds);
            ImGui::Text("%s: %s",gcode_.isMotionTimeEstimate?"Motion-only estimate":"Estimated print time",duration.c_str());
        } else {
            ImGui::TextDisabled("Print time estimate unavailable in this G-code.");
        }
        ImGui::SameLine();
        if(gcode_.hasNozzleTemperature) ImGui::Text("Max nozzle setpoint: %.0f °C",gcode_.maxNozzleTemperature);
        else ImGui::TextDisabled("No nozzle temperature setpoint found.");
    } else ImGui::TextDisabled("No sliced file loaded.");
}
void MaxSliceApp::importModels() {
    const wchar_t filter[]=L"3D models\0*.stl;*.obj;*.3mf\0" L"STL files\0*.stl\0" L"OBJ files\0*.obj\0" L"3MF files\0*.3mf\0" L"All files\0*.*\0\0";
    const auto paths=openFilesDialog(hwnd_,filter,L"Import 3D models");if(paths.empty())return;
    std::size_t imported=0;std::string failures;
    for(const auto& p:paths) { try {auto m=loadMesh(p);for(auto& o:models_)o.selected=false;m.selected=true;models_.push_back(std::move(m));++imported;}catch(const std::exception& e){failures+=p.filename().string()+": "+e.what()+"\n";} }
    if(imported){arrangeModels(models_);status_="Imported "+std::to_string(imported)+" model(s) and arranged them on the build plate.";showGcode_=false;slicedGCodeAvailable_=false;slicedGCodeNodes_.clear();gcodeNodeEditorOpen_=false;}
    if(!failures.empty())setError(failures);
}
void MaxSliceApp::openProject() {
    const wchar_t filter[]=L"MaxSlice project\0*.maxslice\0All files\0*.*\0\0";const auto p=openFileDialog(hwnd_,filter,L"Open MaxSlice project");if(p.empty())return;
    try{std::vector<MeshModel> loaded;project_io::load(std::filesystem::path(p),loaded,settings_);models_=std::move(loaded);currentProject_=std::filesystem::path(p);viewport_.clearModels();slicedGCodeAvailable_=false;slicedGCodeNodes_.clear();gcodeNodeEditorOpen_=false;status_="Project loaded.";}catch(const std::exception& e){setError(e.what());}
}
void MaxSliceApp::saveProject() {
    std::wstring p;if(currentProject_.empty()){const wchar_t filter[]=L"MaxSlice project\0*.maxslice\0\0";p=saveFileDialog(hwnd_,filter,L"Save MaxSlice project",L"maxslice");}else p=currentProject_.wstring();if(p.empty())return;
    try{project_io::save(std::filesystem::path(p),models_,settings_);currentProject_=std::filesystem::path(p);status_="Project saved.";}catch(const std::exception& e){setError(e.what());}
}
void MaxSliceApp::slicePlate() {
    if(sliceBusy_||models_.empty())return;if(enginePath_.empty()){setError("PrusaSlicer is not ready yet. Wait for automatic setup or select Retry setup.");return;}
    const auto issues=checkBuildVolume(models_);if(!issues.empty()){std::string e="Cannot slice: one or more models are outside the 300 x 250 x 300 mm plate.\n";for(auto& x:issues)e+="• "+x+"\n";setError(e);return;}
    const wchar_t filter[]=L"G-code\0*.gcode\0\0";const auto outRaw=saveFileDialog(hwnd_,filter,L"Save sliced G-code",L"gcode");if(outRaw.empty())return;
    try {
        const std::filesystem::path output(outRaw);const auto jobDir=output.parent_path()/(output.stem().wstring()+L"_MaxSliceJob");std::filesystem::create_directories(jobDir);
        const auto stl=jobDir/L"plate_model.stl";const auto cfg=jobDir/L"qidi_xmax_original.ini";const auto log=jobDir/L"slicer.log";
        writeCombinedBinaryStl(models_,stl);writePrusaSlicerConfig(settings_,cfg);
        const PrintSettings sliceSettings=settings_;
        const std::wstring exe=widen(enginePath_);const std::wstring command=quote(exe)+L" --export-gcode --load "+quote(cfg.wstring())+L" --output "+quote(output.wstring())+L" --dont-arrange "+quote(stl.wstring());
        if(sliceThread_.joinable())sliceThread_.join();sliceOutputPath_=output;slicedGCodeAvailable_=false;slicedGCodeNodes_.clear();gcodeNodeEditorOpen_=false;selectedGCodeNodeId_=-1;{std::lock_guard lock(sliceMutex_);sliceNodePreview_.clear();}sliceBusy_=true;sliceDone_=false;status_="Slicing in background...";
        sliceThread_=std::thread([this,command,output,log,sliceSettings]() {
            std::string result;
            try {
                std::wstring mutableCmd=command;
                STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
                SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
                HANDLE logFile=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
                HANDLE nullInput=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
                if(logFile!=INVALID_HANDLE_VALUE&&nullInput!=INVALID_HANDLE_VALUE) {
                    si.dwFlags=STARTF_USESTDHANDLES;si.hStdOutput=logFile;si.hStdError=logFile;si.hStdInput=nullInput;
                }
                const BOOL inherit=(si.dwFlags&STARTF_USESTDHANDLES)!=0;
                const BOOL started=CreateProcessW(nullptr,mutableCmd.data(),nullptr,nullptr,inherit,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi);
                const DWORD launchError=started?ERROR_SUCCESS:GetLastError();
                if(logFile!=INVALID_HANDLE_VALUE)CloseHandle(logFile);
                if(nullInput!=INVALID_HANDLE_VALUE)CloseHandle(nullInput);
                if(!started) result="Failed to start PrusaSlicer. Windows error "+std::to_string(launchError);
                else {
                    const DWORD waitResult=WaitForSingleObject(pi.hProcess,INFINITE);DWORD code=1;
                    if(waitResult==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);
                    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
                    if(waitResult!=WAIT_OBJECT_0) result="Waiting for PrusaSlicer failed. Windows error "+std::to_string(GetLastError());
                    else if(code==0&&std::filesystem::exists(output)&&std::filesystem::file_size(output)>0) {
                        result="OK";
                        try {
                            if(sliceSettings.adaptiveFeatureTuning) {
                                auto adjusted=output;
                                adjusted+=L".maxslice.tmp";
                                rewriteAdaptiveFeatureGCode(output,adjusted,sliceSettings);
                                if(!MoveFileExW(adjusted.c_str(),output.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
                                    const DWORD error=GetLastError();
                                    std::filesystem::remove(adjusted);
                                    throw std::runtime_error("Could not replace sliced G-code with adaptive adjustments. Windows error "+std::to_string(error));
                                }
                            }
                            auto preview=parseGCode(output);
                            const bool hasExtrusion=std::any_of(preview.segments.begin(),preview.segments.end(),[](const GCodeSegment& segment){return segment.extrusion;});
                            if(!hasExtrusion) result="G-code was written, but no printable extrusion moves were found for the preview.";
                            else {
                                auto nodes=buildGCodeNodeGraph(output);
                                std::lock_guard lock(sliceMutex_);
                                slicePreview_=std::move(preview);
                                sliceNodePreview_=std::move(nodes);
                            }
                        }
                        catch(const std::exception& e){result=std::string("G-code was written but preview parsing failed: ")+e.what();}
                    } else result="PrusaSlicer exited with code "+std::to_string(code)+". See "+log.string();
                }
            } catch(const std::exception& e) { result=std::string("Slicing job failed: ")+e.what(); }
            {std::lock_guard lock(sliceMutex_);sliceResult_=result;}
            sliceBusy_=false;sliceDone_=true;
        });
    } catch(const std::exception& e){setError(e.what());}
}
void MaxSliceApp::pollSliceJob() {
    if(!sliceDone_)return;if(sliceThread_.joinable())sliceThread_.join();sliceDone_=false;std::string result;std::vector<GCodeNode> nodes;{std::lock_guard lock(sliceMutex_);result=sliceResult_;if(result=="OK")nodes=std::move(sliceNodePreview_);}
    if(result=="OK") {
        {std::lock_guard lock(sliceMutex_);gcode_=std::move(slicePreview_);}
        currentGcode_=sliceOutputPath_;slicedGCodeNodes_=std::move(nodes);slicedGCodeAvailable_=true;selectedGCodeNodeId_=-1;gcodeNodeLayerFilter_=-1;
        for(const auto& node:slicedGCodeNodes_) if(node.layer>=0) {gcodeNodeLayerFilter_=node.layer;break;}
        resetLayerPreview();frameCameraOnToolpath(camera_,gcode_);showGcode_=true;status_="G-code generated and toolpath preview loaded.";
    } else setError(result);
}
void MaxSliceApp::startPrusaSlicerSetup() {
    if(slicerSetupBusy_) return;
    if(slicerSetupThread_.joinable()) slicerSetupThread_.join();
    slicerSetupCancel_=false;
    slicerSetupDone_=false;
    slicerSetupBusy_=true;
    slicerSetupProgress_.phase=PrusaSetupPhase::CheckingRelease;
    slicerSetupProgress_.bytesReceived=0;
    slicerSetupProgress_.bytesTotal=0;
    status_="Preparing the official PrusaSlicer download...";
    try {
        slicerSetupThread_=std::thread([this] {
            std::string executable,message;
            try {
                executable=narrow(downloadAndInstallPrusaSlicer(projectRoot_,slicerSetupCancel_,slicerSetupProgress_).wstring());
                message="PrusaSlicer was downloaded, verified, and extracted into the project tools folder.";
            } catch(const std::exception& e) {
                message=e.what();
            }
            {
                std::lock_guard lock(slicerSetupMutex_);
                slicerSetupExecutable_=std::move(executable);
                slicerSetupMessage_=std::move(message);
            }
            slicerSetupDone_=true;
        });
    } catch(const std::exception& e) {
        slicerSetupBusy_=false;
        slicerSetupProgress_.phase=PrusaSetupPhase::Idle;
        setError(std::string("Could not start the PrusaSlicer download: ")+e.what());
    }
}
void MaxSliceApp::pollPrusaSlicerSetup() {
    if(!slicerSetupDone_) return;
    if(slicerSetupThread_.joinable()) slicerSetupThread_.join();
    std::string executable,message;
    {
        std::lock_guard lock(slicerSetupMutex_);
        executable=std::move(slicerSetupExecutable_);
        message=std::move(slicerSetupMessage_);
    }
    slicerSetupBusy_=false;
    slicerSetupDone_=false;
    slicerSetupProgress_.phase=PrusaSetupPhase::Idle;
    if(executable.empty()) {
        if(slicerSetupCancel_) status_=std::move(message);
        else setError(std::string("PrusaSlicer setup failed: ")+message);
        return;
    }
    enginePath_=std::move(executable);
    status_=std::move(message);
}
void MaxSliceApp::startQidiTask(QidiTask task,const std::string& value) {
    if(qidiBusy_) return;
    if(qidiThread_.joinable()) qidiThread_.join();
    const std::string address(qidiAddress_.data());
    const bool discovering=task==QidiTask::DiscoverPrinters;
    if(!discovering&&address.empty()) {
        qidiStatus_="Enter the printer's IPv4 address first.";
        return;
    }
    if(task!=QidiTask::RefreshStorage&&task!=QidiTask::DiscoverPrinters&&!qidiConnected_) {
        qidiStatus_="Connect to the configured printer before running this operation.";
        return;
    }
    if(task==QidiTask::UploadAndPrint&&value.empty()) {
        qidiStatus_="Load or slice a G-code file before uploading.";
        return;
    }
    if((task==QidiTask::StartPrint||task==QidiTask::DeleteFile)&&
       std::none_of(qidiFiles_.begin(),qidiFiles_.end(),[&](const QidiStorageFile& file){return file.name==value;})) {
        qidiStatus_="Refresh printer storage before selecting a file.";
        return;
    }
    std::vector<std::string> filesToDelete;
    if(task==QidiTask::ClearStorage) {
        for(const auto& file:qidiFiles_) {
            std::string extension=std::filesystem::path(file.name).extension().string();
            std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
            if(extension==".stl"||extension==".gcode") filesToDelete.push_back(file.name);
        }
        if(filesToDelete.empty()) {
            qidiStatus_="No listed STL or G-code files are available to clear.";
            return;
        }
    }

    qidiCancel_=false;
    qidiDone_=false;
    qidiBusy_=true;
    if(discovering) {
        qidiDiscoveredPrinters_.clear();
        qidiSelectedDiscoveredAddress_.clear();
        qidiDiscoveryDetails_.clear();
        qidiStatus_="Broadcasting M99999 to discover QIDI printers on the local network...";
    } else if(task==QidiTask::RefreshStatus) {
        qidiPrinterStatus_.clear();
        qidiStatus_="Requesting live status from "+address+"...";
    } else qidiStatus_="Contacting the printer at "+address+"...";
    try {
        qidiThread_=std::thread([this,task,address,value,filesToDelete=std::move(filesToDelete)] {
            bool verified=false,success=false,filesUpdated=false;
            const bool connectionUpdated=task!=QidiTask::DiscoverPrinters;
            bool discoveredUpdated=false,statusUpdated=false;
            std::vector<QidiStorageFile> files;
            std::vector<QidiDiscoveredPrinter> discovered;
            std::string printerStatus;
            std::string message,uploaded;
            try {
                if(task==QidiTask::DiscoverPrinters) {
                    discovered=QidiPrinterClient::discoverPrinters(&qidiCancel_);
                    discoveredUpdated=true;
                    success=!discovered.empty();
                    message=success?"Found "+std::to_string(discovered.size())+" QIDI printer(s). Select one, then connect to view its storage.":
                        "No printer replied to M99999. Check that the printer and PC are on the same local network.";
                } else {
                    QidiPrinterClient printer(address,&qidiCancel_);
                    printer.verifyPrinter();
                    verified=true;
                    switch(task) {
                    case QidiTask::DiscoverPrinters:
                        break;
                    case QidiTask::RefreshStorage:
                        files=printer.listFiles();
                        filesUpdated=true;
                        message="Printer connected; SD-card list refreshed.";
                        break;
                    case QidiTask::RefreshStatus:
                        printerStatus=printer.readStatus();
                        statusUpdated=true;
                        message="Printer status refreshed.";
                        break;
                    case QidiTask::UploadAndPrint:
                        uploaded=printer.uploadGCode(std::filesystem::path(value));
                        try {
                            printer.startPrint(uploaded);
                        } catch(const std::exception& startError) {
                            std::string startMessage="Uploaded "+uploaded+" successfully, but print start was not confirmed: "+startError.what();
                            try {
                                files=printer.listFiles();
                                filesUpdated=true;
                            } catch(const std::exception& refreshError) {
                                startMessage+=" Printer storage could not be refreshed: "+std::string(refreshError.what());
                            }
                            throw std::runtime_error(startMessage);
                        }
                        message="Uploaded "+uploaded+" and sent the print-start command.";
                        try {
                            files=printer.listFiles();
                            filesUpdated=true;
                        } catch(const std::exception& refreshError) {
                            message+=" Printer storage could not be refreshed: "+std::string(refreshError.what());
                        }
                        break;
                    case QidiTask::StartPrint:
                        printer.startPrint(value);
                        message="Print start command acknowledged by the printer.";
                        break;
                    case QidiTask::DeleteFile:
                        printer.deleteStorageFile(value);
                        files=printer.listFiles();
                        filesUpdated=true;
                        message="Deleted "+value+" from printer storage.";
                        break;
                    case QidiTask::ClearStorage:
                        try {
                            for(const auto& filename:filesToDelete) printer.deleteStorageFile(filename);
                        } catch(const std::exception& deleteError) {
                            const std::string failure=deleteError.what();
                            try {
                                files=printer.listFiles();
                                filesUpdated=true;
                            } catch(const std::exception& refreshError) {
                                throw std::runtime_error(failure+" The remaining printer file list could not be refreshed: "+refreshError.what());
                            }
                            throw std::runtime_error(failure+" The printer file list was refreshed after the partial clear.");
                        }
                        files=printer.listFiles();
                        filesUpdated=true;
                        message="Deleted "+std::to_string(filesToDelete.size())+" listed STL/G-code file(s).";
                        break;
                    }
                    success=true;
                }
            } catch(const std::exception& e) {
                message=e.what();
            }
            {
                std::lock_guard lock(qidiMutex_);
                qidiThreadMessage_=std::move(message);
                qidiThreadFiles_=std::move(files);
                qidiThreadUploadedFile_=std::move(uploaded);
                qidiThreadPrinterStatus_=std::move(printerStatus);
                qidiThreadDiscoveredPrinters_=std::move(discovered);
                qidiThreadVerified_=verified;
                qidiThreadSuccess_=success;
                qidiThreadFilesUpdated_=filesUpdated;
                qidiThreadConnectionUpdated_=connectionUpdated;
                qidiThreadDiscoveredUpdated_=discoveredUpdated;
                qidiThreadStatusUpdated_=statusUpdated;
            }
            qidiDone_=true;
        });
    } catch(const std::exception& e) {
        qidiBusy_=false;
        qidiStatus_=std::string("Could not start printer operation: ")+e.what();
    }
}
void MaxSliceApp::pollQidiTask() {
    if(!qidiDone_) return;
    if(qidiThread_.joinable()) qidiThread_.join();
    std::string message,uploaded;
    std::vector<QidiStorageFile> files;
    bool verified=false,success=false,filesUpdated=false,connectionUpdated=false,discoveredUpdated=false,statusUpdated=false;
    std::string printerStatus;
    std::vector<QidiDiscoveredPrinter> discovered;
    {
        std::lock_guard lock(qidiMutex_);
        message=std::move(qidiThreadMessage_);
        uploaded=std::move(qidiThreadUploadedFile_);
        printerStatus=std::move(qidiThreadPrinterStatus_);
        files=std::move(qidiThreadFiles_);
        discovered=std::move(qidiThreadDiscoveredPrinters_);
        verified=qidiThreadVerified_;
        success=qidiThreadSuccess_;
        filesUpdated=qidiThreadFilesUpdated_;
        connectionUpdated=qidiThreadConnectionUpdated_;
        discoveredUpdated=qidiThreadDiscoveredUpdated_;
        statusUpdated=qidiThreadStatusUpdated_;
    }
    if(connectionUpdated) qidiConnected_=verified;
    if(filesUpdated) qidiFiles_=std::move(files);
    if(discoveredUpdated) qidiDiscoveredPrinters_=std::move(discovered);
    if(statusUpdated) qidiPrinterStatus_=std::move(printerStatus);
    if(!uploaded.empty()) qidiSelectedFile_=uploaded;
    qidiBusy_=false;
    qidiDone_=false;
    qidiStatus_=success?message:"Printer operation failed: "+message;
    status_=qidiStatus_;
}
void MaxSliceApp::setError(const std::string& e){error_=e;status_="Error";}
void MaxSliceApp::shutdown() {
    running_=false;qidiCancel_=true;slicerSetupCancel_=true;if(sliceThread_.joinable())sliceThread_.join();if(qidiThread_.joinable())qidiThread_.join();if(slicerSetupThread_.joinable())slicerSetupThread_.join();
    if(ImGui::GetCurrentContext()) {
        if(imguiDx11Initialized_){ImGui_ImplDX11_Shutdown();imguiDx11Initialized_=false;}
        if(imguiWin32Initialized_){ImGui_ImplWin32_Shutdown();imguiWin32Initialized_=false;}
        ImGui::DestroyContext();
    }
    mainRtv_.Reset();swapChain_.Reset();context_.Reset();device_.Reset();
    if(hwnd_){DestroyWindow(hwnd_);hwnd_=nullptr;}
    if(instance_)UnregisterClassW(WindowClassName,instance_);
}
}
