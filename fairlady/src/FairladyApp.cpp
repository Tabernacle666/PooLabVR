#include "FairladyApp.h"

#include "Reprise.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <utility>
#include <vector>

#include <shellapi.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")


namespace fairlady {
namespace {
constexpr float kCanvasW = 1920.0f;
constexpr float kCanvasH = 1080.0f;

bool PointInRect(float x, float y, const D2D1_RECT_F& r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

D2D1_COLOR_F Color(float r, float g, float b, float a = 1.0f) {
    return D2D1::ColorF(r, g, b, a);
}

std::wstring Fixed(float value, int decimals = 0) {
    std::wostringstream ss;
    ss << std::fixed << std::setprecision(decimals) << value;
    return ss.str();
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    FairladyApp* app = reinterpret_cast<FairladyApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = reinterpret_cast<FairladyApp*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }

    return app ? app->HandleMessage(hwnd, message, wParam, lParam)
               : DefWindowProcW(hwnd, message, wParam, lParam);
}

}

FairladyApp::~FairladyApp() {
    audio_.Shutdown();
    LeaveFullscreen();
    ReleaseDeviceResources();
    CoUninitialize();
}

int FairladyApp::Run(HINSTANCE instance, int showCommand) {
    if (!userLibrary_.Initialize()) {
        MessageBoxW(nullptr,L"Impossible d’ouvrir la bibliothèque Fairlady dans LocalAppData.",L"Fairlady",MB_ICONERROR);
        return 1;
    }
    if (!CreateMainWindow(instance, showCommand)) return 1;
    if (!InitializeGraphics()) {
        MessageBoxW(hwnd_, L"Initialisation DirectX 11 / Direct2D impossible.", L"Fairlady Lab", MB_ICONERROR);
        return 2;
    }

    audio_.Initialize();
    DragAcceptFiles(hwnd_, TRUE);
    lastFrame_ = std::chrono::steady_clock::now();

    const std::wstring commandLine = GetCommandLineW();
    exclusiveRequested_ = commandLine.find(L"--windowed") == std::wstring::npos;
    if (exclusiveRequested_) EnterExclusiveFullscreen();

    MSG msg{};
    while (running_) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running_ = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running_) break;

        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastFrame_).count();
        lastFrame_ = now;
        dt = std::clamp(dt, 0.0f, 0.05f);
        Update(dt);
        Render();
    }
    return static_cast<int>(msg.wParam);
}

bool FairladyApp::CreateMainWindow(HINSTANCE instance, int showCommand) {
    const wchar_t* className = L"FairladyLabWindowClass";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = className;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const LONG width=std::max(640L,std::min({1920L,work.right-work.left-40L,(work.bottom-work.top-80L)*16L/9L}));
    RECT rect{0,0,width,width*9L/16L};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    hwnd_ = CreateWindowExW(
        0, className, L"OASIS — Fairlady Lab",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, instance, this);
    if (!hwnd_) return false;
    ShowWindow(hwnd_, showCommand);
    UpdateWindow(hwnd_);
    return true;
}

bool FairladyApp::InitializeGraphics() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return false;

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory_.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwriteFactory_.GetAddressOf())))) return false;

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    const D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL actual{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   requested, static_cast<UINT>(std::size(requested)),
                                   D3D11_SDK_VERSION, d3dDevice_.GetAddressOf(), &actual,
                                   d3dContext_.GetAddressOf());
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                               requested, static_cast<UINT>(std::size(requested)),
                               D3D11_SDK_VERSION, d3dDevice_.GetAddressOf(), &actual,
                               d3dContext_.GetAddressOf());
    }
    if (FAILED(hr)) return false;

    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    Microsoft::WRL::ComPtr<IDXGIFactory> factory;
    if (FAILED(d3dDevice_.As(&dxgiDevice))) return false;
    if (FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf()))) return false;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) return false;

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    clientWidth_ = std::max<LONG>(1, rc.right - rc.left);
    clientHeight_ = std::max<LONG>(1, rc.bottom - rc.top);

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Width = clientWidth_;
    desc.BufferDesc.Height = clientHeight_;
    desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 60;
    desc.BufferDesc.RefreshRate.Denominator = 1;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.OutputWindow = hwnd_;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    if (FAILED(factory->CreateSwapChain(d3dDevice_.Get(), &desc, swapChain_.GetAddressOf()))) return false;
    factory->MakeWindowAssociation(hwnd_, DXGI_MWA_NO_ALT_ENTER);

    return CreateDeviceResources();
}

bool FairladyApp::CreateDeviceResources() {
    if (!swapChain_) return false;
    Microsoft::WRL::ComPtr<IDXGISurface> surface;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(surface.GetAddressOf())))) return false;

    const auto props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_HARDWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);
    if (FAILED(d2dFactory_->CreateDxgiSurfaceRenderTarget(surface.Get(), &props, renderTarget_.GetAddressOf()))) return false;

    renderTarget_->CreateSolidColorBrush(Color(0.012f, 0.020f, 0.024f), brushBackground_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.025f, 0.035f, 0.039f), brushPanel_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.040f, 0.052f, 0.056f), brushPanel2_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.16f, 0.19f, 0.20f), brushBorder_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.88f, 0.89f, 0.87f), brushText_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.48f, 0.51f, 0.51f), brushMuted_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.95f, 0.50f, 0.07f), brushBronze_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.43f, 0.25f, 0.08f), brushBronzeDim_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.22f, 0.78f, 0.34f), brushGreen_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.95f, 0.10f, 0.08f), brushRed_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.16f, 0.62f, 0.95f), brushBlue_.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(Color(0.08f, 0.12f, 0.13f), brushGrid_.GetAddressOf());

    const wchar_t* family = L"Segoe UI";
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_NORMAL, 15.0f, L"fr-CA", fontSmall_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_NORMAL, 15.0f, L"fr-CA", fontBody_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_CONDENSED, 16.0f, L"fr-CA", fontHeader_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_CONDENSED, 22.0f, L"fr-CA", fontTitle_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_CONDENSED, 32.0f, L"fr-CA", fontLarge_.GetAddressOf());
    dwriteFactory_->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_NORMAL, 22.0f, L"fr-CA", fontDigital_.GetAddressOf());

    return true;
}

void FairladyApp::ReleaseDeviceResources() {

    brushBackground_.Reset(); brushPanel_.Reset(); brushPanel2_.Reset(); brushBorder_.Reset();
    brushText_.Reset(); brushMuted_.Reset(); brushBronze_.Reset(); brushBronzeDim_.Reset();
    brushGreen_.Reset(); brushRed_.Reset(); brushBlue_.Reset(); brushGrid_.Reset();
    fontSmall_.Reset(); fontBody_.Reset(); fontHeader_.Reset(); fontTitle_.Reset(); fontLarge_.Reset(); fontDigital_.Reset();
    renderTarget_.Reset();
}

void FairladyApp::Resize(std::uint32_t width, std::uint32_t height) {
    if (!swapChain_ || width == 0 || height == 0) return;
    clientWidth_ = width;
    clientHeight_ = height;
    ReleaseDeviceResources();
    swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH);
    CreateDeviceResources();
}

void FairladyApp::EnterExclusiveFullscreen() {
    if (!swapChain_ || fullscreen_) return;
    DXGI_MODE_DESC mode{};
    mode.Width = 3840;
    mode.Height = 2160;
    mode.RefreshRate.Numerator = 60;
    mode.RefreshRate.Denominator = 1;
    mode.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    mode.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
    mode.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
    swapChain_->ResizeTarget(&mode); // Best effort: DXGI selects closest supported mode.
    if (SUCCEEDED(swapChain_->SetFullscreenState(TRUE, nullptr))) fullscreen_ = true;
}

void FairladyApp::LeaveFullscreen() {
    if (swapChain_ && fullscreen_) {
        swapChain_->SetFullscreenState(FALSE, nullptr);
        fullscreen_ = false;
    }
}

void FairladyApp::ToggleFullscreen() {
    if (fullscreen_) LeaveFullscreen();
    else EnterExclusiveFullscreen();
}

void FairladyApp::Update(float dt) {
    input_.Update();
    const auto& pad = input_.Primary();
    const bool focused = GetForegroundWindow() == hwnd_;
    const unsigned buttons = pad.connected ? pad.buttons : 0;
    const unsigned edges = focused ? buttons & ~lastButtons_ : 0;
    lastButtons_ = buttons;

    if(activeView_==AppView::Bank){
        int delta=(edges&1)?-5:(edges&2)?5:(edges&4)?-1:(edges&8)?1:0;
        selection_=std::clamp(selection_+delta,0,int(std::size(cards))+1);
        if(edges&0x1000)SelectCard();
        return;
    }
    if(edges&0x2000){LeaveStudio();return;}
    float throttle = focused && pad.connected ? pad.rightTrigger : 0.f;
    float brake = focused && pad.connected ? pad.leftTrigger : 0.f;
    if (focused && (GetAsyncKeyState('W') & 0x8000)) throttle = 1.f;
    if (focused && (GetAsyncKeyState('S') & 0x8000)) brake = 1.f;

    if(throttle>.03f||brake>.03f){studioGas_=studioBrake_=0;reprise_=-1;}
    studioClock_=std::min(.1f,studioClock_+dt);
    constexpr float step=1.f/240;
    throttle=std::max(throttle,studioGas_);brake=std::max(brake,studioBrake_);
    if(activeView_==AppView::Loom){
        if(!compiled_||!compiled_->ready){studioClock_=0;return;}
        while(studioClock_>=step){
            workbench_.Step(*compiled_,step,throttle,brake,studioGrade_,studioDyno_);
            studioClock_-=step;
        }
        audio_.PublishLoom(compiled_,workbench_.clock);
    }else if(activeView_==AppView::Studio){
        while(studioClock_>=step){
            rig_.state.Step(rig_.rig,step,throttle,brake,studioGrade_,studioDyno_);
            studioClock_-=step;
        }
        audio_.PublishStudio(rig_);
    }else{
        auto& a=patches_[slot_];a.Apply(simulation_);
        auto& c=simulation_.Config();
        c.roadGradePercent=studioGrade_;c.dynoLoadForceN=studioDyno_;
        simulation_.SetControls(throttle,brake);
        while(studioClock_>=step){simulation_.Update(step);studioClock_-=step;}
        frame_=Capture(simulation_);
        audio_.Publish(a.Solo(solo_),frame_);
        const bool shortTest=a.id==VehiclePreset::Cobra;
        reprise_=audio_.TestClock(reprise_>=0&&throttle<=.03f&&brake<=.03f,shortTest,
            a.id==VehiclePreset::Gallardo,c.idleRpm,c.redlineRpm);
        if(reprise_>=0)frame_=shortTest?FourthPass(reprise_,c.engineDisplacementL,c.cylinderCount):
            Reprise(a.id==VehiclePreset::Gallardo,reprise_,c.engineDisplacementL,c.cylinderCount,c.idleRpm,c.redlineRpm);
    }
}

void FairladyApp::Render() {
    if (!renderTarget_) return;
    const auto size = renderTarget_->GetSize();
    uiScale_ = std::min(size.width / kCanvasW, size.height / kCanvasH);
    uiOffsetX_ = (size.width - kCanvasW * uiScale_) * 0.5f;
    uiOffsetY_ = (size.height - kCanvasH * uiScale_) * 0.5f;

    renderTarget_->BeginDraw();
    renderTarget_->SetTransform(D2D1::Matrix3x2F::Identity());
    renderTarget_->Clear(Color(0.006f, 0.010f, 0.012f));
    renderTarget_->SetTransform(D2D1::Matrix3x2F::Scale(uiScale_, uiScale_) *
                                D2D1::Matrix3x2F::Translation(uiOffsetX_, uiOffsetY_));

    renderTarget_->FillRectangle(D2D1::RectF(0, 0, kCanvasW, kCanvasH), brushBackground_.Get());

    if(activeView_==AppView::Bank)BankScreen(true);
    else if(activeView_==AppView::Rack)RackScreen(true);
    else if(activeView_==AppView::Loom)LoomScreen(true);
    else StudioScreen(true);
    const HRESULT hr = renderTarget_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        ReleaseDeviceResources();
        CreateDeviceResources();
        return;
    }
    swapChain_->Present(1, 0);
}

void FairladyApp::DrawParameterSlider(const D2D1_RECT_F& rect, const std::wstring& label, float normalized,
                                       const std::wstring& value, bool active) {
    DrawText(label, D2D1::RectF(rect.left, rect.top - 20, rect.left + 180, rect.top), fontSmall_.Get(),
             active ? brushMuted_.Get() : brushBorder_.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    DrawText(value, D2D1::RectF(rect.right - 140, rect.top - 20, rect.right, rect.top), fontSmall_.Get(),
             active ? brushText_.Get() : brushMuted_.Get(), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    renderTarget_->FillRectangle(rect, brushGrid_.Get());
    normalized = std::clamp(normalized, 0.0f, 1.0f);
    renderTarget_->FillRectangle(D2D1::RectF(rect.left, rect.top, rect.left + (rect.right - rect.left) * normalized, rect.bottom),
                                 active ? brushBronze_.Get() : brushMuted_.Get());
    const float knobX = rect.left + (rect.right - rect.left) * normalized;
    renderTarget_->FillEllipse(D2D1::Ellipse({knobX, (rect.top + rect.bottom) * 0.5f}, 5.0f, 11.0f),
                               active ? brushText_.Get() : brushMuted_.Get());
}

void FairladyApp::DrawPanel(const D2D1_RECT_F& rect, float radius, bool highlighted) {
    renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), highlighted ? brushPanel2_.Get() : brushPanel_.Get());
    renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), highlighted ? brushBronze_.Get() : brushBorder_.Get(), highlighted ? 1.5f : 1.0f);
}

void FairladyApp::DrawText(const std::wstring& text, const D2D1_RECT_F& rect, IDWriteTextFormat* format,
                           ID2D1Brush* brush, DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign) {
    if (!format || !brush) return;
    const auto oldAlign = format->GetTextAlignment();
    const auto oldParagraph = format->GetParagraphAlignment();
    format->SetTextAlignment(align);
    format->SetParagraphAlignment(valign);
    renderTarget_->DrawText(text.c_str(), static_cast<UINT32>(text.size()), format, rect, brush,
                             D2D1_DRAW_TEXT_OPTIONS_CLIP);
    format->SetTextAlignment(oldAlign);
    format->SetParagraphAlignment(oldParagraph);
}

void FairladyApp::DrawLine(D2D1_POINT_2F a, D2D1_POINT_2F b, ID2D1Brush* brush, float width) {
    renderTarget_->DrawLine(a, b, brush, width);
}

void FairladyApp::DrawRoundedButton(const D2D1_RECT_F& rect, const std::wstring& text, bool enabled,
                                    bool active, bool danger) {
    ID2D1Brush* fill = enabled ? (danger ? brushRed_.Get() : (active ? brushPanel2_.Get() : brushPanel_.Get())) : brushPanel_.Get();
    ID2D1Brush* border = danger ? brushRed_.Get() : active ? brushBronze_.Get() : brushBorder_.Get();
    renderTarget_->FillRoundedRectangle(D2D1::RoundedRect(rect, 3, 3), fill);
    renderTarget_->DrawRoundedRectangle(D2D1::RoundedRect(rect, 3, 3), border, enabled ? 1.5f : 1.0f);
    DrawText(text, rect, fontHeader_.Get(), active ? brushBronze_.Get() : enabled ? brushText_.Get() : brushMuted_.Get(),
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void FairladyApp::UpdateMouseLogical() {
    GetCursorPos(&mouseClient_);
    ScreenToClient(hwnd_, &mouseClient_);
    mouseLogicalX_ = (static_cast<float>(mouseClient_.x) - uiOffsetX_) / std::max(uiScale_, 0.0001f);
    mouseLogicalY_ = (static_cast<float>(mouseClient_.y) - uiOffsetY_) / std::max(uiScale_, 0.0001f);

    if(activeView_==AppView::Loom&&loomDrag_>=0)LoomDrag(mouseLogicalX_);
    if(activeView_==AppView::Rack&&labDrag_>=0)RackDrag(mouseLogicalX_);
    if(activeView_==AppView::Studio&&studioDrag_>=0)StudioDrag(mouseLogicalX_,mouseLogicalY_);
}

void FairladyApp::HandleDroppedFiles(HDROP drop){
    const auto count=DragQueryFileW(drop,0xffffffff,nullptr,0);
    std::wstring filename(DragQueryFileW(drop,0,nullptr,0)+1,L'\0');
    DragQueryFileW(drop,0,filename.data(),UINT(filename.size()));
    DragFinish(drop);
    const std::filesystem::path path(filename.c_str());
    studioNote_=L"Déposer une fiche .flpatch ou .flrig";
    if(count!=1)return;
    if(path.extension()==L".flwire"){
        wiring::Board next;
        if(!wiring::Board::Load(path,next)){studioNote_=L"Montage invalide · établi conservé";return;}
        undoLoom_=loom_;canUndo_=true;loom_=std::move(next);autoWire_=false;
        OpenLoom(false);
    }else if(path.extension()==L".flpatch"){
        Patch a;
        if(!Patch::Load(path,a)){studioNote_=L"Recette invalide · aucune modification";return;}
        OpenRack(a);studioNote_=L"Fiche chargée en A · B et C gardent la référence";
    }else if(path.extension()==L".flrig"){
        studio::Spec spec;
        if(!studio::Load(path,spec,studioNote_))return;
        OpenStudio(spec.diesel);rig_.rig=spec;
        audio_.PublishStudio(rig_,true);studioNote_=L"Fiche chargée en A · B garde la référence";
    }
}

LRESULT FairladyApp::HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) Resize(LOWORD(lParam), HIWORD(lParam));
            return 0;
        case WM_CAPTURECHANGED:
            studioDrag_=-1;
            labDrag_ = -1;
            return 0;

        case WM_LBUTTONDOWN:
            SetFocus(hwnd);UpdateMouseLogical();
            if(activeView_==AppView::Bank)BankScreen(false,mouseLogicalX_,mouseLogicalY_);
            else if(activeView_==AppView::Rack)RackScreen(false,mouseLogicalX_,mouseLogicalY_);
            else if(activeView_==AppView::Loom)LoomScreen(false,mouseLogicalX_,mouseLogicalY_);
            else StudioScreen(false,mouseLogicalX_,mouseLogicalY_);
            return 0;
        case WM_LBUTTONUP:
            UpdateMouseLogical();loomDrag_=studioDrag_=labDrag_=-1;ReleaseCapture();return 0;
        case WM_MOUSEMOVE: UpdateMouseLogical();return 0;
        case WM_DROPFILES: HandleDroppedFiles(reinterpret_cast<HDROP>(wParam));return 0;
        case WM_KEYDOWN:
            if(wParam==VK_F11){ToggleFullscreen();return 0;}
            if(wParam==VK_ESCAPE&&fullscreen_){LeaveFullscreen();return 0;}
            if(wParam=='M'&&!(lParam&(1<<30))){audio_.ToggleMute();return 0;}
            if(wParam==VK_F8&&activeView_!=AppView::Loom){OpenLoom(activeView_!=AppView::Bank);return 0;}
            if(wParam==VK_F10&&activeView_!=AppView::Studio){OpenStudio(true);return 0;}
            if(activeView_==AppView::Bank){
                if(wParam==VK_RETURN)SelectCard();
                else{
                    int delta=wParam==VK_LEFT?-1:wParam==VK_RIGHT?1:wParam==VK_UP?-5:wParam==VK_DOWN?5:0;
                    selection_=std::clamp(selection_+delta,0,int(std::size(cards))+1);
                }
                return 0;
            }
            if(wParam==VK_F6||wParam==VK_ESCAPE){LeaveStudio();return 0;}
            if(wParam==VK_SPACE){studioGas_=studioBrake_=0;reprise_=-1;return 0;}
            if(activeView_==AppView::Loom){
                if(wParam==VK_F2)loomTab_=1;
                if(wParam==VK_F4)loomTab_=0;
                if(wParam==VK_F5)loomTab_=2;
                loomDrag_=-1;return 0;
            }
            if(wParam>=VK_F1&&wParam<=VK_F9){
                studioDrag_=labDrag_=-1;
                if(activeView_==AppView::Rack){
                    if(wParam==VK_F2)RackModule(L"Bloc");
                    if(wParam==VK_F4)RackModule(L"Banc");
                    if(wParam==VK_F5)RackModule(L"Console");
                    if(wParam==VK_F9)RackModule(L"Deux lignes");
                }else{
                    if(wParam==VK_F2)studioPage_=0;
                    if(wParam==VK_F4)studioPage_=6;
                    if(wParam==VK_F5)studioPage_=7;
                }
            }
            return 0;
        case WM_SYSKEYDOWN:
            if(wParam==VK_F10){if(activeView_!=AppView::Studio)OpenStudio(true);return 0;}
            if (wParam == VK_RETURN && (lParam & (1 << 29))) { ToggleFullscreen(); return 0; }
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            running_ = false;
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

} // namespace fairlady
