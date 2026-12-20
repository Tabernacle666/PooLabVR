#pragma once

#include <Windows.h>
#include <shellapi.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>
#include <chrono>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "GamepadInput.h"
#include "PowertrainSimulation.h"
#include "XAudioOutput.h"
#include "UserLibrary.h"

namespace fairlady {

enum class AppView : std::uint8_t { Drive, Workbench, WaveLab, RoadDyno, Mixer, Vehicles, System, Bank, DevilLab, Studio };
enum class WaveLabPage : std::uint8_t { EngineSource, WavePath, TurboFlow, Radiators };
enum class GaugeKind : std::uint8_t { Rpm, Speed, ConverterSlip, Boost };

struct NodeVisual {
    ModuleType type{};
    float x = 0.0f;
    float y = 0.0f;
    float w = 150.0f;
    float h = 190.0f;
    bool selected = false;
};

class FairladyApp {
public:
    FairladyApp() = default;
    ~FairladyApp();

    int Run(HINSTANCE instance, int showCommand);
    LRESULT HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

private:
    bool CreateMainWindow(HINSTANCE instance, int showCommand);
    bool InitializeGraphics();
    bool CreateDeviceResources();
    void ReleaseDeviceResources();
    void Resize(std::uint32_t width, std::uint32_t height);
    void ToggleFullscreen();
    void EnterExclusiveFullscreen();
    void LeaveFullscreen();

    void Update(float dt);
    void Render();
    void BuildInitialNodes();
    void UpdateMouseLogical();

    void DrawTopBar();
    void DrawDrive();
    void DrawLibrary();
    void DrawWorkbench();
    void DrawInspector();
    void DrawBottomPanel();
    void DrawFooter();
    void DrawAcousticMicroscope();
    void DrawEnginePulseStudio();
    void DrawWavePathLab();
    void DrawTurboFlowLab();
    void DrawRadiatorLab();
    void DrawCylinderTrack(const D2D1_RECT_F& rect, int cylinderIndex, int sequenceIndex,
                           float firingDegrees, float phaseTrimDegrees, bool selected);
    void DrawSharedCylinderSource(const D2D1_RECT_F& rect);
    void DrawMixer();
    void DrawRoadDyno();
    void DrawConfiguration();
    void DrawVehicles();
    void DrawReferenceStatus(const D2D1_RECT_F& rect, ReferenceComponent component);
    void DrawWaveform(const D2D1_RECT_F& rect);
    void DrawSpectrum(const D2D1_RECT_F& rect);
    void DrawAudioChain(const D2D1_RECT_F& rect);
    void DrawAudioInspector(const D2D1_RECT_F& rect);
    void DrawAudioMeter(const D2D1_RECT_F& rect, const std::wstring& label, float value, bool active);
    void DrawParameterSlider(const D2D1_RECT_F& rect, const std::wstring& label, float normalized,
                             const std::wstring& value, bool active = true);
    void DrawNode(const NodeVisual& node);
    void DrawConnections();
    void DrawGauge(const D2D1_RECT_F& rect, const std::wstring& title, float value, GaugeKind kind,
                   const std::wstring& valueText, const std::wstring& unit, ID2D1Bitmap* face);
    void DrawWaveStageGraph(const D2D1_RECT_F& rect);
    void DrawWaveSourceEditor(const D2D1_RECT_F& rect);
    void DrawHarmonicEditor(const D2D1_RECT_F& rect);
    void DrawMufflerEditor(const D2D1_RECT_F& rect);
    void DrawTorqueCurve(const D2D1_RECT_F& rect);
    void DrawInputBar(const D2D1_RECT_F& rect, const std::wstring& label,
                      const std::wstring& assignment, float value);

    void OnLeftButtonDown(float x, float y);
    void OnLeftButtonUp(float x, float y);
    void OnMouseMove(float x, float y);
    void OnMouseWheel(short delta);

    NodeVisual* HitNode(float x, float y);
    const NodeVisual* FindNode(ModuleType type) const;
    NodeVisual* FindNode(ModuleType type);
    D2D1_RECT_F NodeRect(const NodeVisual& node) const;
    D2D1_RECT_F LibraryRowRect(int index) const;

    void AddModule(ModuleType type);
    void RemoveSelectedModule();
    void SelectModule(ModuleType type);
    void ApplyPreset(VehiclePreset preset);
    void DrawBank();
    void OpenStudio(bool diesel);
    void LeaveStudio();
    void StudioScreen(bool draw,float x=0,float y=0);
    void StudioDrag(float x,float y);
    void StudioFile(bool save);
    studio::Frame rig_{};
    studio::Spec alternate_{};
    int studioPage_=0,studioDrag_=-1;
    bool studioFine_=false;
    float studioStartX_=0,studioStartY_=0,studioStartValue_=0;
    bool useB_=false;
    float studioGas_{},studioBrake_{},studioGrade_{},studioDyno_{},studioClock_{};
    std::wstring studioNote_;
    void DrawDevil();
    void ClickDevil(float x,float y);
    void MoveDevil(float x,int i);
    int devilPage_=0,devilSlot_=0;
    float reprise_=-1,repriseRpm_=0;
    void DrawOasis();
    void Choose(VehiclePreset preset);
    void DriveSlider(float x);
    bool usePersonal_ = false;
    float pedal_ = 0.f;
    int labDrag_ = -1;
    unsigned lastButtons_ = 0;
    int selection_ = 0;
    [[nodiscard]] ReferenceComponent CurrentReferenceComponent() const;
    void SealCurrentReference();
    void RestoreFactoryComponent();
    void RefreshVehicleAssetPacks();
    void LoadActiveVisualPack();
    void ActivateVehicleAssetPack(int index);
    void HandleDroppedFiles(HDROP drop);
    void OpenVehicleAssetsFolder();
    void SaveActiveGaugeCalibration();
    void ApplyTirePackage(float nominalDiameterIn, float widthIn, float wheelDiameterIn,
                          float loadedRadiusFactor, bool recalibrateSpeedometer);
    [[nodiscard]] bool IsK10Preset() const;
    [[nodiscard]] bool IsTurboPreset() const;
    [[nodiscard]] std::wstring PresetName() const;
    [[nodiscard]] std::wstring VehicleCaption() const;
    [[nodiscard]] const wchar_t* ActiveGaugeAsset(GaugeKind kind) const;
    [[nodiscard]] const wchar_t* ActiveVehicleAsset(bool brick) const;
    [[nodiscard]] GaugeCalibration ActiveGaugeCalibration(GaugeKind kind) const;
    [[nodiscard]] std::wstring ActiveVehicleId() const;

    void DrawPanel(const D2D1_RECT_F& rect, float radius = 4.0f, bool highlighted = false);
    void DrawText(const std::wstring& text, const D2D1_RECT_F& rect, IDWriteTextFormat* format,
                  ID2D1Brush* brush, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    void DrawLine(D2D1_POINT_2F a, D2D1_POINT_2F b, ID2D1Brush* brush, float width = 1.0f);
    void DrawRoundedButton(const D2D1_RECT_F& rect, const std::wstring& text, bool enabled,
                           bool active = false, bool danger = false);
    void DrawStatusDot(float x, float y, bool active, bool warning = false);
    void DrawGrid(const D2D1_RECT_F& rect);
    void DrawFlowArrow(D2D1_POINT_2F from, D2D1_POINT_2F to, float phase, float intensity);

    bool LoadAssets();
    Microsoft::WRL::ComPtr<ID2D1Bitmap> LoadBitmap(const std::filesystem::path& path);
    ID2D1Bitmap* Asset(const std::wstring& name) const;
    std::filesystem::path ExecutableDirectory() const;

    static std::wstring ModuleName(ModuleType type);
    static std::wstring ModuleAssetName(ModuleType type);

    HWND hwnd_ = nullptr;
    std::uint32_t clientWidth_ = 1920;
    std::uint32_t clientHeight_ = 1080;
    bool running_ = true;
    bool fullscreen_ = false;
    bool exclusiveRequested_ = true;

    Microsoft::WRL::ComPtr<ID3D11Device> d3dDevice_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3dContext_;
    Microsoft::WRL::ComPtr<IDXGISwapChain> swapChain_;
    Microsoft::WRL::ComPtr<ID2D1Factory> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> renderTarget_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwriteFactory_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wicFactory_;

    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontSmall_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontBody_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontHeader_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontTitle_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontLarge_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontDigital_;

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushBackground_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushPanel_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushPanel2_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushBorder_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushText_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushMuted_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushBronze_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushBronzeDim_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushGreen_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushRed_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushBlue_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brushGrid_;

    std::unordered_map<std::wstring, Microsoft::WRL::ComPtr<ID2D1Bitmap>> assets_;

    PowertrainSimulation simulation_;
    GamepadInput input_;
    std::vector<NodeVisual> nodes_;
    ModuleType selectedModule_ = ModuleType::TorqueConverter;

    bool mouseDown_ = false;
    bool draggingNode_ = false;
    NodeVisual* draggedNode_ = nullptr;
    float dragOffsetX_ = 0.0f;
    float dragOffsetY_ = 0.0f;
    POINT mouseClient_{};
    float mouseLogicalX_ = 0.0f;
    float mouseLogicalY_ = 0.0f;
    float uiScale_ = 1.0f;
    float uiOffsetX_ = 0.0f;
    float uiOffsetY_ = 0.0f;
    float graphPanX_ = 0.0f;
    float graphPanY_ = 0.0f;
    float animationTime_ = 0.0f;

    XAudioOutput audio_;
    UserLibrary userLibrary_;
    AppView activeView_ = AppView::Drive;
    WaveLabPage waveLabPage_ = WaveLabPage::EngineSource;
    VehiclePreset activePreset_ = VehiclePreset::Z31July;
    AudioBus selectedAudioBus_ = AudioBus::BlockRadiation;
    bool mixerMasterSelected_ = false;
    WaveStage selectedWaveStage_ = WaveStage::CylinderSource;
    int selectedHarmonic_ = 0;
    int selectedCylinder_ = 0;
    int audioSliderDragging_ = -1;
    int physicalParameterPage_ = 0;
    int configSliderDragging_ = -1;
    std::chrono::steady_clock::time_point lastFrame_{};

    std::vector<VehicleAssetPack> vehicleAssetPacks_;
    int activeVisualPackIndex_ = -1;
    int selectedVehiclePackIndex_ = -1;
    int gaugeCalibrationTarget_ = 0; // 0 none, 1 rpm pivot, 2 rpm min, 3 rpm max, 4 speed pivot, 5 speed min, 6 speed max
    int tirePackageIndex_ = 0; // 0 stock, 1 33x12.50R15, 2 35x12.50R15, 3 custom
    std::wstring referenceToast_;
    float referenceToastSeconds_ = 0.0f;
};

} // namespace fairlady
