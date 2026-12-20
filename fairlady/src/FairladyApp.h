#pragma once

#include <Windows.h>
#include <shellapi.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <d3d11.h>
#include <dxgi.h>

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

enum class AppView {Bank,Studio,Rack,Loom};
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
    void DrawParameterSlider(const D2D1_RECT_F& rect, const std::wstring& label, float normalized,
                             const std::wstring& value, bool active = true);
    void OpenStudio(bool diesel);
    void OpenLoom(bool importCard);
    void LoomScreen(bool draw,float x=0,float y=0);
    void LoomDrag(float x);
    void Rewire(bool restart=true);
    wiring::Board loom_,undoLoom_;
    wiring::Bench workbench_;
    std::shared_ptr<const wiring::Program> compiled_;
    int part_=0,loomTab_=0,loomPage_=0,loomDrag_=-1,send_=-1,memory_=1,fitMode_=0;
    bool canUndo_=false,autoWire_=true;
    float loomDragX_=0,loomDragWidth_=0,loomDragValue_=0,loomClick_=0;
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

    void BankScreen(bool draw,float x=0,float y=0);
    void RackScreen(bool draw,float x=0,float y=0);
    void RackDrag(float x);
    void OpenRack(Patch patch);
    void SelectCard();
    void RackModule(std::wstring name);
    void Recall(bool save);
    void UpdateMouseLogical();
    void HandleDroppedFiles(HDROP drop);
    std::array<Patch,3> patches_{};
    int solo_=-1;
    int slot_=0,group_=0,leaf_=0,selection_=0,labDrag_=-1;
    unsigned lastButtons_=0;
    float reprise_=-1;
    AudioControlFrame frame_{};
    std::chrono::steady_clock::time_point lastFrame_{};
    AppView activeView_=AppView::Bank;
    XAudioOutput audio_;
    UserLibrary userLibrary_;
    PowertrainSimulation simulation_;
    GamepadInput input_;
    void DrawPanel(const D2D1_RECT_F& rect, float radius = 4.0f, bool highlighted = false);
    void DrawText(const std::wstring& text, const D2D1_RECT_F& rect, IDWriteTextFormat* format,
                  ID2D1Brush* brush, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
                  DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    void DrawLine(D2D1_POINT_2F a, D2D1_POINT_2F b, ID2D1Brush* brush, float width = 1.0f);
    void DrawRoundedButton(const D2D1_RECT_F& rect, const std::wstring& text, bool enabled,
                           bool active = false, bool danger = false);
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

    POINT mouseClient_{};
    float mouseLogicalX_ = 0.0f;
    float mouseLogicalY_ = 0.0f;
    float uiScale_ = 1.0f;
    float uiOffsetX_ = 0.0f;
    float uiOffsetY_ = 0.0f;
};
}
