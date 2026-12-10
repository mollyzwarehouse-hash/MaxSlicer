#pragma once
#include "core/gcode.hpp"
#include "core/mesh.hpp"
#include "core/profile.hpp"
#include "renderer/d3d11_viewport.hpp"
#include "qidi_printer.hpp"
#include "prusa_slicer_setup.hpp"
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <atomic>
#include <array>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <wrl/client.h>

namespace ms {
class MaxSliceApp {
public:
    int run(HINSTANCE instance,int showCommand);
private:
    bool createWindow(HINSTANCE instance,int showCommand);
    bool createDevice();
    std::string deviceError_;
    bool createMainTarget();
    void shutdown();
    void frame();
    void drawUi();
    void drawToolbar();
    void drawObjectsPanel(float width);
    void drawViewportPanel(float width);
    void drawSettingsPanel(float width);
    void drawBottomPanel();
    void drawGCodeNodeEditor();
    void resetLayerPreview();
    void drawPrinterStoragePopup();
    void importModels();
    void openProject();
    void saveProject();
    void slicePlate();
    void pollSliceJob();
    void startPrusaSlicerSetup();
    void pollPrusaSlicerSetup();
    enum class QidiTask { DiscoverPrinters, RefreshStorage, RefreshStatus, UploadAndPrint, StartPrint, DeleteFile, ClearStorage };
    enum class GizmoMode { Translate, Rotate, Scale };
    void startQidiTask(QidiTask task,const std::string& value={});
    void pollQidiTask();
    void setError(const std::string& error);
    std::filesystem::path executablePath_;
    std::filesystem::path projectRoot_;
    HWND hwnd_{};
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain> swapChain_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> mainRtv_;
    D3D11Viewport viewport_;
    MeshModel buildPlateModel_;
    bool buildPlateLoaded_{};
    std::vector<MeshModel> models_;
    PrintSettings settings_;
    PreviewPalette previewPalette_;
    BuildPlateViewSettings plateViewSettings_;
    ViewCamera camera_;
    GCodeInfo gcode_;
    GCodeInfo slicePreview_;
    std::vector<GCodeNode> slicedGCodeNodes_;
    std::vector<GCodeNode> sliceNodePreview_;
    std::vector<float> layerHeights_;
    int currentLayerIndex_{};
    bool currentLayerOnly_{};
    bool layerPlayback_{};
    float layerPlaybackSpeed_{8.0f};
    float layerPlaybackElapsed_{};
    bool showGcode_{false};
    bool facePlacementActive_{false};
    int copyCount_{2};
    GizmoMode gizmoMode_{GizmoMode::Translate};
    bool gcodeNodeEditorOpen_{};
    int selectedGCodeNodeId_{-1};
    int gcodeNodeLayerFilter_{-1};
    bool slicedGCodeAvailable_{};
    float gcodeCanvasPanX_{};
    float gcodeCanvasPanY_{};
    float gcodeCanvasZoom_{1.0f};
    std::string enginePath_;
    std::string status_{"Ready. Import STL, OBJ or 3MF to begin."};
    std::string error_;
    std::filesystem::path currentProject_;
    std::filesystem::path currentGcode_;
    std::filesystem::path sliceOutputPath_;
    int swapWidth_{},swapHeight_{};
    std::atomic_bool sliceBusy_{false};
    std::atomic_bool sliceDone_{false};
    std::mutex sliceMutex_;
    std::string sliceResult_;
    std::thread sliceThread_;
    std::array<char,64> qidiAddress_{};
    std::vector<QidiStorageFile> qidiFiles_;
    std::vector<QidiDiscoveredPrinter> qidiDiscoveredPrinters_;
    std::string qidiSelectedDiscoveredAddress_;
    std::string qidiDiscoveryDetails_;
    std::string qidiPrinterStatus_;
    std::string qidiStatus_{"Not connected."};
    std::string qidiSelectedFile_;
    std::string qidiThreadMessage_;
    std::string qidiThreadUploadedFile_;
    std::string qidiThreadPrinterStatus_;
    std::vector<QidiStorageFile> qidiThreadFiles_;
    std::vector<QidiDiscoveredPrinter> qidiThreadDiscoveredPrinters_;
    std::mutex qidiMutex_;
    std::thread qidiThread_;
    std::atomic_bool qidiBusy_{false};
    std::atomic_bool qidiDone_{false};
    std::atomic_bool qidiCancel_{false};
    bool qidiConnected_{};
    bool qidiThreadVerified_{};
    bool qidiThreadSuccess_{};
    bool qidiThreadFilesUpdated_{};
    bool qidiThreadConnectionUpdated_{};
    bool qidiThreadDiscoveredUpdated_{};
    bool qidiThreadStatusUpdated_{};
    std::thread slicerSetupThread_;
    std::atomic_bool slicerSetupBusy_{false};
    std::atomic_bool slicerSetupDone_{false};
    std::atomic_bool slicerSetupCancel_{false};
    PrusaSetupProgress slicerSetupProgress_;
    std::mutex slicerSetupMutex_;
    std::string slicerSetupMessage_;
    std::string slicerSetupExecutable_;
    bool viewportErrorReported_{false};
    bool imguiWin32Initialized_{false};
    bool imguiDx11Initialized_{false};
    HINSTANCE instance_{};
    bool running_{true};
};
}
