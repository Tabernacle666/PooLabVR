#include "EarthGust.h"
#include "EnvironmentClocks.h"
#include "KenogamiSurvey.h"
#include "AppSession.h"
#include "PhysicalMaterials.h"
#include <cwchar>
#include "OasisMetric.h"
#include "SessionLaunch.h"
#include "TargetCalibration.h"
#include "DiskBake.h"
#include "CampusBake.h"
#include "ForestFloor.h"
#include "PhysicalMaterials.h"
#include "XR.h"
#include "Graphics.h"
#include "Jobs.h"
#include "Assets.h"
#include "InputSystem.h"
#include "VrInputMapping.h"
#include "MarineLife.h"
#include "OrbitTool.h"
#include "BuildingTour.h"
#include "BookSession.h"
#include "Mg2Catalog.h"
#include "BuildingCampus.h"
#include "ArchitecturalAggregate.h"
#include "TerrBench.h"
#include "ForestPopulation.h"
#include "FireTrial.h"
#include "HandlingShovel.h"
#include "SurfaceSupply.h"
#include "ReceptionContent.h"
#include "UrbanStudio.h"
#include "Hydrography.h"
#include "BetaVehicleManager.h"
#include "VehicleGrassContact.h"
#include "OfficePcRuntime.h"
#include "BetaResidentLamp.h"
#include "BetaMugGun.h"
#include "UrbanBuildingTool.h"
#include "WorldRegistry.h"
#include "DesktopInput.h"
#include "DesktopOutput.h"
#include "SpectacleSpace.h"
#include "SphereCalibration.h"
#include "Feedback.h"
#include "HapticRuntime.h"
#include "WeatherAudio.h"
#include "BisonScene.h"
#include "SweniScene.h"
#include "LocalProfile.h"
#include "MaterialProfiles.h"
#include "ShuttlePilot.h"
#include "ShuttleVisuals.h"
#include "SurfaceContact.h"
#include <chrono>
#include <psapi.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <string>
#include <vector>

namespace OASIS {
namespace {
// Only explicit milestones on the render thread extend the MG2 startup deadline.
thread_local std::atomic<ULONGLONG>* mg2StartupProgress{};
}

void MarkDiagnosticStartupProgress() noexcept {
    if(mg2StartupProgress)
        mg2StartupProgress->store(GetTickCount64(),std::memory_order_release);
}

std::wstring diagnosticLogPath;
std::atomic<bool> diagnosticCaptured{};
namespace {
    // Fixed RAM journal: never wait or allocate to record a loop message.
    std::array<char,8u*1024u*1024u> loopLog{};
    // Walk uses the same records over a much longer route. Allocate its
    // journal once, before rendering, without changing loop's buffer.
    std::vector<char> walkLog;
    std::span<char> ForwardTourJournal()noexcept{
        if(!walkLog.empty())return std::span<char>(walkLog);
        return std::span<char>(loopLog);
    }
    SRWLOCK loopLogLock=SRWLOCK_INIT;
    size_t loopLogSize{};
    std::atomic<bool> loopLogLost{};
    bool bufferLoopLog{};
    bool rtxVerbose{},rtxTimeline{},emptyCost{};
    std::wstring rtxTimelinePath;
    std::vector<char> rtxJournal;
    SRWLOCK rtxJournalLock=SRWLOCK_INIT;
    size_t rtxJournalSize{};
    std::atomic<uint64_t> rtxJournalLost{};
    bool RtxEnvFlag(const wchar_t* name)noexcept{
        wchar_t value[4]{};
        return GetEnvironmentVariableW(name,value,4)==1&&value[0]==L'1';
    }
    bool TimelineMarker(const char* text) noexcept {
        constexpr const char* prefixes[]={"etape=","mg2_phase=","lod_extent_prepare=","sf8_publish ","cache_cpu ","startup_checkpoint=","mg2_a13_growth ","lod21_patrimony ","lod_block=","lod_segment ","lod_result=","prism_result=","resultat=","blocage_ms=","reprise=","mg2_a17 valid=","lod23_select_stage ","lod23_territorial_publish ","xr_startup_","gpu_startup ","rtx_stop_request ","planet_stage_begin ","planet_stage_end ","planet_warmup_begin","planet_benchmark_complete ","planet_benchmark_end ","erreur=","dred_begin","dred_end"};
        for(const char* prefix:prefixes)if(std::strncmp(text,prefix,std::strlen(prefix))==0)return true;
        return false;
    }
}
bool RtxVerboseEnabled() noexcept{return rtxVerbose;}
bool RtxTimelineEnabled() noexcept{return rtxTimeline;}
bool EmptyCostEnabled() noexcept{return emptyCost&&rtxTimeline;}
void RtxTimelineRecord(const char* text) noexcept {
    if(!rtxTimeline)return;
    char prefix[96];
    const int pn=std::snprintf(prefix,sizeof(prefix),"qpc=%lld tid=%lu ",static_cast<long long>(QpcCounter()),static_cast<unsigned long>(GetCurrentThreadId()));
    if(pn<=0||size_t(pn)>=sizeof(prefix))return;
    const size_t n=std::strcspn(text,"\r\n");
    if(!TryAcquireSRWLockExclusive(&rtxJournalLock)){rtxJournalLost.fetch_add(1,std::memory_order_relaxed);return;}
    const size_t bytes=size_t(pn)+n+2;
    if(bytes<=rtxJournal.size()-rtxJournalSize){
        auto* out=rtxJournal.data()+rtxJournalSize;
        std::memcpy(out,prefix,size_t(pn));
        std::memcpy(out+pn,text,n);
        std::memcpy(out+pn+n,"\r\n",2);
        rtxJournalSize+=bytes;
    }else rtxJournalLost.fetch_add(1,std::memory_order_relaxed);
    ReleaseSRWLockExclusive(&rtxJournalLock);
}
namespace {
    void RtxCpuSpan(const char* name,uint64_t frame,int64_t begin)noexcept{
        if(!rtxTimeline||!begin)return;
        const auto end=QpcCounter();
        char line[192];
        std::snprintf(line,sizeof(line),"rtx_cpu_span name=%s xr=%llu begin_qpc=%lld end_qpc=%lld",
            name,static_cast<unsigned long long>(frame),static_cast<long long>(begin),static_cast<long long>(end));
        RtxTimelineRecord(line);
    }
    bool FlushRtxTimeline() noexcept {
        if(!rtxTimeline)return true;
        if(!TryAcquireSRWLockExclusive(&rtxJournalLock))return false;
        bool ok=false;
        HANDLE file=CreateFileW(rtxTimelinePath.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file!=INVALID_HANDLE_VALUE){
            DWORD written=0;
            ok=WriteFile(file,rtxJournal.data(),DWORD(rtxJournalSize),&written,nullptr)&&written==rtxJournalSize;
            if(ok){
                char footer[100];const int n=std::snprintf(footer,sizeof(footer),"rtx_timeline_lost=%llu\r\n",static_cast<unsigned long long>(rtxJournalLost.load(std::memory_order_relaxed)));
                if(n>0&&size_t(n)<sizeof(footer)){
                    DWORD footerWritten=0;
                    ok=WriteFile(file,footer,DWORD(n),&footerWritten,nullptr)&&footerWritten==DWORD(n);
                }else ok=false;
            }
            CloseHandle(file);
        }
        ReleaseSRWLockExclusive(&rtxJournalLock);
        return ok;
    }
}
void DiagnosticLine(const char* text) noexcept {
    if(diagnosticLogPath.empty()){
        // Preserve startup provenance and the existing DRED crash dump
        // alongside BASALT, without a per-frame log in freeplay.
        if(std::strncmp(text,"basalt_",7u)!=0&&std::strncmp(text,"dred_",5u)!=0&&
           std::strncmp(text,"terrain_start ",14u)!=0&&std::strncmp(text,"continental_forest ",19u)!=0)return;
        wchar_t path[32768]{};
        const DWORD count=GetEnvironmentVariableW(L"OASIS_BASALT_LOG",path,DWORD(std::size(path)));
        if(!count||count>=std::size(path))return;
        HANDLE file=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                                nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return;
        DWORD written=0;WriteFile(file,text,DWORD(std::strlen(text)),&written,nullptr);CloseHandle(file);
        return;
    }
    if(rtxTimeline&&TimelineMarker(text))RtxTimelineRecord(text);
    if(bufferLoopLog){
        const size_t n=std::strlen(text);
        if(!TryAcquireSRWLockExclusive(&loopLogLock)){
            loopLogLost.store(true,std::memory_order_relaxed);return;
        }
        const auto journal=ForwardTourJournal();
        if(n<=journal.size()-loopLogSize){
            std::memcpy(journal.data()+loopLogSize,text,n);loopLogSize+=n;
        }else loopLogLost.store(true,std::memory_order_relaxed);
        ReleaseSRWLockExclusive(&loopLogLock);
        return;
    }
    HANDLE file=CreateFileW(diagnosticLogPath.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                            nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return;
    DWORD written=0;WriteFile(file,text,DWORD(std::strlen(text)),&written,nullptr);CloseHandle(file);
}
bool FlushDiagnostic() noexcept {
    // Preserve the original diagnostic before the optional timeline.
    if(!bufferLoopLog||diagnosticLogPath.empty())return FlushRtxTimeline();
    // Called after render.join(), or on forced termination. Never wait for a stalled writer.
    if(!TryAcquireSRWLockExclusive(&loopLogLock))return false;
    HANDLE file=CreateFileW(diagnosticLogPath.c_str(),GENERIC_WRITE,FILE_SHARE_READ,
                            nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    bool ok=false;
    if(file!=INVALID_HANDLE_VALUE){
        DWORD written=0;
        ok=WriteFile(file,ForwardTourJournal().data(),DWORD(loopLogSize),&written,nullptr)&&written==loopLogSize;
        if(loopLogLost.load(std::memory_order_relaxed)){
            constexpr char invalid[]="loop_journal=perte\r\n";
            DWORD ignored=0;WriteFile(file,invalid,DWORD(sizeof(invalid)-1),&ignored,nullptr);
            ok=false;
        }
        CloseHandle(file);
    }
    ReleaseSRWLockExclusive(&loopLogLock);
    // Only existing flush sites; no file IO added to the per-frame path.
    const bool timelineOk=FlushRtxTimeline();
    return ok&&timelineOk;
}
void DiagnosticFailure(const char* text) noexcept {
    char line[1024];std::snprintf(line,sizeof(line),"erreur=%s\r\n",text);DiagnosticLine(line);
    if(!diagnosticCaptured.load(std::memory_order_acquire))DiagnosticLine("capture=aucune\r\n");
    FlushDiagnostic();
}
void DiagnosticStartupCheckpoint(const char* text) noexcept {
    char line[256];std::snprintf(line,sizeof(line),"startup_checkpoint=%.220s\r\n",text);
    DiagnosticLine(line);
    FlushDiagnostic();
}
bool StartDiagnostic(const std::wstring& directory){
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(directory),error);
    if(error)return false;
    const DWORD attributes=GetFileAttributesW(directory.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES||!(attributes&FILE_ATTRIBUTE_DIRECTORY))return false;
    const auto path=directory+L"\\OASIS.log";
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                            nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    CloseHandle(file);diagnosticLogPath=path;failureSink=DiagnosticFailure;startupCheckpointSink=DiagnosticStartupCheckpoint;
    const auto mode=LaunchSessionMode();
    rtxVerbose=RtxEnvFlag(L"OASIS_RTX_VERBOSE");
    wchar_t emptyProfile[16]{};
    wchar_t emptyRadius[16]{};
    emptyCost=mode==SessionMode::Beta&&RtxEnvFlag(L"OASIS_EMPTY_COST")&&
        GetEnvironmentVariableW(L"OASIS_PLANET_BENCHMARK_TREE",emptyProfile,DWORD(std::size(emptyProfile)))==5&&
        std::wcscmp(emptyProfile,L"empty")==0&&
        GetEnvironmentVariableW(L"OASIS_PLANET_BENCHMARK_KM",emptyRadius,DWORD(std::size(emptyRadius)))==2&&
        std::wcscmp(emptyRadius,L"10")==0;
    if(emptyCost||(rtxVerbose&&RtxEnvFlag(L"OASIS_RTX_TIMELINE")&&(mode==SessionMode::Lod||mode==SessionMode::Prism))){
        try{
            std::error_code timelineError;
            std::filesystem::create_directories(std::filesystem::path(directory)/L"rtx",timelineError);
            if(!timelineError){
                rtxTimelinePath=directory+L"\\rtx\\timeline.log";
                // Diagnostic storage only, independent of the original journal.
                rtxJournal.resize(64u*1024u*1024u);
                rtxTimeline=true;
                FILETIME utc{};const auto q0=QpcCounter();GetSystemTimePreciseAsFileTime(&utc);const auto q1=QpcCounter();
                ULARGE_INTEGER ft{};ft.LowPart=utc.dwLowDateTime;ft.HighPart=utc.dwHighDateTime;
                char anchor[240];std::snprintf(anchor,sizeof(anchor),"rtx_anchor qpc_mid=%lld frequency=%lld utc_filetime=%llu bracket_ticks=%lld",
                    static_cast<long long>(q0+(q1-q0)/2),static_cast<long long>(QpcFrequency()),
                    static_cast<unsigned long long>(ft.QuadPart),static_cast<long long>(q1-q0));
                RtxTimelineRecord(anchor);
            }
        }catch(...){rtxTimeline=false;}
    }
    bufferLoopLog=IsSessionForwardTour(mode)||mode==SessionMode::Prism||mode==SessionMode::Lod||IsBench(mode);
    if(mode==SessionMode::Walk)walkLog.resize(128u*1024u*1024u);
    if(mode==SessionMode::Prism)walkLog.resize(32u*1024u*1024u);
    if(mode==SessionMode::Lod||IsBench(mode))walkLog.resize(64u*1024u*1024u);
    DiagnosticLine("OASIS\r\n");
    if(rtxVerbose||emptyCost)DiagnosticLine(rtxTimeline?"rtx_timeline=enabled\r\n":"rtx_timeline=disabled\r\n");
    SYSTEMTIME now{};GetLocalTime(&now);
    char line[160];std::snprintf(line,sizeof(line),"date=%04u-%02u-%02u %02u:%02u:%02u\r\n",unsigned(now.wYear),unsigned(now.wMonth),unsigned(now.wDay),unsigned(now.wHour),unsigned(now.wMinute),unsigned(now.wSecond));DiagnosticLine(line);
    char revision[80]{};const DWORD n=GetEnvironmentVariableA("OASIS_SOURCE_REVISION",revision,DWORD(sizeof(revision)));
    std::snprintf(line,sizeof(line),"revision=%s\r\n",n&&n<sizeof(revision)?revision:"inconnue");DiagnosticLine(line);
    char dirty[8]{};const DWORD d=GetEnvironmentVariableA("OASIS_SOURCE_DIRTY",dirty,DWORD(sizeof(dirty)));
    std::snprintf(line,sizeof(line),"modifications_locales=%s\r\n",d&&d<sizeof(dirty)?dirty:"inconnu");DiagnosticLine(line);
    return true;
}
struct ComScope {
    ComScope(){Hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"COM");}
    ~ComScope(){CoUninitialize();}
};
constexpr UINT OutputWindowMessage=WM_APP+1;
constexpr UINT SpectatorWindowMessage=WM_APP+2;
namespace {
// The Win32 message pump continues receiving keys while OpenXR blocks or
// the hidden output window has no focus. Only PageUP is retained.
std::atomic<unsigned> continentKeyPresses{};
bool continentRawKeyboard=false; // initialized before the render thread
bool continentKeyDown=false;     // window thread only
std::atomic<bool> spectatorSession{};
std::atomic<unsigned> spectatorRequested{};
bool spectatorHomeDown=false; // window thread only
std::atomic<unsigned> bigRedViewPresses{};
bool bigRedViewDown=false; // window thread only
std::atomic<unsigned> vehicleResetPresses{};
bool vehicleResetDown=false; // window thread only
void CycleSpectator(){
    unsigned old=spectatorRequested.load(std::memory_order_relaxed);
    while(!spectatorRequested.compare_exchange_weak(old,(old+1u)%3u,std::memory_order_relaxed)){}
}
}
enum class LoopResult {Exit,SwitchOutput};
struct NavigationContinuity {Pose pose{};bool valid{},inside{};};

namespace {
// World-space poses fitted to the OASIS loop capture in 3d9fc54.
constexpr XRCaptureView OasisDiagnosticView{
    {{-0.07745679603f,49.23613101f,1.856725338f},{.03100724f,.01551041f,-.00648089f,.99937779f}},
    {-.91241771f,.79412581f,.84459636f,-.87909295f}
};
constexpr Pose OasisDiagnosticLeftGrip{
    {-0.06327473603f,49.04086387f,2.284498528f},{-.61197879f,.55731763f,-.47334697f,-.30136633f}
};
constexpr Pose OasisDiagnosticRightGrip{
    {0.198996584f,49.01113998f,2.377488348f},{-.76814861f,-.07239576f,-.19798771f,.60457210f}
};
constexpr Pose OasisDiagnosticRightAim{
    {0.210261404f,49.06092839f,2.367577838f},{-.11566606f,-.19118999f,-.08880692f,.97066013f}
};

Pose OasisDiagnosticHead(){
    auto head=OasisDiagnosticView.eye;
    head.p=Transform({.032f,0.f,0.f},head);
    return head;
}

void ApplyOasisDiagnosticControllers(FrameInput& input,const VrInputActions& actions,bool followHead=false){
    auto atHead=[&](const Pose& pose){
        if(!followHead)return pose;
        auto local=FromMatrix(Matrix(pose)*XMMatrixInverse(nullptr,Matrix(OasisDiagnosticHead())));
        local.p=Scale(local.p,input.sceneUnitsPerMeter);
        return FromMatrix(Matrix(local)*Matrix(input.head));
    };
    auto& grips=input.State(actions.handPose);
    grips.active={true,true};
    grips.pose[0]={atHead(OasisDiagnosticLeftGrip),{},{},true};
    grips.pose[1]={atHead(OasisDiagnosticRightGrip),{},{},true};
    auto& aim=input.State(actions.aimPose);
    aim.active[1]=true;
    aim.pose[1]={atHead(OasisDiagnosticRightAim),{},{},true};
}

void WriteOasisCapturePoses(const XRFrame& frame){
    char line[256];
    std::snprintf(line,sizeof(line),"capture_image=%llu poses=reference_estimee\r\n",
        static_cast<unsigned long long>(frame.input.frameId));
    DiagnosticLine(line);
    auto writePose=[&](const char* name,const Pose& pose){
        std::snprintf(line,sizeof(line),"%s position_m_xyz=%.9f,%.9f,%.9f rotation_xyzw=%.9f,%.9f,%.9f,%.9f\r\n",
            name,pose.p.x,pose.p.y,pose.p.z,pose.q.x,pose.q.y,pose.q.z,pose.q.w);
        DiagnosticLine(line);
    };
    const auto& actions=StandardVrActions();
    writePose("manette_gauche",frame.input.PoseState(actions.handPose,0).pose);
    writePose("manette_droite",frame.input.PoseState(actions.handPose,1).pose);
    writePose("visee_droite",frame.input.PoseState(actions.aimPose,1).pose);
    writePose("oeil_gauche",frame.captureOnly?OasisDiagnosticView.eye:Pose{frame.eyes[0],frame.input.head.q});
    const auto& fov=frame.fov[0];
    std::snprintf(line,sizeof(line),"champ_oeil_gauche_rad_gauche_droite_haut_bas=%.9f,%.9f,%.9f,%.9f\r\n",
        fov.angleLeft,fov.angleRight,fov.angleUp,fov.angleDown);
    DiagnosticLine(line);
}
}

struct DiagnosticCapture {
    std::wstring path;
    bool interactive{},requested{},attempted{},captured{},dlssLoopCompleted{},sphereBaselineCompleted{},sunCompleted{};
    int64_t firstFrame{};
    bool mg2{},loopCompleted{},prismCompleted{},benchCompleted{};
    std::optional<Pose> sessionForestSpawn;
    std::future<bool> captureWriter;
    void ResetPending(){if(!attempted){firstFrame=0;requested=false;}}
    void BeforeRender(Graphics& graphics,bool captureNow=false,bool nearWorktop=false){
        const double delay=nearWorktop?2.0:10.0;
        if(path.empty()||attempted||requested||!firstFrame||graphics.CapturePending()||
           (!captureNow&&QpcSeconds(QpcCounter()-firstFrame)<delay))return;
        DiagnosticLine("etape=demande_capture\r\n");graphics.RequestCapture(path);requested=true;
    }
    bool AfterRender(Graphics& graphics,bool submitted,bool desktop,std::atomic<bool>& frameSeen,
                     const XRFrame* captureFrame=nullptr){
        if(submitted)frameSeen.store(true,std::memory_order_release);
        if(path.empty()||attempted)return false;
        if(submitted&&!firstFrame){firstFrame=QpcCounter();DiagnosticLine(desktop?"etape=image_ecran\r\n":"etape=image_vr\r\n");}
        if(!captureWriter.valid()){
            if(!requested||!graphics.CaptureDone())return false;
            DiagnosticLine("etape=capture\r\n");
            if(mg2)captureWriter=graphics.FinishCaptureAsync();
            if(!captureWriter.valid()){
                if(!graphics.CaptureFailed())graphics.WaitIdle();
                captured=graphics.SaveCapture();
            }
        }
        if(captureWriter.valid()){
            if(captureWriter.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
            try{captured=captureWriter.get();}catch(...){captured=false;}
        }
        attempted=true;
        diagnosticCaptured.store(captured,std::memory_order_release);
        const auto metrics=graphics.GetMetrics();char line[320];
        if(metrics.fps>0)std::snprintf(line,sizeof(line),"fps_soumis=%.2f\r\nintervalle_image_ms=%.2f\r\n",metrics.fps,1000.0/double(metrics.fps));
        else std::snprintf(line,sizeof(line),"fps_soumis=indisponible\r\nintervalle_image_ms=indisponible\r\n");
        DiagnosticLine(line);
        constexpr double gibibyte=1024.0*1024.0*1024.0;
        if(metrics.vramBudget)std::snprintf(line,sizeof(line),"vram_gio=%.2f / %.2f\r\n",double(metrics.vramUsed)/gibibyte,double(metrics.vramBudget)/gibibyte);
        else std::snprintf(line,sizeof(line),"vram_gio=indisponible\r\n");
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),"vue=%s\r\nresolution=%u x %u\r\ncapture=%s\r\n",desktop?"ecran":"oeil_gauche",metrics.width,metrics.height,captured?"OASIS.png":"aucune");
        DiagnosticLine(line);
        if(captured&&captureFrame)WriteOasisCapturePoses(*captureFrame);
        return !interactive;
    }
};

struct DlssDiagnosticCapture {
    enum class Phase {Before,Active,After};
    enum Stage : size_t {Wait,Begin,Prepare,Acquire,Render,End,Update,StageCount};
    struct Sample {
        std::array<double,StageCount> ms{};
        bool wanted{},prepared{},submitted{};
    };
    bool enabled{};
    Phase phase{Phase::Before};
    std::array<Sample,12> window{};
    size_t count{},cursor{};
    int64_t phaseStart{};
    uint64_t firstFrame{1};
    double firstWaitMs{-1.0};
    bool reported{};

    int64_t Stamp()const{return enabled?QpcCounter():0;}
    double Elapsed(int64_t start)const{return start?1000.0*QpcSeconds(QpcCounter()-start):0.0;}

    void Write(const DlssDiagnosticState& state){
        if(!count||reported)return;
        const char* name=phase==Phase::Before?"natif_avant":
            phase==Phase::Active?"dlss_actif":"natif_apres_off";
        std::array<double,StageCount> mean{};
        double maxUpdate=0.0;
        unsigned wanted=0,prepared=0,submitted=0;
        for(size_t i=0;i<count;++i){
            const auto& sample=window[i];
            for(size_t stage=0;stage<StageCount;++stage)mean[stage]+=sample.ms[stage];
            maxUpdate=std::max(maxUpdate,sample.ms[Update]);
            wanted+=sample.wanted;
            prepared+=sample.prepared;
            submitted+=sample.submitted;
        }
        for(auto& value:mean)value/=double(count);
        const bool gpuSample=state.gpuFrame>=firstFrame;
        char line[1200];
        std::snprintf(line,sizeof(line), "dlss_phase=%s fenetre=%zu demande=%u preparees=%u soumises=%u "
            "xr_attente_ms=%.2f xr_premiere_attente_ms=%.2f xr_debut_ms=%.2f "
            "preparation_ms=%.2f xr_images_ms=%.2f "
            "rendu_cpu_ms=%.2f xr_fin_ms=%.2f option_max_ms=%.2f "
            "gpu_direct_ms=%.2f gpu_compute_ms=%.2f ngx_gpu_ms=%.2f ngx_cpu_ms=%.2f "
            "gpu_image=%llu gpu_direct_pic_ms=%.2f gpu_direct_lot=\"%s\" "
            "gpu_compute_pic_ms=%.2f gpu_compute_lot=\"%s\" "
            "echelle_gpu=%.3f echelle_demandee=%.3f ngx_initialise=%u ngx_fence_attente=%u "
            "ngx_release=0x%08x ngx_shutdown=0x%08x\r\n",
            name,count,wanted,prepared,submitted,mean[Wait],firstWaitMs,mean[Begin],mean[Prepare],mean[Acquire],
            mean[Render],mean[End],maxUpdate,gpuSample?state.directMs:-1.f,
            gpuSample?state.computeMs:-1.f,gpuSample?state.dlssGpuMs:-1.f,
            gpuSample?state.dlssCpuMs:-1.f,static_cast<unsigned long long>(gpuSample?state.gpuFrame:0),
            gpuSample?state.directPeakMs:-1.f,gpuSample?state.directPeakBatch.data():"-",
            gpuSample?state.computePeakMs:-1.f,gpuSample?state.computePeakBatch.data():"-",
            gpuSample?state.gpuScale:-1.f,state.requestedScale,
            unsigned(state.initialized),unsigned(state.fencePending),unsigned(state.releaseResult),
            unsigned(state.shutdownResult));
        DiagnosticLine(line);
        reported=true;
    }

    void Record(const Sample& sample,const DlssDiagnosticState& before,
                const DlssDiagnosticState& after,uint64_t frame){
        if(!count&&phase!=Phase::Before)firstWaitMs=sample.ms[Wait];
        window[cursor]=sample;
        cursor=(cursor+1)%window.size();
        count=std::min(count+1,window.size());
        const bool active=after.requestedScale>0.f;
        const auto now=QpcCounter();
        const double seconds=phaseStart?QpcSeconds(now-phaseStart):0.0;
        const bool enoughTime=seconds>=2.5||
            (seconds>=1.0&&count>=8&&after.gpuFrame>=firstFrame);
        if(phase==Phase::After){
            if(active||seconds>=2.5||(enoughTime&&!after.initialized)){
                Write(active?before:after);
                enabled=false;
            }
            return;
        }
        if(phase==Phase::Active&&active&&enoughTime)Write(after);
        if((phase==Phase::Before&&active)||(phase==Phase::Active&&!active)){
            Write(before);
            phase=active?Phase::Active:Phase::After;
            phaseStart=now;
            firstFrame=frame+1u;
            count=cursor=0;
            reported=false;
        }
    }

    void Finish(const DlssDiagnosticState& state,bool includeBefore){
        if(enabled&&(includeBefore||phase!=Phase::Before))Write(state);
    }
};

enum class SessionStage { Loop,Begin,Input,Prepare,Acquire,Render,Submit,Options,Capture,Shutdown };
const char* SessionStageName(SessionStage stage){
    constexpr const char* names[]{"boucle","xr_debut","entrees","preparation","xr_images",
        "rendu","xr_soumission","options","capture","fermeture"};
    return names[size_t(stage)];
}
std::atomic<SessionStage> sessionStage{SessionStage::Loop};
std::atomic<ULONGLONG> sessionProgress{};
std::atomic<uint64_t> sessionFrame{};
void MarkSession(SessionStage stage){
    sessionStage.store(stage,std::memory_order_relaxed);
    sessionProgress.store(GetTickCount64(),std::memory_order_release);
}

struct SessionTrace {
    ULONGLONG started{},window{};
    int64_t stallOriginQpc{},lastFrameQpc{},lastStallQpc{};
    uint32_t lastStallPublications{};
    std::string stallEvents;
    unsigned frames{},wanted{},prepared{},submitted{};
    std::array<double,DlssDiagnosticCapture::StageCount> peaks{};
    bool opticalConfigLogged{},depthEnabled{},loopTiming{};
    // Only loop allocates this bounded capture buffer, before the first frame.
    // No formatting, sorting, allocation or new GPU work is needed per record.
    static constexpr size_t LoopCapacity=8192,WalkCapacity=65536;
    static constexpr size_t LoopPassCount=static_cast<size_t>(DirectGpuPass::Count)+2;
    struct LoopFrame {
        uint64_t id{};
        int64_t completed{};
        double route{},interval{-1.};
        unsigned phase{};
        bool projection{},details{},gpuMatched{},drawMatched{},depthMatched{};
        uint32_t sphere{Invalid},cameraTiles{},cameraInstances{},forestPages{},forestClusters{},
            forestTriangles{},forestBytes{},forestRayPages{},forestDrawClusters{},forestBackend{},
            candidates{},routed{},triangleBudget{},publications{},raySlots{},probeDispatches{};
        bool sceneRaster{},sphereInView{},forestFailed{},dxrEnabled{},dxrQueries{},tlasWork{},
            dynamicBlasWork{},forestPending{};
        uint32_t width{},height{},outputWidth{},outputHeight{},views{},reflections{},solar{},aa{},vrs{},dlss{};
        uint64_t vramUsed{},vramBudget{};
        std::array<double,DlssDiagnosticCapture::StageCount> cpu{};
        float residentMs{-1.f},mg2Ms{-1.f},rayMs{-1.f},graphMs{-1.f},publishMs{-1.f};
        SphereGpuTimings gpu;
        decltype(DepthDiagnosticSample::counts) depth{};
    };
    std::vector<LoopFrame> loopRecords;
    uint64_t loopFirstFrame{},loopLastFrame{},loopSubmissions{},loopBegun{};
    uint64_t loopGpuDuplicates{},loopGpuUnexpected{},loopGpuNonProjection{},loopDrawDuplicates{},loopDepthDuplicates{};
    int64_t loopFirstQpc{},loopLastQpc{},loopEndQpc{};
    bool loopIntervalOverflow{},loopRouteFinished{},loopSawInterior{};
    double loopDuration{SessionTourSeconds};
    void BeginLoop(SessionMode mode){
        loopDuration=SessionForwardDuration(mode);
        loopRecords.resize(mode==SessionMode::Walk?WalkCapacity:LoopCapacity);
        loopTiming=true;
    }
    LoopFrame* LoopLookup(uint64_t id){
        if(!loopTiming||!loopFirstFrame||id<loopFirstFrame||id>loopLastFrame||
           id-loopFirstFrame>=loopRecords.size())return nullptr;
        auto& r=loopRecords[size_t(id-loopFirstFrame)];
        return r.id==id?&r:nullptr;
    }
    void LoopSubmitted(const XRFrame& frame,int64_t completed,double routeSeconds){
        if(!loopTiming||loopRouteFinished)return;
        const bool projection=frame.begun&&frame.ready&&frame.tracked&&frame.submitted&&!frame.captureOnly;
        if(!loopFirstQpc&&!projection)return;
        ++loopBegun;
        const auto id=frame.input.frameId;
        if(!loopFirstQpc){loopFirstQpc=completed;loopFirstFrame=id;}
        if(id<loopFirstFrame||id-loopFirstFrame>=loopRecords.size()||
           (loopLastFrame&&id<=loopLastFrame)){
            loopIntervalOverflow=true;
        }else{
            loopLastFrame=id;
            auto& r=loopRecords[size_t(id-loopFirstFrame)];
            r.id=id;r.completed=completed;r.route=routeSeconds;r.projection=projection;
            r.sphere=frame.input.insideSphere;
            r.phase=SessionTourPhase(routeSeconds,loopDuration);
            if(projection){
                if(loopLastQpc)r.interval=1000.*QpcSeconds(completed-loopLastQpc);
                r.cameraTiles=frame.cameraTiles;r.cameraInstances=frame.cameraInstances;
                r.forestPages=frame.forestPages;r.forestClusters=frame.forestClusters;
                r.forestTriangles=frame.forestTriangles;r.forestBytes=frame.forestGeometryBytes;
                r.forestRayPages=frame.forestRayPages;r.forestBackend=uint32_t(frame.forestRayBackend);
                r.sceneRaster=frame.sceneRaster;r.sphereInView=frame.sphereInView;
                r.forestFailed=frame.forestRequestFailed;
            }
            // Delayed draw count belongs to its original image, not the current one.
            if(frame.forestDrawSampleFrame){
                if(auto* owner=LoopLookup(frame.forestDrawSampleFrame)){
                    if(owner->drawMatched)++loopDrawDuplicates;
                    else{owner->drawMatched=true;owner->forestDrawClusters=frame.forestDrawClusters;}
                }
            }
        }
        if(projection){loopLastQpc=completed;++loopSubmissions;}
        if(routeSeconds>=loopDuration){
            loopRouteFinished=true;loopEndQpc=completed;
        }
    }
    void LoopDetails(uint64_t frame,const DlssDiagnosticCapture::Sample& cpu,
                     const GraphicsMetrics& metrics,const Mg2ClusterStatus& cluster,
                     const RenderingState& state,uint32_t views){
        auto* r=LoopLookup(frame);
        if(!r||!r->projection||r->details||state.frame!=frame||cluster.traceRenderFrame!=frame)return;
        r->details=true;r->cpu=cpu.ms;
        r->residentMs=cluster.traceResidentMs;r->mg2Ms=cluster.traceForestMs;
        r->rayMs=cluster.traceRayMs;r->graphMs=cluster.traceGraphMs;r->publishMs=cluster.traceForestPublishMs;
        r->candidates=cluster.selectionCandidates;r->routed=cluster.routedInstances;
        r->publications=cluster.publications;
        r->raySlots=state.dxrRaySlots;r->probeDispatches=state.dxrProbeDispatches;
        r->dxrEnabled=state.dxrEnabled;r->dxrQueries=state.dxrQueries;r->tlasWork=state.dxrTlasWork;
        r->dynamicBlasWork=state.dxrDynamicBlasWork;r->forestPending=state.dxrForestBuildPending;
        r->width=state.width;r->height=state.height;r->outputWidth=state.outputWidth;r->outputHeight=state.outputHeight;
        r->views=views;r->reflections=uint32_t(state.applied.reflections);r->solar=uint32_t(state.applied.solarVisibility);
        r->aa=uint32_t(state.applied.antialiasing);r->vrs=uint32_t(state.applied.peripheral);
        r->dlss=uint32_t(state.dlss);r->vramUsed=metrics.vramUsed;r->vramBudget=metrics.vramBudget;
    }
    void CollectLoopGpu(const SphereGpuTimings& s){
        if(!loopTiming||!loopFirstFrame||s.frame<loopFirstFrame||s.frame>loopLastFrame)return;
        auto* r=LoopLookup(s.frame);
        if(!r){++loopGpuUnexpected;return;}
        if(!r->projection){++loopGpuNonProjection;return;}
        if(r->gpuMatched){++loopGpuDuplicates;return;}
        r->gpuMatched=true;r->gpu=s;
    }
    void CollectLoopDepth(const DepthDiagnosticSample& s){
        if(auto* r=LoopLookup(s.frame)){
            if(r->depthMatched)++loopDepthDuplicates;
            else{r->depthMatched=true;r->depth=s.counts;}
        }
    }
    bool FinishLoop(){
        struct PassStats {
            double sum{},peak{};
            uint64_t n{};
            void Add(double value){
                if(value<0.||!std::isfinite(value))return;
                sum+=value;peak=std::max(peak,value);++n;
            }
            double Mean()const{return n?sum/double(n):-1.;}
        };
        struct PhaseStats {
            uint64_t frames{},submitted{},matched{},details{},draws{},depths{},tlas{},dynamicBlas{},queries{},pending{},probes{};
            uint64_t first{},last{};
            double duration{};
            std::vector<double> intervals;
            std::array<PassStats,LoopPassCount> passes{};
            PassStats directSpan,computeSpan,resident,render,ray,mg2,graph;
            std::array<PassStats,10> geometry{};
        };
        std::array<PhaseStats,4> phases;
        const char* phaseNames[]={"approche","interieur","sortie","total"};
        constexpr const char* names[]={"Present","Membrane.Field","Opaque.Tail","Transparent","ResolveColor",
            "ReflectionPost","ReflectionComposite","TLAS.Build","TLAS.Update","Opaque","Opaque.Resident",
            "CpuScene.Depth","Depth.Remaining","Depth.Cut","Depth.Occluders","Solar.Visibility","Raster.Cull","Raster.DirectTotal","DXR.DynamicBLAS","Cut.LocalBlocks","Cut.LampSnapshot","Debris.Update","Debris.Draw","Review.Shadows","Review.Visibility","Smoke.Visibility","Direct.Total","Compute.Total"};
        static_assert(std::size(names)==LoopPassCount);
        for(const auto& r:loopRecords){
            if(!r.id)continue;
            for(unsigned phase:{r.phase,3u}){
                auto& p=phases[phase];
                if(!p.first)p.first=r.id;
                p.last=r.id;++p.frames;
                if(!r.projection)continue;
                ++p.submitted;
                if(r.interval>=0.){p.intervals.push_back(r.interval);p.duration+=r.interval;}
                if(r.gpuMatched&&r.gpu.directMs>=0.f&&std::isfinite(r.gpu.directMs)){
                    ++p.matched;
                    for(size_t i=0;i<r.gpu.directPassMs.size();++i)p.passes[i].Add(r.gpu.directPassMs[i]);
                    p.passes[LoopPassCount-2].Add(r.gpu.directMs);
                    // No compute batches is distinct from a measured zero.
                    if(r.gpu.computeSpanMs>=0.f)p.passes[LoopPassCount-1].Add(r.gpu.computeMs);
                    p.directSpan.Add(r.gpu.directSpanMs);p.computeSpan.Add(r.gpu.computeSpanMs);
                }
                if(r.drawMatched){++p.draws;p.geometry[9].Add(r.forestDrawClusters);}
                if(r.depthMatched)++p.depths;
                if(!r.details)continue;
                ++p.details;p.tlas+=r.tlasWork;p.dynamicBlas+=r.dynamicBlasWork;p.queries+=r.dxrQueries;
                p.pending+=r.forestPending;p.probes+=r.probeDispatches;
                p.resident.Add(r.residentMs);p.render.Add(r.cpu[DlssDiagnosticCapture::Render]);
                p.ray.Add(r.rayMs);p.mg2.Add(r.mg2Ms);p.graph.Add(r.graphMs);
                const double values[]={double(r.cameraTiles),double(r.cameraInstances),double(r.forestPages),
                    double(r.forestClusters),double(r.forestTriangles),double(r.forestBytes),double(r.candidates),
                    double(r.routed),double(r.raySlots)};
                for(size_t i=0;i<std::size(values);++i)p.geometry[i].Add(values[i]);
            }
        }
        // The terminal unsubmitted interval, if any, still consumes real time.
        const double tail=loopLastQpc&&loopEndQpc>loopLastQpc?1000.*QpcSeconds(loopEndQpc-loopLastQpc):0.;
        if(auto* last=LoopLookup(loopLastFrame))phases[last->phase].duration+=tail;
        phases[3].duration+=tail;
        auto& total=phases[3];
        const double duration=loopFirstQpc&&loopEndQpc>loopFirstQpc?QpcSeconds(loopEndQpc-loopFirstQpc):0.;
        const uint64_t intervals=loopSubmissions?loopSubmissions-1u:0u;
        const auto coverage=[](const PhaseStats& p){return p.submitted?double(p.matched)/double(p.submitted):0.;};
        const auto quantile=[](const std::vector<double>& values,size_t pct){
            return values.empty()?-1.:values[(values.size()*pct+99u)/100u-1u];
        };
        for(auto& p:phases)std::sort(p.intervals.begin(),p.intervals.end());
        const bool phaseCoverage=std::all_of(phases.begin(),phases.end(),[&](const PhaseStats& p){
            return p.submitted&&p.details==p.submitted&&coverage(p)>=.90;
        });
        const bool valid=loopRouteFinished&&duration>0.&&intervals>0&&!loopIntervalOverflow&&
            total.intervals.size()==intervals&&total.submitted==loopSubmissions&&total.frames==loopBegun&&
            phaseCoverage&&!loopGpuDuplicates&&!loopGpuUnexpected&&!loopDrawDuplicates&&!loopDepthDuplicates&&
            total.passes[static_cast<size_t>(DirectGpuPass::OpaqueResident)].n>0&&
            total.passes[static_cast<size_t>(DirectGpuPass::CpuDepth)].n>0;
        char line[2048];
        std::snprintf(line,sizeof(line),
            "loop_resultat valide=%u duree_reelle_s=%.6f debuts=%llu soumises=%llu intervalles=%llu fps_soumis=%.3f moyenne_ms=%.3f p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f max_ms=%.3f gpu_couverture=%.4f premiere_image=%llu derniere_image=%llu\r\n",
            unsigned(valid),duration,(unsigned long long)loopBegun,(unsigned long long)loopSubmissions,
            (unsigned long long)intervals,duration>0.?double(intervals)/duration:0.,
            duration>0.&&intervals?1000.*duration/double(intervals):-1.,quantile(total.intervals,50),
            quantile(total.intervals,95),quantile(total.intervals,99),quantile(total.intervals,100),
            coverage(total),(unsigned long long)loopFirstFrame,(unsigned long long)loopLastFrame);
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "loop_integrite gpu_associes=%llu gpu_manquants=%llu gpu_dupliques=%llu gpu_sans_image=%llu gpu_non_soumis=%llu cpu_manquants=%llu draw_dupliques=%llu depth_dupliques=%llu tampon_depasse=%u phases_valides=%u queue_fin_ms=%.3f\r\n",
            (unsigned long long)total.matched,(unsigned long long)(total.submitted-total.matched),
            (unsigned long long)loopGpuDuplicates,(unsigned long long)loopGpuUnexpected,(unsigned long long)loopGpuNonProjection,
            (unsigned long long)(total.submitted-total.details),(unsigned long long)loopDrawDuplicates,
            (unsigned long long)loopDepthDuplicates,unsigned(loopIntervalOverflow),unsigned(phaseCoverage),tail);
        DiagnosticLine(line);
        for(unsigned phase=0;phase<phases.size();++phase){
            const auto& p=phases[phase];const auto n=p.intervals.size();
            std::snprintf(line,sizeof(line),
                "loop_phase=%s premiere_image=%llu derniere_image=%llu debuts=%llu soumises=%llu intervalles=%zu duree_ms=%.3f fps_soumis=%.3f p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f max_ms=%.3f gpu_couverture=%.4f draw_echantillons=%llu depth_echantillons=%llu\r\n",
                phaseNames[phase],(unsigned long long)p.first,(unsigned long long)p.last,(unsigned long long)p.frames,
                (unsigned long long)p.submitted,n,p.duration,p.duration>0.?1000.*double(n)/p.duration:0.,
                quantile(p.intervals,50),quantile(p.intervals,95),quantile(p.intervals,99),quantile(p.intervals,100),
                coverage(p),(unsigned long long)p.draws,(unsigned long long)p.depths);
            DiagnosticLine(line);
            for(size_t i=0;i<LoopPassCount;++i){
                const auto& s=p.passes[i];
                if(phase==3u)std::snprintf(line,sizeof(line),"loop_gpu passe=%s echantillons=%llu moyenne_ms=%.4f pic_ms=%.4f\r\n",
                    names[i],(unsigned long long)s.n,s.Mean(),s.n?s.peak:-1.);
                else std::snprintf(line,sizeof(line),"loop_phase_gpu phase=%s passe=%s echantillons=%llu moyenne_ms=%.4f pic_ms=%.4f\r\n",
                    phaseNames[phase],names[i],(unsigned long long)s.n,s.Mean(),s.n?s.peak:-1.);
                DiagnosticLine(line);
            }
            std::snprintf(line,sizeof(line),
                "loop_phase_cpu phase=%s render_moy_ms=%.3f render_pic_ms=%.3f resident_moy_ms=%.3f resident_pic_ms=%.3f mg2_moy_ms=%.3f mg2_pic_ms=%.3f ray_moy_ms=%.3f ray_pic_ms=%.3f graph_moy_ms=%.3f graph_pic_ms=%.3f direct_span_moy_ms=%.3f direct_span_pic_ms=%.3f compute_span_moy_ms=%.3f compute_span_pic_ms=%.3f\r\n",
                phaseNames[phase],p.render.Mean(),p.render.n?p.render.peak:-1.,p.resident.Mean(),p.resident.n?p.resident.peak:-1.,
                p.mg2.Mean(),p.mg2.n?p.mg2.peak:-1.,p.ray.Mean(),p.ray.n?p.ray.peak:-1.,
                p.graph.Mean(),p.graph.n?p.graph.peak:-1.,p.directSpan.Mean(),p.directSpan.n?p.directSpan.peak:-1.,
                p.computeSpan.Mean(),p.computeSpan.n?p.computeSpan.peak:-1.);
            DiagnosticLine(line);
            std::snprintf(line,sizeof(line),
                "loop_phase_dxr phase=%s frames=%llu queries=%llu tlas_work=%llu dynamic_blas_work=%llu mg2_pending=%llu probes_dispatches=%llu\r\n",
                phaseNames[phase],(unsigned long long)p.details,(unsigned long long)p.queries,(unsigned long long)p.tlas,
                (unsigned long long)p.dynamicBlas,(unsigned long long)p.pending,(unsigned long long)p.probes);
            DiagnosticLine(line);
            constexpr const char* geometryNames[]={"camera_tiles","camera_instances","mg2_pages","mg2_clusters","mg2_triangles",
                "mg2_geometry_bytes","mg2_selection_candidates","mg2_routed_instances","dxr_ray_slots","mg2_draw_clusters_sampled"};
            for(size_t i=0;i<std::size(geometryNames);++i){
                const auto& s=p.geometry[i];
                std::snprintf(line,sizeof(line),"loop_phase_geometry phase=%s compteur=%s echantillons=%llu moyenne=%.2f pic=%.0f\r\n",
                    phaseNames[phase],geometryNames[i],(unsigned long long)s.n,s.Mean(),s.n?s.peak:-1.);
                DiagnosticLine(line);
            }
        }
        // Raw joined rows enable later analysis without changing this benchmark.
        for(const auto& r:loopRecords){
            if(!r.id)continue;
            const bool cpu=r.details,gpu=r.gpuMatched;
            const auto iv=[&](uint64_t v){return cpu?static_cast<long long>(v):-1ll;};
            const auto cv=[&](size_t i){return cpu?r.cpu[i]:-1.;};
            std::snprintf(line,sizeof(line),
                "loop_image=%llu phase=%s trajet_s=%.6f t_ms=%.3f sphere=%u soumis=%u cpu_valide=%u gpu_associe=%u intervalle_ms=%.3f "
                "xr_wait_ms=%.3f xr_begin_ms=%.3f prep_ms=%.3f acquire_ms=%.3f render_ms=%.3f end_ms=%.3f options_ms=%.3f resident_cpu_ms=%.3f mg2_cpu_ms=%.3f ray_cpu_ms=%.3f graph_cpu_ms=%.3f mg2_publish_cpu_ms=%.3f "
                "direct_actif_ms=%.4f direct_span_ms=%.4f compute_actif_ms=%.4f compute_span_ms=%.4f opaque_resident_ms=%.4f depth_ms=%.4f tlas_build_ms=%.4f tlas_update_ms=%.4f reflection_post_ms=%.4f "
                "scene_raster=%lld sphere_visible=%lld camera_tiles=%lld camera_instances=%lld mg2_pages=%lld mg2_clusters=%lld mg2_triangles=%lld mg2_geometry_bytes=%lld mg2_ray_pages=%lld mg2_backend=%lld mg2_request_failed=%lld mg2_selection_candidates=%lld mg2_routed_instances=%lld mg2_triangle_budget=%lld mg2_publications=%lld "
                "dxr_enabled=%lld dxr_queries=%lld dxr_ray_slots=%lld dxr_tlas_work=%lld dxr_dynamic_blas_work=%lld dxr_probes_dispatches=%lld mg2_pending=%lld mg2_draw_clusters_sampled=%lld "
                "width=%lld height=%lld output_width=%lld output_height=%lld views=%lld reflections=%lld solar=%lld aa=%lld vrs=%lld dlss_status=%lld vram_mio=%lld budget_mio=%lld\r\n",
                (unsigned long long)r.id,phaseNames[r.phase],r.route,1000.*QpcSeconds(r.completed-loopFirstQpc),
                r.sphere,unsigned(r.projection),unsigned(cpu),unsigned(gpu),r.interval,
                cv(0),cv(1),cv(2),cv(3),cv(4),cv(5),cv(6),r.residentMs,r.mg2Ms,r.rayMs,r.graphMs,r.publishMs,
                r.gpu.directMs,r.gpu.directSpanMs,r.gpu.computeSpanMs>=0.f?r.gpu.computeMs:-1.f,r.gpu.computeSpanMs,
                r.gpu.PassMs(DirectGpuPass::OpaqueResident),r.gpu.PassMs(DirectGpuPass::CpuDepth),
                r.gpu.PassMs(DirectGpuPass::TlasBuild),r.gpu.PassMs(DirectGpuPass::TlasUpdate),r.gpu.PassMs(DirectGpuPass::ReflectionPost),
                iv(r.sceneRaster),iv(r.sphereInView),iv(r.cameraTiles),iv(r.cameraInstances),iv(r.forestPages),iv(r.forestClusters),
                iv(r.forestTriangles),iv(r.forestBytes),iv(r.forestRayPages),iv(r.forestBackend),iv(r.forestFailed),
                iv(r.candidates),iv(r.routed),iv(r.triangleBudget),iv(r.publications),iv(r.dxrEnabled),iv(r.dxrQueries),iv(r.raySlots),
                iv(r.tlasWork),iv(r.dynamicBlasWork),iv(r.probeDispatches),iv(r.forestPending),
                r.drawMatched?static_cast<long long>(r.forestDrawClusters):-1ll,
                iv(r.width),iv(r.height),iv(r.outputWidth),iv(r.outputHeight),iv(r.views),iv(r.reflections),iv(r.solar),
                iv(r.aa),iv(r.vrs),iv(r.dlss),iv(r.vramUsed>>20),iv(r.vramBudget>>20));
            DiagnosticLine(line);
            if(r.depthMatched){
                std::snprintf(line,sizeof(line),
                    "loop_depth_image=%llu candidates=%llu occluders=%llu occluded=%llu submitted=%llu meshlets_native=%llu meshlets_mg2=%llu meshlets_rejected=%llu color_only=%llu\r\n",
                    (unsigned long long)r.id,(unsigned long long)r.depth[0],(unsigned long long)r.depth[1],
                    (unsigned long long)r.depth[2],(unsigned long long)r.depth[3],(unsigned long long)r.depth[4],
                    (unsigned long long)r.depth[5],(unsigned long long)r.depth[6],(unsigned long long)r.depth[7]);
                DiagnosticLine(line);
            }
        }
        return valid;
    }
    std::optional<Graphics::DepthMode> lastDepthMode;
    void LogDepthMode(Graphics& graphics){
        const auto active=graphics.ActiveDepthMode();
        const auto name=[](Graphics::DepthMode mode){
            switch(mode){
            case Graphics::DepthMode::Baseline:return "baseline";
            case Graphics::DepthMode::Hybrid:return "hybrid";
            default:return "selective";
            }
        };
        if(!lastDepthMode||*lastDepthMode!=active){
            char line[128];std::snprintf(line,sizeof(line),"depth_mode_requested=%s depth_mode_active=%s\r\n",name(graphics.RequestedDepthMode()),name(active));
            DiagnosticLine(line);
            lastDepthMode=active;
        }
    }
    uint64_t depthCountSamples{},depthTimeSamples{},depthCutSamples{};
    uint64_t depthCountFirst{},depthCountLast{},depthTimeFirst{},depthTimeLast{};
    std::array<uint64_t,8> depthCounts{};
    double depthTotal{},depthRemaining{},depthCut{},depthOccluders{};
    void CollectDepth(Graphics& graphics,bool flush=false){
        if(!depthEnabled)return;
        std::array<DepthDiagnosticSample,6> counts{};
        const auto nc=graphics.ReadDepthDiagnostics(counts);
        for(size_t i=0;i<nc;++i){
            const auto& s=counts[i];
            CollectLoopDepth(s);
            if(!depthCountSamples)depthCountFirst=s.frame;
            depthCountFirst=std::min(depthCountFirst,s.frame);
            depthCountLast=std::max(depthCountLast,s.frame);
            ++depthCountSamples;
            for(size_t j=0;j<depthCounts.size();++j)depthCounts[j]+=s.counts[j];
        }
        std::array<SphereGpuTimings,12> timings{};
        const auto nt=graphics.ReadSphereGpuTimings(timings);
        for(size_t i=0;i<nt;++i){
            const auto& s=timings[i];
            CollectLoopGpu(s);
            const float total=s.PassMs(DirectGpuPass::CpuDepth),remaining=s.PassMs(DirectGpuPass::DepthRemaining);
            if(total<0.f||remaining<0.f)continue;
            if(!depthTimeSamples)depthTimeFirst=s.frame;
            depthTimeFirst=std::min(depthTimeFirst,s.frame);
            depthTimeLast=std::max(depthTimeLast,s.frame);
            ++depthTimeSamples;depthTotal+=total;depthRemaining+=remaining;
            const float seed=s.PassMs(DirectGpuPass::DepthOccluders);
            if(seed>=0.f)depthOccluders+=seed;
            const float cut=s.PassMs(DirectGpuPass::DepthCut);
            if(cut>=0.f){++depthCutSamples;depthCut+=cut;}
        }
        if(!flush||(!depthCountSamples&&!depthTimeSamples))return;
        const auto mean=[&](size_t j){return depthCountSamples?double(depthCounts[j])/double(depthCountSamples):-1.;};
        char line[1000];
        std::snprintf(line,sizeof(line),
            "depth_strategy=staged_current_frame depth_count_samples=%llu depth_count_first=%llu depth_count_last=%llu "
            "depth_time_samples=%llu depth_time_first=%llu depth_time_last=%llu depth_cut_samples=%llu "
            "depth_candidates=%.1f depth_occluders=%.1f depth_occluded=%.1f depth_submitted=%.1f "
            "depth_meshlets_native=%.1f depth_meshlets_mg2=%.1f depth_meshlets_rejected=%.1f depth_color_only=%.1f "
            "depth_occluders_ms=%.3f depth_remaining_ms=%.3f depth_cut_ms=%.3f depth_total_ms=%.3f\r\n",
            static_cast<unsigned long long>(depthCountSamples),static_cast<unsigned long long>(depthCountFirst),
            static_cast<unsigned long long>(depthCountLast),static_cast<unsigned long long>(depthTimeSamples),
            static_cast<unsigned long long>(depthTimeFirst),static_cast<unsigned long long>(depthTimeLast),
            static_cast<unsigned long long>(depthCutSamples),mean(0),mean(5),mean(6),mean(1),mean(2),mean(3),mean(4),mean(7),
            depthTimeSamples?depthOccluders/double(depthTimeSamples):-1.,
            depthTimeSamples?depthRemaining/double(depthTimeSamples):-1.,
            depthTimeSamples?depthCut/double(depthTimeSamples):-1.,
            depthTimeSamples?depthTotal/double(depthTimeSamples):-1.);
        DiagnosticLine(line);
        depthCountSamples=depthTimeSamples=depthCutSamples=0;
        depthCountFirst=depthCountLast=depthTimeFirst=depthTimeLast=0;
        depthCounts={};depthTotal=depthRemaining=depthCut=depthOccluders=0.;
    }
    uint64_t opticalSamples{};
    std::array<uint64_t,23> opticalTotals{};
    void CollectOptical(Graphics& graphics,bool finish=false){
        std::array<OpticalDiagnosticSample,6> samples{};
        const auto count=graphics.ReadOpticalDiagnostics(samples);
        std::array<uint64_t,23> windowCounts{};
        for(size_t i=0;i<count;++i){
            ++opticalSamples;
            for(size_t j=0;j<windowCounts.size();++j){
                windowCounts[j]+=samples[i].counts[j];
                opticalTotals[j]+=samples[i].counts[j];
            }
        }
        char line[1536];
        if(count){
            const double hit=windowCounts[0]?100.0*double(windowCounts[1])/double(windowCounts[0]):0.;
            std::snprintf(line,sizeof(line),
                "optique_image_debut=%llu optique_image=%llu optique_echantillons=%zu optique_echantillonnage=sampled_1_sur_256 "
                "soleil_demandes=%llu soleil_cache_hits=%llu soleil_cache_hit_pct=%.2f soleil_rayons_combines=%llu "
                "soleil_candidats_refuses=%llu reflet_demandes=%llu reflet_rayons_nouveaux=%llu "
                "soleil_rayons_statiques=%llu soleil_rayons_dynamiques=%llu soleil_zero_statique=%llu soleil_cache_misses=%llu reflet_partage_candidats=%llu reflet_partages=%llu reflet_partage_rejets=%llu reflet_historique_demandes=%llu reflet_historique_hits=%llu reflet_historique_rejets=%llu reflet_historique_bypass=%llu soleil_partage_candidats=%llu soleil_partages=%llu soleil_partage_rejets=%llu soleil_sans_ombres=%llu soleil_temoin_demandes=%llu reflet_temoin_borne=%llu\r\n",
                static_cast<unsigned long long>(samples[0].frame),static_cast<unsigned long long>(samples[count-1].frame),count,
                static_cast<unsigned long long>(windowCounts[0]),static_cast<unsigned long long>(windowCounts[1]),hit,
                static_cast<unsigned long long>(windowCounts[2]),static_cast<unsigned long long>(windowCounts[3]),
                static_cast<unsigned long long>(windowCounts[4]),static_cast<unsigned long long>(windowCounts[5]),
                static_cast<unsigned long long>(windowCounts[6]),static_cast<unsigned long long>(windowCounts[7]),
                static_cast<unsigned long long>(windowCounts[8]),static_cast<unsigned long long>(windowCounts[9]),
                static_cast<unsigned long long>(windowCounts[10]),static_cast<unsigned long long>(windowCounts[11]),
                static_cast<unsigned long long>(windowCounts[12]),
                static_cast<unsigned long long>(windowCounts[13]),static_cast<unsigned long long>(windowCounts[14]),
                static_cast<unsigned long long>(windowCounts[15]),static_cast<unsigned long long>(windowCounts[16]),
                static_cast<unsigned long long>(windowCounts[17]),static_cast<unsigned long long>(windowCounts[18]),
                static_cast<unsigned long long>(windowCounts[19]),static_cast<unsigned long long>(windowCounts[20]),
                static_cast<unsigned long long>(windowCounts[21]),static_cast<unsigned long long>(windowCounts[22]));
            DiagnosticLine(line);
        }else if(!finish)DiagnosticLine("optique_echantillonnage=indisponible\r\n");
        if(finish){
            const double hit=opticalTotals[0]?100.0*double(opticalTotals[1])/double(opticalTotals[0]):0.;
            std::snprintf(line,sizeof(line),
                "optique_synthese echantillons=%llu soleil_demandes=%llu soleil_cache_hits=%llu soleil_cache_hit_pct=%.2f "
                "soleil_rayons_combines=%llu soleil_candidats_refuses=%llu reflet_demandes=%llu reflet_rayons_nouveaux=%llu "
                "soleil_rayons_statiques=%llu soleil_rayons_dynamiques=%llu soleil_zero_statique=%llu soleil_cache_misses=%llu reflet_partage_candidats=%llu reflet_partages=%llu reflet_partage_rejets=%llu reflet_historique_demandes=%llu reflet_historique_hits=%llu reflet_historique_rejets=%llu reflet_historique_bypass=%llu soleil_partage_candidats=%llu soleil_partages=%llu soleil_partage_rejets=%llu soleil_sans_ombres=%llu soleil_temoin_demandes=%llu reflet_temoin_borne=%llu\r\n",
                static_cast<unsigned long long>(opticalSamples),static_cast<unsigned long long>(opticalTotals[0]),
                static_cast<unsigned long long>(opticalTotals[1]),hit,static_cast<unsigned long long>(opticalTotals[2]),
                static_cast<unsigned long long>(opticalTotals[3]),static_cast<unsigned long long>(opticalTotals[4]),
                static_cast<unsigned long long>(opticalTotals[5]),
                static_cast<unsigned long long>(opticalTotals[6]),static_cast<unsigned long long>(opticalTotals[7]),
                static_cast<unsigned long long>(opticalTotals[8]),static_cast<unsigned long long>(opticalTotals[9]),
                static_cast<unsigned long long>(opticalTotals[10]),static_cast<unsigned long long>(opticalTotals[11]),
                static_cast<unsigned long long>(opticalTotals[12]),
                static_cast<unsigned long long>(opticalTotals[13]),static_cast<unsigned long long>(opticalTotals[14]),
                static_cast<unsigned long long>(opticalTotals[15]),static_cast<unsigned long long>(opticalTotals[16]),
                static_cast<unsigned long long>(opticalTotals[17]),static_cast<unsigned long long>(opticalTotals[18]),
                static_cast<unsigned long long>(opticalTotals[19]),static_cast<unsigned long long>(opticalTotals[20]),
                static_cast<unsigned long long>(opticalTotals[21]),static_cast<unsigned long long>(opticalTotals[22]));
            DiagnosticLine(line);
        }
    }
    void Record(const DlssDiagnosticCapture::Sample& sample,const DlssDiagnosticState& gpu,
                const GraphicsMetrics& metrics,uint64_t frame,Graphics& graphics,uint32_t views,const ShuttlePilot* shuttle=nullptr,double xrPeriodMs=0.){
        sessionFrame.store(frame,std::memory_order_relaxed);
        const auto now=GetTickCount64();
        if(!started)started=window=now;
        // Record individual pauses on a monotonic clock, not a two-second peak.
        const int64_t eventQpc=QpcCounter();
        if(!stallOriginQpc)stallOriginQpc=eventQpc;
        const double gapMs=lastFrameQpc?1000.*QpcSeconds(eventQpc-lastFrameQpc):0.;
        const auto stallCluster=graphics.GetMg2ClusterStatus();
        if(loopTiming)LoopDetails(frame,sample,metrics,stallCluster,graphics.GetRenderingState(),views);
        const bool publication=stallCluster.publications!=lastStallPublications;
        const bool currentRender=stallCluster.traceRenderFrame==frame;
        const bool slow=gapMs>=60.||sample.ms[DlssDiagnosticCapture::Render]>=40.;
        if(slow||publication||(currentRender&&(stallCluster.traceHudTick||stallCluster.traceForestRequestMs>0.f||
            stallCluster.traceForestRayCompared||stallCluster.traceForestRayDirty||stallCluster.traceForestShadowDirty))){
            const double delta=slow&&lastStallQpc?1000.*QpcSeconds(eventQpc-lastStallQpc):-1.;
            char event[1024];
            std::snprintf(event,sizeof(event),
                "cadence t_ms=%.3f image=%llu pause=%u intervalle_ms=%.3f depuis_pause_ms=%.3f "
                "xr_wait_ms=%.3f xr_begin_ms=%.3f prep_ms=%.3f acquire_ms=%.3f render_ms=%.3f end_ms=%.3f options_ms=%.3f "
                "resident_cpu_ms=%.3f mg2_cpu_ms=%.3f ray_cpu_ms=%.3f graph_cpu_ms=%.3f "
                "mg2_publish_cpu_ms=%.3f mg2_retire_cpu_ms=%.3f mg2_request_cpu_ms=%.3f mg2_ray_compared=%u mg2_ray_dirty=%u mg2_shadow_dirty=%u hud_1hz=%u publication=%u publications=%u clas_construits=%u clas_reutilises=%u soumis=%u\r\n",
                1000.*QpcSeconds(eventQpc-stallOriginQpc),static_cast<unsigned long long>(frame),unsigned(slow),gapMs,delta,
                sample.ms[DlssDiagnosticCapture::Wait],sample.ms[DlssDiagnosticCapture::Begin],
                sample.ms[DlssDiagnosticCapture::Prepare],sample.ms[DlssDiagnosticCapture::Acquire],
                sample.ms[DlssDiagnosticCapture::Render],sample.ms[DlssDiagnosticCapture::End],sample.ms[DlssDiagnosticCapture::Update],
                currentRender?stallCluster.traceResidentMs:-1.f,currentRender?stallCluster.traceForestMs:-1.f,
                currentRender?stallCluster.traceRayMs:-1.f,currentRender?stallCluster.traceGraphMs:-1.f,
                currentRender?stallCluster.traceForestPublishMs:-1.f,currentRender?stallCluster.traceForestRetireMs:-1.f,
                currentRender?stallCluster.traceForestRequestMs:-1.f,
                currentRender?stallCluster.traceForestRayCompared:0u,currentRender?stallCluster.traceForestRayDirty:0u,
                currentRender?stallCluster.traceForestShadowDirty:0u,
                unsigned(currentRender&&stallCluster.traceHudTick),unsigned(publication),stallCluster.publications,
                stallCluster.clasBuilt,stallCluster.clasReused,unsigned(sample.submitted));
            stallEvents+=event;
            if(slow)lastStallQpc=eventQpc;
        }
        lastFrameQpc=eventQpc;lastStallPublications=stallCluster.publications;
        ++frames;
        wanted+=sample.wanted;prepared+=sample.prepared;submitted+=sample.submitted;
        for(size_t i=0;i<peaks.size();++i)peaks[i]=std::max(peaks[i],sample.ms[i]);
        CollectDepth(graphics);
        if(now-window<2000)return;
        if(!stallEvents.empty()){DiagnosticLine(stallEvents.c_str());stallEvents.clear();}
        CollectDepth(graphics,true);
        char line[1280];
        std::snprintf(line,sizeof(line),
            "session_ms=%llu image=%llu fenetre_ms=%llu images=%u demandees=%u preparees=%u soumises=%u "
            "xr_periode_ms=%.2f xr_attente_pic_ms=%.2f xr_debut_pic_ms=%.2f preparation_pic_ms=%.2f acquisition_pic_ms=%.2f "
            "rendu_cpu_pic_ms=%.2f soumission_pic_ms=%.2f options_pic_ms=%.2f "
            "gpu_image=%llu gpu_direct_ms=%.2f gpu_compute_ms=%.2f gpu_direct_pic_ms=%.2f "
            "gpu_direct_lot=\"%s\" gpu_compute_pic_ms=%.2f gpu_compute_lot=\"%s\" "
            "ngx_gpu_ms=%.2f dlss=%.3f vram_mio=%llu budget_mio=%llu\r\n",
            now-started,static_cast<unsigned long long>(frame),now-window,frames,wanted,prepared,submitted,
            xrPeriodMs,peaks[0],peaks[1],peaks[2],peaks[3],peaks[4],peaks[5],peaks[6],
            static_cast<unsigned long long>(gpu.gpuFrame),gpu.directMs,gpu.computeMs,gpu.directPeakMs,
            gpu.directPeakBatch.data(),gpu.computePeakMs,gpu.computePeakBatch.data(),
            gpu.dlssGpuMs,gpu.requestedScale,static_cast<unsigned long long>(metrics.vramUsed>>20),
            static_cast<unsigned long long>(metrics.vramBudget>>20));
        DiagnosticLine(line);
        if(!opticalConfigLogged){
            const auto state=graphics.GetRenderingState();
            if(state.frame){
                const auto mode=state.applied.reflections;
                std::snprintf(line,sizeof(line),
                    "optique_version=6 soleil_mode=%s soleil_cache=off reflet_partage=wave_lobe_2x2_fast reflet_historique=post_trace_only sondes=local_fixed_time reflexions=%s msaa=%u resolution_oeil=%ux%u dlss=%u vrs=%u vues=%u cache_vram_mio=%u\r\n",
                    state.applied.solarVisibility==SceneSolarVisibility::Low?"low":state.applied.solarVisibility==SceneSolarVisibility::Adaptive?"medium":state.applied.solarVisibility==SceneSolarVisibility::Exact?"high":"no_shadows",
                    mode==SceneReflections::Full?"full":mode==SceneReflections::Selective?"selective":"ambient",
                    state.applied.antialiasing==SceneAntialiasing::Msaa4?4u:1u,state.width,state.height,
                    unsigned(state.dlss==DlssRenderStatus::Active),unsigned(state.applied.peripheral==PeripheralShading::Auto),
                    views,state.opticalCacheBytes>>20u);
                DiagnosticLine(line);opticalConfigLogged=true;
            }
        }
        // CPU-side publication counters; no GPU queries or waits in loop.
        const auto cluster=graphics.GetMg2ClusterStatus();
        std::snprintf(line,sizeof(line),
            "mg2_publication image=%llu api=%s publications=%u routes_seules=%u "
            "clas_construits_cumul=%u clas_reutilises_cumul=%u clas_partages_cumul=%u generations_reutilisees=%u "
            "variantes=%u meshlets_raster_residents=%u instances_routees=%u clas_reserve_octets=%llu blas_reserve_octets=%llu "
            "mg2_select_worker_ms=%.3f mg2_pack_worker_ms=%.3f "
            "mg2_build_worker_ms=%.3f mg2_allocate_worker_ms=%.3f mg2_upload_worker_ms=%.3f "
            "mg2_submit_worker_ms=%.3f mg2_clas_gpu_ms=%.3f mg2_blas_gpu_ms=%.3f "
            "mg2_wait_worker_ms=%.3f mg2_validate_worker_ms=%.3f mg2_cleanup_worker_ms=%.3f "
            "mg2_candidate_worker_ms=%.3f mg2_retire_worker_ms=%.3f mg2_retired=%u mg2_retire_backlog=%u "
            "mg2_unchanged=%u mg2_discarded=%u mg2_generation_age_ms=%.3f dernier_echec=%s code=%d\r\n",
            static_cast<unsigned long long>(frame),Mg2BackendName(cluster.lastPublished),
            cluster.publications,cluster.routeOnlyPublications,cluster.clasBuilt,cluster.clasReused,
            cluster.clasDuplicate,cluster.generationReusePublications,cluster.variants,cluster.rasterMeshlets,cluster.routedInstances,
            static_cast<unsigned long long>(cluster.clasBytes),static_cast<unsigned long long>(cluster.blasBytes),
            cluster.selectWorkerMs,cluster.packWorkerMs,cluster.buildWorkerMs,cluster.allocateWorkerMs,
            cluster.uploadWorkerMs,cluster.submitWorkerMs,cluster.clasMs,cluster.blasMs,
            cluster.waitWorkerMs,cluster.validateWorkerMs,cluster.cleanupWorkerMs,
            cluster.candidateWorkerMs,cluster.retireWorkerMs,cluster.retiredGenerations,cluster.retireBacklog,
            cluster.unchangedSelections,cluster.discardedSelections,cluster.generationAgeMs,cluster.lastFailure,cluster.buildCode);
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "mg2_gpu_selection image=%llu dispatches=%u worker_gpu_roundtrip_ms=%.3f readback_bytes=%llu compact_bytes=%llu unique_cuts=%llu visited_nodes=%llu pruned_subtrees=%llu\r\n",
            static_cast<unsigned long long>(frame),cluster.gpuSelectDispatches,cluster.gpuSelectWorkerMs,
            static_cast<unsigned long long>(cluster.gpuSelectReadbackBytes),
            static_cast<unsigned long long>(cluster.gpuSelectCompactBytes),
            static_cast<unsigned long long>(cluster.gpuSelectUniqueCuts),
            static_cast<unsigned long long>(cluster.gpuSelectVisitedNodes),
            static_cast<unsigned long long>(cluster.gpuSelectPrunedNodes));
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "mg2_schedule image=%llu requests=%llu idle_skips=%llu retries=%llu failure_skips=%llu "
            "interval_ms=%.3f min_interval_ms=%.3f lead_ms=%.3f prediction_ms=%.3f\r\n",
            static_cast<unsigned long long>(frame),
            static_cast<unsigned long long>(cluster.scheduleRequests),
            static_cast<unsigned long long>(cluster.scheduleIdleSkips),
            static_cast<unsigned long long>(cluster.scheduleRetries),
            static_cast<unsigned long long>(cluster.scheduleFailureSkips),
            cluster.scheduleIntervalMs,cluster.scheduleMinIntervalMs,
            cluster.scheduleLeadMs,cluster.schedulePredictionMs);
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "mg2_input_registry image=%llu full_rebuild=%u changed_tiles=%llu scanned_objects=%llu scanned_statics=%llu\r\n",
            static_cast<unsigned long long>(frame),unsigned(cluster.inputFullRebuild),
            static_cast<unsigned long long>(cluster.inputTilesChanged),
            static_cast<unsigned long long>(cluster.inputObjectsScanned),
            static_cast<unsigned long long>(cluster.inputStaticsScanned));
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "mg2_gpu_registry image=%llu instances=%llu resident_bytes=%llu upload_bytes=%llu\r\n",
            static_cast<unsigned long long>(frame),static_cast<unsigned long long>(cluster.registryInstances),
            static_cast<unsigned long long>(cluster.registryGpuBytes),static_cast<unsigned long long>(cluster.registryUploadBytes));
        DiagnosticLine(line);
        // Reuse the existing periodic CPU-only journal; route metrics describe
        // the last completed selection, which may not yet be published.
        std::snprintf(line,sizeof(line),
            "mg2_coverage image=%llu candidats=%u eligibles=%u routes_selection=%u routes_publiees=%u\r\n",
            static_cast<unsigned long long>(frame),cluster.selectionCandidates,cluster.selectionEligible,
            cluster.selectionRouted,cluster.routedInstances);
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "mg2_memory image=%llu allocation_requise_octets=%llu disponible_octets=%llu politique=%s\r\n",
            static_cast<unsigned long long>(frame),
            static_cast<unsigned long long>(cluster.buildRequiredBytes),
            static_cast<unsigned long long>(cluster.buildAvailableBytes),
            "erreur_projetee_budget_dxgi");
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "mg2_cpu_cache image=%llu source_octets=%llu raster_octets=%llu variantes=%llu hits_cumul=%llu misses_cumul=%llu evictions_cumul=%llu\r\n",
            static_cast<unsigned long long>(frame),
            static_cast<unsigned long long>(cluster.sourceGeometryBytes),
            static_cast<unsigned long long>(cluster.rasterCacheBytes),
            static_cast<unsigned long long>(cluster.rasterCacheEntries),
            static_cast<unsigned long long>(cluster.rasterCacheHits),
            static_cast<unsigned long long>(cluster.rasterCacheMisses),
            static_cast<unsigned long long>(cluster.rasterCacheEvictions));
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "mg2_gpu_cache image=%llu clas_entrees=%llu blas_entrees=%llu octets=%llu evictions_cumul=%llu blas_construits_cumul=%llu blas_reutilises_cumul=%llu clas_reference_evitees_cumul=%llu\r\n",
            static_cast<unsigned long long>(frame),
            static_cast<unsigned long long>(cluster.accelerationCacheClas),
            static_cast<unsigned long long>(cluster.accelerationCacheBlas),
            static_cast<unsigned long long>(cluster.accelerationCacheBytes),
            static_cast<unsigned long long>(cluster.accelerationCacheEvictions),
            static_cast<unsigned long long>(cluster.blasBuilt),
            static_cast<unsigned long long>(cluster.blasReused),
            static_cast<unsigned long long>(cluster.clasSkippedByBlasReuse));
        DiagnosticLine(line);
        CollectOptical(graphics);
        if(shuttle)shuttle->LogSample(frame);
        window=now;frames=wanted=prepared=submitted=0;peaks={};
    }
};

struct Mg2Trace {
    ULONGLONG start{};
    uint64_t firstLiveFrame{},vramPeak{},budgetMin{};
    unsigned submitted{},wanted{},skyFrames{},sceneFrames{};
    uint32_t peakCameraTiles{},peakCameraInstances{};
    uint32_t forestFrames{},forestRayFrames{},forestClasFrames{},forestNvapiFrames{};
    uint32_t forestPagesMin{},forestPagesMax{},forestClusters{},forestTriangles{},forestBytes{};
    uint32_t forestDrawSamples{},forestDrawPeak{};
    uint32_t forestRoutesVerified{},forestRoutesFailed{};
    bool forestRequestFailed{};
    size_t peakWorktops{};
    enum Timing {Cpu,Direct,Compute,Campus,Count};
    std::array<std::vector<float>,Count> samples;
    std::array<std::vector<float>,static_cast<size_t>(DirectGpuPass::Count)> passSamples;

    void Record(Graphics& graphics,const XRFrame& frame,const DlssDiagnosticCapture::Sample& cpu,
                const GraphicsMetrics& metrics,const BuildingCampus& campus,const WorldRegistry& world,
                double campusMs){
        const auto now=GetTickCount64();
        if(!start)start=now;
        if(!firstLiveFrame&&frame.submitted)firstLiveFrame=frame.input.frameId;
        wanted+=cpu.wanted;
        submitted+=frame.submitted;
        if(frame.submitted){
            samples[Cpu].push_back(float(cpu.ms[DlssDiagnosticCapture::Prepare]+cpu.ms[DlssDiagnosticCapture::Render]));
            if(frame.sceneRaster)++sceneFrames;
            else ++skyFrames;
            peakCameraTiles=std::max(peakCameraTiles,frame.cameraTiles);
            peakCameraInstances=std::max(peakCameraInstances,frame.cameraInstances);
            if(frame.forestPages){
                forestPagesMin=forestFrames?std::min(forestPagesMin,frame.forestPages):frame.forestPages;
                ++forestFrames;
                forestPagesMax=std::max(forestPagesMax,frame.forestPages);
                forestClusters=frame.forestClusters;
                forestTriangles=frame.forestTriangles;
                forestBytes=frame.forestGeometryBytes;
            }
            forestRayFrames+=frame.forestRayPages!=0u;
            forestClasFrames+=frame.forestRayBackend!=Mg2RayBackend::Standard;
            forestNvapiFrames+=frame.forestRayBackend==Mg2RayBackend::Nvapi;
            forestRoutesVerified+=frame.forestRayRouteSample==1u;
            forestRoutesFailed+=frame.forestRayRouteSample==2u;
            forestRequestFailed|=frame.forestRequestFailed;
            if(frame.forestDrawSampleFrame){
                ++forestDrawSamples;
                forestDrawPeak=std::max(forestDrawPeak,frame.forestDrawClusters);
            }
        }
        samples[Campus].push_back(float(campusMs));
        std::array<SphereGpuTimings,12> gpu{};
        const auto count=graphics.ReadSphereGpuTimings(gpu);
        for(size_t i=0;i<count;++i){
            if(!firstLiveFrame||gpu[i].frame<firstLiveFrame)continue;
            if(gpu[i].directMs>=0.f)samples[Direct].push_back(gpu[i].directMs);
            if(gpu[i].computeMs>=0.f)samples[Compute].push_back(gpu[i].computeMs);
            for(size_t pass=0;pass<passSamples.size();++pass){
                const float ms=gpu[i].directPassMs[pass];
                if(ms>=0.f)passSamples[pass].push_back(ms);
            }
        }
        const auto worktops=campus.ResidentWorktops();
        peakWorktops=std::max(peakWorktops,worktops);
        vramPeak=std::max(vramPeak,metrics.vramUsed);
        if(metrics.vramBudget)budgetMin=budgetMin?std::min(budgetMin,metrics.vramBudget):metrics.vramBudget;
        const auto elapsed=now-start;
        if(elapsed<2000)return;
        for(auto& timings:samples)std::sort(timings.begin(),timings.end());
        for(auto& timings:passSamples)std::sort(timings.begin(),timings.end());
        const auto quantile=[](const std::vector<float>& values,size_t percentile){
            if(values.empty())return -1.f;
            return values[(values.size()*percentile+99u)/100u-1u];
        };
        const auto pass95=[&](DirectGpuPass pass){return quantile(passSamples[static_cast<size_t>(pass)],95);};
        char line[1024];
        std::snprintf(line,sizeof(line),
            "mg2 backend=%s frame=%llu campus_revision=%llu tuiles=%llu lumieres=%zu postes_residents=%zu postes_pic=%zu "
            "claviers_residents=%zu pieces_residentes=%zu crateres_publies=%zu "
            "soumises=%u demandees=%u fps_soumis=%.2f pixels_oeil=%ux%u "
            "cpu_p95_ms=%.3f cpu_p99_ms=%.3f gpu_echantillons=%zu direct_p95_ms=%.3f direct_p99_ms=%.3f "
            "compute_p95_ms=%.3f compute_p99_ms=%.3f campus_p95_ms=%.3f present_p95_ms=%.3f membrane_p95_ms=%.3f "
            "opaque_p95_ms=%.3f opaque_resident_p95_ms=%.3f opaque_tail_p95_ms=%.3f "
            "transparent_p95_ms=%.3f resolve_color_p95_ms=%.3f "
            "reflets_post_p95_ms=%.3f reflets_composite_p95_ms=%.3f "
            "tlas_build_p95_ms=%.3f tlas_update_p95_ms=%.3f "
            "ciel_frames=%u scene_frames=%u tuiles_camera_pic=%u instances_camera_pic=%u "
            "vram_pic_mio=%llu budget_min_mio=%llu\r\n",
            forestNvapiFrames?"nvapi_clas_foret":forestClasFrames?"dxr_clas_foret":"dxr_standard",
            static_cast<unsigned long long>(frame.input.frameId),static_cast<unsigned long long>(campus.Revision()),
            static_cast<unsigned long long>(world.TileCount()),campus.Lights().size(),worktops,peakWorktops,
            campus.ResidentKeyboards(),campus.ResidentRooms(),campus.GroundCraterCount(),submitted,wanted,
            double(submitted)*1000./double(elapsed),metrics.width,metrics.height,quantile(samples[Cpu],95),quantile(samples[Cpu],99),
            samples[Direct].size(),quantile(samples[Direct],95),quantile(samples[Direct],99),
            quantile(samples[Compute],95),quantile(samples[Compute],99),quantile(samples[Campus],95),
            pass95(DirectGpuPass::Present),pass95(DirectGpuPass::Membrane),pass95(DirectGpuPass::Opaque),
            pass95(DirectGpuPass::OpaqueResident),pass95(DirectGpuPass::OpaqueTail),
            pass95(DirectGpuPass::Transparent),pass95(DirectGpuPass::ResolveColor),
            pass95(DirectGpuPass::ReflectionPost),pass95(DirectGpuPass::ReflectionComposite),
            pass95(DirectGpuPass::TlasBuild),pass95(DirectGpuPass::TlasUpdate),
            skyFrames,sceneFrames,peakCameraTiles,peakCameraInstances,
            static_cast<unsigned long long>(vramPeak>>20),static_cast<unsigned long long>(budgetMin>>20));
        DiagnosticLine(line);
        const auto cluster=graphics.GetMg2ClusterStatus();
        std::snprintf(line,sizeof(line),"mg2_foret_live frame=%llu raster=%u tlas=%u clas=%u nvapi=%u "
            "pages_min=%u pages_max=%u clusters=%u triangles=%u octets_geometrie=%u requete_refusee=%u "
            "tirages_echantillons=%u clusters_soumis_pic=%u routes_tlas_ok=%u routes_tlas_erreur=%u "
            "publications=%u api_publication=%s clas_ms=%.3f blas_ms=%.3f "
            "clas_reserve_octets=%llu blas_reserve_octets=%llu dernier_echec=%s code=%d "
            "variantes=%u instances_routees=%u candidats=%u publications_routes_seules=%u "
            "clas_construits_cumul=%u clas_reutilises_cumul=%u clas_partages_cumul=%u generations_reutilisees=%u\r\n",
            static_cast<unsigned long long>(frame.input.frameId),forestFrames,forestRayFrames,forestClasFrames,forestNvapiFrames,
            forestPagesMin,forestPagesMax,forestClusters,forestTriangles,forestBytes,uint32_t(forestRequestFailed),
            forestDrawSamples,forestDrawPeak,forestRoutesVerified,forestRoutesFailed,cluster.publications,
            Mg2BackendName(cluster.lastPublished),cluster.clasMs,cluster.blasMs,
            static_cast<unsigned long long>(cluster.clasBytes),static_cast<unsigned long long>(cluster.blasBytes),
            cluster.lastFailure,cluster.buildCode,cluster.variants,cluster.routedInstances,
            cluster.selectionCandidates,cluster.routeOnlyPublications,
            cluster.clasBuilt,cluster.clasReused,cluster.clasDuplicate,cluster.generationReusePublications);
        DiagnosticLine(line);
        for(auto& timings:samples)timings.clear();
        for(auto& timings:passSamples)timings.clear();
        start=now;
        submitted=wanted=skyFrames=sceneFrames=0;
        peakCameraTiles=peakCameraInstances=0;
        forestFrames=forestRayFrames=forestClasFrames=forestNvapiFrames=0;
        forestPagesMin=forestPagesMax=forestClusters=forestTriangles=forestBytes=0;
        forestDrawSamples=forestDrawPeak=0;
        forestRoutesVerified=forestRoutesFailed=0;
        forestRequestFailed=false;
        peakWorktops=0;
        vramPeak=budgetMin=0;
    }
};

const char* CutFailure(const CutDiagnosticSample& sample){
    if(sample.flags&32u)return "historique_sature";
    if(sample.flags&64u)return "cache_non_pret";
    if(sample.flags&128u)return "publication_incoherente";
    if(sample.flags&1u)return "tampon_triangles";
    if(sample.flags&2u)return "bloc_source_invalide";
    if(sample.flags&4u)return "sections_laser";
    if(sample.flags&8u)return "fragments_paroi";
    if(sample.flags&16u)return "croisements_paroi";
    switch(sample.cacheError){
        case 1u:return "allocateur_invalide";
        case 2u:return "plage_contigue_indisponible";
        case 3u:return "compte_triangles_incoherent";
        case 4u:return "recyclage_plage";
        default:return "inconnu";
    }
}

struct CutSessionTrace {
    struct Tool {
        unsigned accepted{},missed{},rejected{},consecutive{};
        uint32_t lastFailure{};
        CutDiagnosticSample last{};
    };
    std::array<Tool,2> tools{};
    ULONGLONG window{};
    static const char* Name(bool laser){return laser?"laser":"projectile";}

    void Collect(Graphics& graphics,bool flush=false){
        std::array<CutDiagnosticSample,6> batch{};
        const size_t count=graphics.ReadCutDiagnostics(batch);
        for(size_t i=0;i<count;++i){
            const auto& sample=batch[i];
            auto& tool=tools[sample.laser?1u:0u];
            tool.last=sample;
            if(sample.status==2u){
                ++tool.accepted;
                tool.consecutive=tool.lastFailure=0;
                continue;
            }
            if(sample.flags==0u&&sample.cacheError==0u&&sample.removed==0u){
                ++tool.missed;
                continue;
            }
            ++tool.rejected;
            ++tool.consecutive;
            const uint32_t signature=(sample.cacheError<<16u)|sample.flags|0x80000000u;
            if(signature==tool.lastFailure)continue;
            tool.lastFailure=signature;
            char line[384];
            std::snprintf(line,sizeof(line),
                "decoupe_rejet=%s outil=%s image=%llu version=%u drapeaux=0x%x cache=%u "
                "triangles=%u surfaces_retirees=%u blocs=%u "
                "allocation_demandee=%u cache_capacite=%u cache_libre=%u cache_plage_max=%u\r\n",
                CutFailure(sample),Name(sample.laser),static_cast<unsigned long long>(sample.frame),
                sample.generation,sample.flags,sample.cacheError,sample.triangles,sample.removed,sample.blocks,
                sample.needed,sample.poolCapacity,sample.poolFree,sample.largestRange);
            DiagnosticLine(line);
        }
        const auto now=GetTickCount64();
        if(!flush&&now-window<2000)return;
        window=now;
        for(size_t i=0;i<tools.size();++i){
            auto& tool=tools[i];
            if(!(tool.accepted||tool.missed||tool.rejected))continue;
            char line[320];
            std::snprintf(line,sizeof(line),
                "decoupes=%s image=%llu version=%u validees=%u sans_matiere=%u rejetees=%u "
                "rejets_depuis_derniere_validation=%u\r\n",
                Name(i==1u),static_cast<unsigned long long>(tool.last.frame),tool.last.generation,
                tool.accepted,tool.missed,tool.rejected,tool.consecutive);
            DiagnosticLine(line);
            tool.accepted=tool.missed=tool.rejected=0;
        }
    }
};

struct DlssLoop {
    enum class Phase {Native,Active,Off,Capture};
    Phase phase{Phase::Native};
    int64_t started{};
    bool activeFrame{};

    bool CaptureReady()const{return phase==Phase::Capture;}

    void Update(Graphics& graphics,bool submitted,const DlssDiagnosticState& state){
        if(CaptureReady())return;
        const auto now=QpcCounter();
        if(!started){
            if(submitted)started=now;
            return;
        }

        const double elapsed=QpcSeconds(now-started);
        switch(phase){
        case Phase::Native:
            if(elapsed<5.0)return;
            if(!graphics.SetDlssScale(.5f)){
                DiagnosticLine("dlss_loop=activation_indisponible\r\n");
                phase=Phase::Capture;
                return;
            }
            DiagnosticLine("dlss_loop=dlss_actif\r\n");
            phase=Phase::Active;
            started=QpcCounter();
            return;
        case Phase::Active:
            if(state.requestedScale>0.f){
                activeFrame|=submitted&&state.reconstructed;
                if(elapsed<5.0)return;
            }else{
                activeFrame=false;
                DiagnosticLine("dlss_loop=evaluation_interrompue\r\n");
            }
            graphics.SetDlssScale(0.f);
            DiagnosticLine("dlss_loop=natif_apres_off\r\n");
            phase=Phase::Off;
            started=now;
            return;
        case Phase::Off:
            if(elapsed>=4.0)phase=Phase::Capture;
            return;
        case Phase::Capture:
            return;
        }
    }
};

AtmosphereSettings DefaultAtmosphere(bool logo){
    AtmosphereSettings atmosphere{};
    if(logo){
        atmosphere.center=SpectacleCenter;
        atmosphere.radius=SpectacleRadius;
        atmosphere.color={.32f,.55f,.25f};
        atmosphere.density=0.00652333334f;
        atmosphere.emissionReferencePower=16966.7263f;
        atmosphere.membrane=true;
    }
    return atmosphere;
}

AtmosphereSettings CityAtmosphere(){
    auto profile=DefaultAtmosphere(true);
    profile.center=SpectacleCenters[1];profile.color={.21f,.45f,.76f};
    profile.film.tint={.55f,1.f,1.65f};
    return profile;
}

// BETA uses a local, metric BASALT reach; legacy sessions retain their reach.
constexpr float BetaBasaltReachMeters=5.f;

void TrackRightTool(XRFrame& frame,const VrInputActions& actions,bool liveInput,bool betaMode){
    if(frame.rightTool==RightHandTool::Empty)return;
    constexpr uint32_t right=1u;
    const auto& grip=frame.input.PoseState(actions.handPose,right);
    if(!grip.tracked)return;

    // The equipped model is authored around its optic exit. Project that
    // exit onto the controller's aim axis so the model, laser and shot agree.
    const bool basalt=frame.rightTool==RightHandTool::Basalt;
    const float units=frame.input.sceneUnitsPerMeter;
    const auto opticFromGrip=Scale({0.f,.052f,basalt?.182f:.230f},units);
    const auto& aim=frame.input.PoseState(actions.aimPose,right);
    auto gripAligned=aim.tracked?aim.pose:
        FromMatrix(XMMatrixRotationX(XM_PIDIV2)*Matrix(grip.pose));
    gripAligned.p=grip.pose.p;
    // Project the barrel in grip space. At planetary coordinates subtracting
    // two rounded world poses can lose the whole length of the tool.
    if(!basalt&&EarthFreeRoam()){
        const auto world=[](const PoseActionState& s){
            const auto p=s.pose.p;const auto lo=s.positionLow;
            return WorldPoint{p.x,p.y,p.z}+WorldPoint{lo.x,lo.y,lo.z};
        };
        const auto base=world(grip);
        auto offset=TransformDirection(opticFromGrip,Matrix(gripAligned));
        if(aim.tracked){
            const auto diff=RelativeTo(world(aim),base);
            const XMFLOAT3 localAim{diff.x,diff.y,diff.z};
            const auto axis=Unit(TransformDirection({0.f,0.f,1.f},Matrix(aim.pose)));
            offset=Add(localAim,Scale(axis,std::max(0.f,Dot(Sub(offset,localAim),axis))));
        }
        const auto exit=SplitPosition(base+WorldPoint{offset.x,offset.y,offset.z});
        frame.toolExit=Pose{{exit.high.x,exit.high.y,exit.high.z},gripAligned.q};
        frame.toolExitLow=exit.low;
        if(liveInput&&aim.tracked){
            auto& shot=frame.shotHands[right];
            shot.aim=aim;shot.aim.pose=*frame.toolExit;shot.aim.positionLow=exit.low;
            shot.fired=!frame.input.Pressed(actions.equipRightTool,right)&&frame.input.Pressed(actions.secondary,right);
        }
        return;
    }
    const auto restExit=Transform(opticFromGrip,gripAligned);
    if(!aim.tracked){
        frame.toolExit=Pose{restExit,gripAligned.q};
        return;
    }
    const auto forward=Unit(Sub(Transform({0.f,0.f,1.f},aim.pose),aim.pose.p));
    const auto reach=std::max(0.f,Dot(Sub(restExit,aim.pose.p),forward));
    const auto exit=Add(aim.pose.p,Scale(forward,reach));
    frame.toolExit=Pose{exit,aim.pose.q};
    if(!liveInput)return;
    const bool switching=frame.input.Pressed(actions.equipRightTool,right);
    if(basalt){
        const auto owner=frame.input.insideSphere;
        const float maxReach=(betaMode?BetaBasaltReachMeters:LaserReach)*units;
        const float legacyLength=frame.input.solarTime<0.&&owner<SpectacleSphereCount?
            LaserReachToMembrane(exit,forward,SolarSceneCenter(owner,frame.input.solarTime),
                SolarSceneRadius(owner,frame.input.solarTime)):
            maxReach;
        const float length=betaMode?std::min(maxReach,legacyLength):legacyLength;
        if(length>0.f){
            frame.basaltRay=LaserRay{exit,Add(exit,Scale(forward,length))};
            frame.laserHeld=!switching&&frame.input.Down(actions.secondary,right);
        }
        return;
    }
    auto& shot=frame.shotHands[right];
    shot.aim=aim;
    shot.aim.pose=*frame.toolExit;
    shot.fired=!switching&&frame.input.Pressed(actions.secondary,right);
}

struct BasaltStroke {
    struct Stamp { LaserRay ray; double time{}; };
    static constexpr double AfterimageSeconds=.12;
    std::array<Stamp,LaserAfterimageCount> stamps{};
    std::optional<LaserRay> previous;
    uint32_t next{},count{};
    XrTime lastDisplay{};
    uint64_t trackingRevision{};

    static XMMATRIX ReferenceToCosmos(const FrameInput& input){
        return input.solarTime>=0.&&input.insideSphere<SolarBodyCount?
            SolarBodyToCosmos(input.insideSphere,SolarBody(input.insideSphere,input.solarTime)):
            XMMatrixIdentity();
    }
    static LaserRay TransformRay(const LaserRay& ray,FXMMATRIX transform){
        return {TransformPoint(ray.origin,transform),TransformPoint(ray.end,transform)};
    }

    void Prepare(XRFrame& frame,bool betaMode){
        if(frame.soilProjectorMode!=SoilProjectorMode::None){
            previous.reset();next=count=0;
            return;
        }
        if(frame.input.trackingRevision!=trackingRevision){
            previous.reset();
            next=count=0;
            trackingRevision=frame.input.trackingRevision;
        }
        if(!count&&!frame.laserHeld){previous.reset();return;}
        const auto referenceToCosmos=ReferenceToCosmos(frame.input);
        for(uint32_t i=0;i<count;++i){
            const auto& stamp=stamps[i];
            const auto age=frame.input.time-stamp.time;
            if(age<0.0||age>=AfterimageSeconds)continue;
            const float fade=1.f-float(age/AfterimageSeconds);
            frame.laserAfterimages[frame.laserAfterimageCount++]={TransformRay(stamp.ray,referenceToCosmos),fade*fade};
        }
        if(!frame.laserHeld||!frame.basaltRay){
            previous.reset();
            return;
        }
        if(frame.displayTime-lastDisplay>2*frame.displayPeriod)previous.reset();
        if(!previous){
            frame.laserCut=true;
            return;
        }
        frame.previousLaserRay=TransformRay(*previous,referenceToCosmos);
        const auto now=TransformRay(*frame.basaltRay,XMMatrixInverse(nullptr,referenceToCosmos));
        const auto originDelta=Sub(now.origin,previous->origin);
        // Compare motion at a fixed distance. A change in shell-exit distance
        // or an extended interior reach is independent of wrist motion.
        const auto aimDelta=Sub(Unit(Sub(now.end,now.origin)),Unit(Sub(previous->end,previous->origin)));
        const auto endDelta=Add(originDelta,Scale(aimDelta,(betaMode?BetaBasaltReachMeters:LaserReach)*frame.input.sceneUnitsPerMeter));
        const auto sceneDelta=Add(Scale(originDelta,.67f),Scale(endDelta,.33f));
        // Keep accumulating movement below the kerf scale while the aim holds.
        frame.laserCut=std::max(Length(originDelta),Length(sceneDelta))>=
                       .004f*frame.input.sceneUnitsPerMeter;
    }
    void EndGpuSweep(){previous.reset();}
    void Submitted(const XRFrame& frame){
        if(!frame.submitted||!frame.laserHeld||!frame.basaltRay)return;
        trackingRevision=frame.input.trackingRevision;
        lastDisplay=frame.displayTime;
        // Store the sweep and its afterimages with the rig when the planet
        // carries it, so the orbit alone cannot register as a new cut.
        const auto local=TransformRay(*frame.basaltRay,XMMatrixInverse(nullptr,ReferenceToCosmos(frame.input)));
        if(frame.laserCut)previous=local;
        stamps[next]={local,frame.input.time};
        next=(next+1u)%LaserAfterimageCount;
        count=std::min(count+1u,LaserAfterimageCount);
    }
};

void AppendSpectacleLights(RenderScene& render,const FrameInput& input,double time,bool paired){
    render.lights.push_back(SpectacleLight(0u,input.head.p,time));
    if(paired)render.lights.push_back(SpectacleLight(1u,input.head.p,time));
    render.lightCount=uint32_t(render.lights.size());
}

RenderContributions WorldContributions(WorldRegistry& world,bool logo,bool paired=false){
    auto result=world.Contributions();
    if(logo)result.appendContext=paired?+[](void*,RenderScene& scene,const FrameInput& input,double time){
        AppendSpectacleLights(scene,input,time,true);
    }:+[](void*,RenderScene& scene,const FrameInput& input,double time){
        AppendSpectacleLights(scene,input,time,false);
    };
    return result;
}

// Free-play MG2 review: reuse already collected counters and asynchronous
// timestamp results. No forced camera, no new readback, no GPU/CPU wait.
// GPU records carry the original XR frame ID, never the frame polling them.
struct Mg2ReviewTrace {
    std::string batch;
    ULONGLONG start{},lastFlush{};
    uint64_t submitted{},attempts{};
    void Flush(){
        if(batch.empty())return;
        DiagnosticLine(batch.c_str());batch.clear();
    }
    void CollectGpu(Graphics& graphics){
        std::array<SphereGpuTimings,12> samples{};
        const auto count=graphics.ReadSphereGpuTimings(samples);
        for(size_t i=0;i<count;++i){
            const auto& s=samples[i];
            char line[2048];
            std::snprintf(line,sizeof(line),
                "mg2_review_gpu frame=%llu direct_ms=%.3f compute_ms=%.3f direct_span_ms=%.3f compute_span_ms=%.3f gpu_span_ms=%.3f image_span_ms=%.3f overlap_ms=%.3f "
                "tlas_build_ms=%.3f tlas_update_ms=%.3f dynamic_blas_ms=%.3f depth_ms=%.3f depth_seed_ms=%.3f depth_remaining_ms=%.3f raster_cull_ms=%.3f raster_total_ms=%.3f "
                "solar_ms=%.3f shadow_maps_ms=%.3f visibility_compute_ms=%.3f opaque_ms=%.3f resident_opaque_ms=%.3f opaque_tail_ms=%.3f transparent_ms=%.3f reflection_post_ms=%.3f reflection_composite_ms=%.3f membrane_ms=%.3f resolve_ms=%.3f present_ms=%.3f\r\n",
                static_cast<unsigned long long>(s.frame),s.directMs,s.computeMs,s.directSpanMs,s.computeSpanMs,
                s.gpuFrameSpanMs,s.gpuImageSpanMs,s.directComputeOverlapMs,
                s.PassMs(DirectGpuPass::TlasBuild),s.PassMs(DirectGpuPass::TlasUpdate),s.PassMs(DirectGpuPass::DynamicBlas),
                s.PassMs(DirectGpuPass::CpuDepth),s.PassMs(DirectGpuPass::DepthOccluders),s.PassMs(DirectGpuPass::DepthRemaining),
                s.PassMs(DirectGpuPass::RasterCull),s.PassMs(DirectGpuPass::RasterTotal),s.PassMs(DirectGpuPass::SolarVisibility),
                s.PassMs(DirectGpuPass::ReviewShadows),s.PassMs(DirectGpuPass::ReviewVisibility),
                s.PassMs(DirectGpuPass::Opaque),s.PassMs(DirectGpuPass::OpaqueResident),s.PassMs(DirectGpuPass::OpaqueTail),
                s.PassMs(DirectGpuPass::Transparent),s.PassMs(DirectGpuPass::ReflectionPost),s.PassMs(DirectGpuPass::ReflectionComposite),
                s.PassMs(DirectGpuPass::Membrane),s.PassMs(DirectGpuPass::ResolveColor),s.PassMs(DirectGpuPass::Present));
            batch+=line;
        }
    }
    void Record(Graphics& graphics,const XRFrame& frame,const DlssDiagnosticCapture::Sample& cpu,
                float requestedPixels,unsigned bootstrap){
        const auto now=GetTickCount64();
        if(!start){start=now;lastFlush=now;batch.reserve(128u*1024u);}
        ++attempts;
        submitted+=frame.submitted;
        const auto c=graphics.GetMg2ClusterStatus();
        const auto s=graphics.GetRenderingState();
        const auto m=graphics.GetMetrics();
        const auto& p=frame.input.head.p;
        const bool fresh=frame.submitted&&c.traceRenderFrame==frame.input.frameId;
        char line[4096];
        std::snprintf(line,sizeof(line),
            "mg2_review_frame frame=%llu elapsed_ms=%llu submitted=%u wanted=%u prepared=%u failure=%u fresh=%u bootstrap_completed=%u head_scene=%.5f,%.5f,%.5f "
            "fps_hud=%.3f wait_ms=%.3f begin_ms=%.3f prepare_ms=%.3f acquire_ms=%.3f render_ms=%.3f end_ms=%.3f options_ms=%.3f "
             "requested_px_next=%.2f publications=%u backend=%s "
             "scene_instances=%u camera_tiles=%u camera_instances=%u resident_buckets=%u "
            "pages=%u clusters_unique_geometry=%u triangles_unique_geometry=%u geometry_bytes=%u published_blas=%u cluster_refs=%u variants=%u routed_instances=%u "
            "forest_draw_sample_frame=%llu forest_draw_clusters=%u selection_candidates=%u selection_eligible=%u selection_routed=%u registry_instances=%llu "
            "ray_slots_span=%u ptlas_capacity=%u ptlas_writes=%u ptlas_address_updates=%u dirty_partitions=%u lease_relocations=%u ray_work=%u ray_queries=%u "
            "mg2_pending=%u request_failed=%u last_failure=%s build_code=%d render_size=%ux%u output_size=%ux%u solar=%u reflections=%u dlss=%u aa=%u solar_history_reject=%u display_gap=%u "
            "resident_cpu_ms=%.3f forest_cpu_ms=%.3f ray_cpu_ms=%.3f graph_cpu_ms=%.3f publish_cpu_ms=%.3f request_cpu_ms=%.3f retire_cpu_ms=%.3f "
            "ray_compared=%u ray_dirty=%u shadow_dirty=%u shadow_slots=%u "
            "select_worker_ms=%.3f select_gpu_roundtrip_ms=%.3f pack_ms=%.3f build_ms=%.3f clas_ms=%.3f blas_ms=%.3f age_ms=%.3f "
            "requests=%llu unchanged=%u discarded=%u retries=%llu route_only=%u clas_built=%u clas_reused=%u cache_bytes=%llu source_resident_bytes=%llu "
            "vram_used=%llu dxgi_budget=%llu build_required=%llu build_available_hint=%llu\r\n",
            static_cast<unsigned long long>(frame.input.frameId),static_cast<unsigned long long>(now-start),
            unsigned(frame.submitted),unsigned(cpu.wanted),unsigned(cpu.prepared),unsigned(frame.presentationFailure),unsigned(fresh),bootstrap,
            p.x,p.y,p.z,m.fps,cpu.ms[DlssDiagnosticCapture::Wait],cpu.ms[DlssDiagnosticCapture::Begin],
            cpu.ms[DlssDiagnosticCapture::Prepare],cpu.ms[DlssDiagnosticCapture::Acquire],cpu.ms[DlssDiagnosticCapture::Render],
            cpu.ms[DlssDiagnosticCapture::End],cpu.ms[DlssDiagnosticCapture::Update],
             requestedPixels,c.publications,Mg2BackendName(c.lastPublished),
             c.traceSceneInstances,frame.cameraTiles,frame.cameraInstances,c.traceResidentBuckets,
            frame.forestPages,frame.forestClusters,frame.forestTriangles,frame.forestGeometryBytes,c.publishedBlas,c.publishedClusterRefs,c.variants,c.routedInstances,
            static_cast<unsigned long long>(frame.forestDrawSampleFrame),frame.forestDrawClusters,c.selectionCandidates,c.selectionEligible,c.selectionRouted,
            static_cast<unsigned long long>(c.registryInstances),s.dxrRaySlots,s.ptlasCapacity,s.ptlasWrites,s.ptlasAddressUpdates,
            c.tracePtlasDirtyPartitions,c.tracePtlasLeaseRelocations,unsigned(s.dxrTlasWork),unsigned(s.dxrQueries),
            unsigned(s.dxrForestBuildPending),unsigned(frame.forestRequestFailed),c.lastFailure,c.buildCode,s.width,s.height,s.outputWidth,s.outputHeight,
            unsigned(s.applied.solarVisibility),unsigned(s.applied.reflections),unsigned(s.dlss),unsigned(s.applied.antialiasing),s.solarHistoryRejectMask,unsigned(s.solarDisplayGap),
            c.traceResidentMs,c.traceForestMs,c.traceRayMs,c.traceGraphMs,c.traceForestPublishMs,c.traceForestRequestMs,c.traceForestRetireMs,
            c.traceForestRayCompared,c.traceForestRayDirty,c.traceForestShadowDirty,c.traceShadowSlots,
            c.selectWorkerMs,c.gpuSelectWorkerMs,c.packWorkerMs,c.buildWorkerMs,c.clasMs,c.blasMs,c.generationAgeMs,
            static_cast<unsigned long long>(c.scheduleRequests),c.unchangedSelections,c.discardedSelections,
            static_cast<unsigned long long>(c.scheduleRetries),c.routeOnlyPublications,c.clasBuilt,c.clasReused,
            static_cast<unsigned long long>(c.accelerationCacheBytes),static_cast<unsigned long long>(c.immutableGeometryBytes),
            static_cast<unsigned long long>(m.vramUsed),static_cast<unsigned long long>(m.vramBudget),
            static_cast<unsigned long long>(c.buildRequiredBytes),static_cast<unsigned long long>(c.buildAvailableBytes));
        batch+=line;
        CollectGpu(graphics);
        if(now-lastFlush>=1000u||batch.size()>=128u*1024u){Flush();lastFlush=now;}
    }
    void Finish(Graphics& graphics){
        CollectGpu(graphics);Flush();
        char line[256];
        std::snprintf(line,sizeof(line),"mg2_review_end attempts=%llu submitted=%llu\r\n",
            static_cast<unsigned long long>(attempts),static_cast<unsigned long long>(submitted));
        DiagnosticLine(line);
    }
};

class LiveCapture {
    std::filesystem::path directory_;
    std::future<bool> saving_;
    uint32_t queued_{},sequence_{};
    bool armed_{};
public:
    LiveCapture(const std::wstring& config,const std::wstring& diagnosticPath,bool tour=false){
        namespace fs=std::filesystem;
        if(!diagnosticPath.empty()){
            directory_=fs::path(diagnosticPath).parent_path();
            if(!tour)directory_/="live";
            return;
        }
        for(auto folder=fs::path(config).parent_path();!folder.empty()&&folder!=folder.root_path();
            folder=folder.parent_path()){
            std::error_code error;
            if(fs::exists(folder/".git",error)){
                directory_=folder/"diagnostics"/"live";
                return;
            }
        }
        directory_=fs::path(L"diagnostics")/"live";
    }
    void Queue(){queued_=std::min(queued_+1u,4u);}
    void Prepare(Graphics& graphics){
        if(!queued_||armed_||saving_.valid()||graphics.CapturePending())return;
        SYSTEMTIME utc{};
        GetSystemTime(&utc);
        wchar_t name[112]{};
        swprintf_s(name,L"OASIS_%04u%02u%02uT%02u%02u%02u_%03uZ_%lu_%u.png",
            unsigned(utc.wYear),unsigned(utc.wMonth),unsigned(utc.wDay),unsigned(utc.wHour),
            unsigned(utc.wMinute),unsigned(utc.wSecond),unsigned(utc.wMilliseconds),
            GetCurrentProcessId(),++sequence_);
        graphics.RequestCapture((directory_/name).wstring());
        if(!diagnosticLogPath.empty()){
            char line[256];std::snprintf(line,sizeof(line),"capture_live=request file=%ls\r\n",name);
            DiagnosticLine(line);
        }
        --queued_;
        armed_=true;
    }
    void Submitted(Graphics& graphics){
        if(!armed_||!graphics.CaptureDone())return;
        saving_=graphics.FinishCaptureAsync();
        if(saving_.valid())armed_=false;
    }
    void Finish(Graphics& graphics){
        // Shutdown only, after the ordinary WaitIdle. Preserve an in-flight save.
        Submitted(graphics);
        if(saving_.valid()){
            try{DiagnosticLine(saving_.get()?"capture_live=saved\r\n":"capture_live=echec_ecriture\r\n");}
            catch(...){DiagnosticLine("capture_live=echec_ecriture\r\n");}
        }else if(armed_||queued_)DiagnosticLine("capture_live=interrompue_avant_ecriture\r\n");
    }
    std::optional<bool> Poll(){
        if(!saving_.valid()||saving_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)
            return std::nullopt;
        try{return saving_.get();}
        catch(const std::exception&){return false;}
    }
};

class MembranePassages {
    struct Pulse {XMFLOAT3 normal{};double time{};uint32_t owner{};};
    std::array<Pulse,MembranePassagePulseCount> pulses_{};
    uint32_t next_{},count_{};
public:
    void Update(XRFrame& frame,bool diagnostic){
        const auto& input=frame.input;
        for(uint32_t i=0;i<input.crossingCount;++i){
            const auto& crossing=input.crossings[i];
            const auto center=SolarSceneCenter(crossing.sphere,crossing.solarTime);
            auto normal=Unit(Sub(crossing.position,center));
            if(crossing.solarTime>=0.)
                XMStoreFloat3(&normal,XMVector3Rotate(XMLoadFloat3(&normal),
                    SolarInverseRotation(crossing.sphere,crossing.solarTime)));
            pulses_[next_]={normal,input.time,crossing.sphere};
            next_=(next_+1u)%MembranePassagePulseCount;
            count_=std::min(count_+1u,MembranePassagePulseCount);
            if(diagnostic){
                char line[240];
                const float units=OasisSceneUnitsPerMeter;
                std::snprintf(line,sizeof(line),
                    "sphere_passage=%s sphere=%u image=%llu position_scene=%.6f,%.6f,%.6f facteur=%.3f temps_orbite_s=%.6f\r\n",
                    crossing.entering?"entree":"sortie",crossing.sphere,static_cast<unsigned long long>(input.frameId),
                    crossing.position.x,crossing.position.y,crossing.position.z,
                    double(crossing.entering?1.f/units:1.f),crossing.solarTime);
                DiagnosticLine(line);
            }
        }
        uint32_t used=0u;
        for(uint32_t i=0;i<count_;++i){
            const auto& pulse=pulses_[(next_+MembranePassagePulseCount-1u-i)%MembranePassagePulseCount];
            const double age=input.time-pulse.time;
            if(age<0.||age>=1.)continue;
            if(!used)frame.membranePassageSphere=pulse.owner;
            if(pulse.owner==frame.membranePassageSphere)
                frame.membranePassagePulses[used++]={pulse.normal.x,pulse.normal.y,pulse.normal.z,1.f+float(age)};
        }
    }
};

struct SphereContactSurface {
    XMFLOAT3 center;
    float radius;
    float Distance(XMFLOAT3 point)const{return Length(Sub(point,center))-radius;}
    XMFLOAT3 Project(XMFLOAT3 point)const{return Add(center,Scale(Unit(Sub(point,center)),radius));}
};

class MembraneHands {
    struct Pulse {XMFLOAT3 normal{};double time{};bool active{};};
    struct Hand {
        SurfaceContact contact;
        std::array<Pulse,2> pulses{};
        uint32_t next{};
    };
    std::array<Hand,HandCount> hands_{};
    uint64_t revision_{};
public:
    void Update(XRFrame& frame,const AtmosphereSettings& atmosphere,
                Feedback& feedback,XR& xr,bool enabled){
        if(frame.input.trackingRevision!=revision_){
            hands_={};
            revision_=frame.input.trackingRevision;
        }
        if(!atmosphere.membrane||atmosphere.radius<=0.f)return;
        const auto& input=frame.input;
        const float units=input.sceneUnitsPerMeter;
        const SphereContactSurface surface{{},atmosphere.radius/units};
        const auto toLocal=SolarInverseRotation(frame.membraneHandSphere,input.solarTime);
        const auto toWorld=XMQuaternionConjugate(toLocal);
        const auto scenePoint=[&](XMFLOAT3 local){
            XMStoreFloat3(&local,XMVector3Rotate(XMLoadFloat3(&local),toWorld));
            return Add(atmosphere.center,Scale(local,units));
        };
        for(uint32_t hand=0;hand<HandCount;++hand){
            auto& state=hands_[hand];
            const auto& glove=frame.glovePoses[hand];
            if(enabled&&glove){
                const auto palm=Transform({0.f,0.f,.045f*units},*glove);
                auto localPalm=Scale(Sub(palm,atmosphere.center),1.f/units);
                XMStoreFloat3(&localPalm,XMVector3Rotate(XMLoadFloat3(&localPalm),toLocal));
                const auto sample=state.contact.Update(localPalm,input.time,surface);
                if(sample.crossing){
                    const auto& crossing=*sample.crossing;
                    state.pulses[state.next]={Unit(crossing.position),input.time,true};
                    state.next=(state.next+1u)%uint32_t(state.pulses.size());
                    feedback.Emit(xr,input.head,{crossing.entering?FeedbackCue::SurfaceEnter:FeedbackCue::SurfaceExit,
                        hand,input.time,input.frameId,1.f,scenePoint(crossing.position)},units);
                }
                if(sample.stroke){
                    const auto& stroke=*sample.stroke;
                    const auto first=Unit(stroke.start),last=Unit(stroke.end);
                    frame.membraneStrokeStart[hand]={first.x,first.y,first.z,std::clamp(.085f/surface.radius,.021f,.12f)};
                    frame.membraneStrokeEnd[hand]={last.x,last.y,last.z,stroke.strength};
                    feedback.Emit(xr,input.head,{FeedbackCue::SurfaceSlide,hand,input.time,input.frameId,
                                                 stroke.strength,scenePoint(stroke.end)},units);
                }
            }else state.contact.Reset();
            for(uint32_t i=0;i<state.pulses.size();++i){
                auto& pulse=state.pulses[i];
                const auto age=input.time-pulse.time;
                if(!pulse.active||age<0.||age>=atmosphere.film.waveDuration){
                    pulse.active=false;
                    continue;
                }
                frame.membraneHandPulses[hand*2u+i]={pulse.normal.x,pulse.normal.y,pulse.normal.z,1.f+float(age)};
            }
        }
    }
};

// Flat 3 m aperture, using the very same metric contact and feedback as
// MembraneHands. The old film is optically thin; its physical interaction
// band remains +/- .26 m, with .025 m crossing hysteresis.
class OrganicMembraneHands {
    static constexpr float Radius=1.5f,WaveClock=.40f;
    struct DiskSurface {
        float Distance(XMFLOAT3 p)const{return p.z;}
        XMFLOAT3 Project(XMFLOAT3 p)const{return {p.x,p.y,0.f};}
    };
    struct Pulse {XMFLOAT3 center{};double time{};bool active{};};
    struct Hand {SurfaceContact contact;std::array<Pulse,2> pulses{};uint32_t next{};};
    std::array<Hand,HandCount> hands_{};
    uint64_t revision_{};
public:
    void Update(XRFrame& frame,float rippleDuration,Feedback& feedback,XR& xr,bool enabled){
        const auto& input=frame.input;
        if(input.trackingRevision!=revision_){hands_={};revision_=input.trackingRevision;}
        if(input.organicTubeMode!=1u||!enabled){hands_={};return;}
        const auto inverse=XMMatrixRotationY(-input.organicPortalYaw);
        const auto rotation=XMMatrixRotationY(input.organicPortalYaw);
        const auto toWorld=[&](XMFLOAT3 p){return Add(input.organicPortalCenter,TransformDirection(p,rotation));};
        const auto onDisk=[](XMFLOAT3 p){return p.x*p.x+p.y*p.y<=Radius*Radius;};
        const DiskSurface surface{};
        const SurfaceContactTuning tuning{};
        for(uint32_t hand=0;hand<HandCount;++hand){
            auto& state=hands_[hand];
            const auto& glove=frame.glovePoses[hand];
            if(glove){
                const auto palm=Transform({0.f,0.f,.045f},*glove);
                const auto point=TransformDirection(Sub(palm,input.organicPortalCenter),inverse);
                // A motion around the rim must not count as crossing the film.
                if(std::hypot(point.x,point.y)<=Radius+tuning.band&&std::abs(point.z)<=1.f){
                    const auto sample=state.contact.Update(point,input.time,surface,tuning);
                    if(sample.crossing&&onDisk(sample.crossing->position)){
                        const auto& crossing=*sample.crossing;
                        state.pulses[state.next]={Scale(crossing.position,1.f/Radius),input.time,true};
                        state.next=(state.next+1u)%uint32_t(state.pulses.size());
                        feedback.Emit(xr,input.head,{crossing.entering?FeedbackCue::SurfaceEnter:FeedbackCue::SurfaceExit,
                            hand,input.time,input.frameId,1.f,toWorld(crossing.position)},1.f);
                    }
                    if(sample.stroke&&onDisk(sample.stroke->start)&&onDisk(sample.stroke->end)){
                        const auto& stroke=*sample.stroke;
                        const auto first=Scale(stroke.start,1.f/Radius),last=Scale(stroke.end,1.f/Radius);
                        frame.organicStrokeStart[hand]={first.x,first.y,0.f,std::clamp(.085f/Radius,.021f,.12f)};
                        frame.organicStrokeEnd[hand]={last.x,last.y,0.f,stroke.strength};
                        feedback.Emit(xr,input.head,{FeedbackCue::SurfaceSlide,hand,input.time,input.frameId,
                                                     stroke.strength,toWorld(stroke.end)},1.f);
                    }
                }else state.contact.Reset();
            }else state.contact.Reset();
            for(uint32_t i=0;i<state.pulses.size();++i){
                auto& pulse=state.pulses[i];
                // Slow the complete original ripple envelope, not just its
                // leading crest. Factory 1.05 s becomes 2.625 real seconds.
                const double age=(input.time-pulse.time)*WaveClock;
                if(!pulse.active||age<0.||age>=rippleDuration){pulse.active=false;continue;}
                frame.organicHandPulses[hand*2u+i]={pulse.center.x,pulse.center.y,0.f,1.f+float(age)};
            }
        }
    }
};

// PRISM: readbacks are joined by the producing frame, never arrival block.
struct PrismBenchmark {
    bool lod{};
    std::array<uint64_t,LodBlocks*LodSegments> lodSubmitted{};
    unsigned Blocks()const noexcept{return lod?LodBlocks:PrismBlocks;}
    int Block(double elapsed)const noexcept{return lod?LodBlock(elapsed):PrismBlock(elapsed);}
    double Duration()const noexcept{return lod?LodDuration:PrismDuration;}
    // Legacy v2 profiles still implemented: 2=reflection_dxr_off,
    // 3=local_shading_off, 4=material_detail_off; retain for future audits.
    static constexpr std::array<uint32_t,4> Profiles{0u,1u,5u,6u};
    static constexpr std::array<const char*,4> Names{"full","solar_off","minimal_pixel","depth_only"};
    // Tree=1, logo=2, land/remainder=4. Camera-only ablation.
    static constexpr std::array<uint32_t,6> Masks{6u,5u,3u,1u,2u,4u};
    static constexpr std::array<const char*,6> MaskNames{"notree","nologo","noland","onlytree","onlylogo","onlyland"};
    static_assert(PrismBlocks==Profiles.size()*Masks.size());
    RenderingOptions baseline{};
    std::array<uint64_t,PrismBlocks> submitted{};
    int appliedBlock{-2},lastSubmitBlock{-2};
    int64_t lastSubmit{};
    void Start(Graphics& graphics){
        baseline=graphics.GetRenderingOptions();
        if(lod){
            char line[384];
            std::snprintf(line,sizeof(line),
                "lod_version=5 extents=%u blocks=%u segments=%u segment_s=%.0f walk_max_s=%.0f walk_kmh=%.0f jump_windows=0 fixed_altitude=0 scene=all sun_time=live profile=live controllers=live observer=passive journal=ram\r\n",
                LodExtents,LodBlocks,LodSegments,LodSegmentSeconds,LodDuration,SessionWalkKmh);
            DiagnosticLine(line);
            return;
        }
        baseline.antialiasing=SceneAntialiasing::Native;
        baseline.peripheral=PeripheralShading::Auto;
        baseline.reflections=SceneReflections::Full;
        baseline.solarVisibility=SceneSolarVisibility::Adaptive;
        graphics.SetDlssScale(0.f);
        graphics.EnableDepthDiagnostics();
        DiagnosticLine("prism_version=3 walk_center_offset_m=16 warmup_s=6 blocks=24 block_s=3 walk_kmh=5 yaw_deg=0 pitch_deg=0 sun_time=8 dlss=off msaa=1 journal=ram gpu_join=frame_id scene_masks=camera_only ray_scene=unchanged land=non_tree_non_logo depth_only=scene_color_draws_off resident_sample_period=72\r\n");
        Apply(graphics,-1);
    }
    void Apply(Graphics& graphics,int block){
        if(block==appliedBlock||block>=int(Blocks()))return;
        appliedBlock=block;
        if(lod){
            if(block>=0)DiagnosticLine("lod_block=1 scene=all mask=0 observer=passive\r\n");
            return;
        }
        const unsigned b=unsigned(std::max(0,block)),profileIndex=b%Profiles.size(),maskIndex=b/Profiles.size();
        const auto profile=Profiles[profileIndex];
        auto options=baseline;
        if(profile==1u)options.solarVisibility=SceneSolarVisibility::NoShadows;
        // v2: if(profile==2u)options.reflections=SceneReflections::Ambient;
        graphics.SetPrismProfile(profile);
        graphics.SetPrismSceneMask(block<0?0u:Masks[maskIndex]);
        if(!graphics.SetRenderingOptions(options))Fail("PRISM rendering options");
        char line[256];
        std::snprintf(line,sizeof(line),"prism_block=%d profile=%s speed_kmh=5 target=forward scene=%s mask=%u\r\n",
            block+1,Names[profileIndex],block<0?"all":MaskNames[maskIndex],block<0?0u:Masks[maskIndex]);
        DiagnosticLine(line);
    }
    void Collect(Graphics& graphics){
        std::array<SphereGpuTimings,12> gpu{};
        const auto ng=graphics.ReadSphereGpuTimings(gpu);
        char line[1280];
        for(size_t i=0;i<ng;++i){
            const auto& s=gpu[i];
            std::snprintf(line,sizeof(line),"prism_gpu=%llu direct_ms=%.4f compute_ms=%.4f direct_span_ms=%.4f compute_span_ms=%.4f opaque_ms=%.4f resident_ms=%.4f tail_ms=%.4f transparent_ms=%.4f depth_ms=%.4f seed_ms=%.4f remaining_ms=%.4f tlas_build_ms=%.4f tlas_update_ms=%.4f reflection_post_ms=%.4f present_ms=%.4f solar_visibility_ms=%.4f raster_cull_ms=%.4f raster_direct_total_ms=%.4f gpu_frame_span_ms=%.4f gpu_image_span_ms=%.4f direct_compute_overlap_ms=%.4f dynamic_blas_ms=%.4f\r\n",
                static_cast<unsigned long long>(s.frame),s.directMs,s.computeMs,s.directSpanMs,s.computeSpanMs,
                s.PassMs(DirectGpuPass::Opaque),s.PassMs(DirectGpuPass::OpaqueResident),s.PassMs(DirectGpuPass::OpaqueTail),
                s.PassMs(DirectGpuPass::Transparent),s.PassMs(DirectGpuPass::CpuDepth),s.PassMs(DirectGpuPass::DepthOccluders),
                s.PassMs(DirectGpuPass::DepthRemaining),s.PassMs(DirectGpuPass::TlasBuild),s.PassMs(DirectGpuPass::TlasUpdate),
                s.PassMs(DirectGpuPass::ReflectionPost),s.PassMs(DirectGpuPass::Present),s.PassMs(DirectGpuPass::SolarVisibility),
                s.PassMs(DirectGpuPass::RasterCull),s.PassMs(DirectGpuPass::RasterTotal),
                s.gpuFrameSpanMs,s.gpuImageSpanMs,s.directComputeOverlapMs,s.PassMs(DirectGpuPass::DynamicBlas));
            DiagnosticLine(line);
        }
        std::array<OpticalDiagnosticSample,6> optical{};
        const auto no=graphics.ReadOpticalDiagnostics(optical);
        for(size_t i=0;i<no;++i){
            const auto& s=optical[i];
            std::snprintf(line,sizeof(line),"prism_optical=%llu sample_1_per_256=1 solar_requests=%llu solar_rays=%llu reflection_requests=%llu reflection_rays=%llu solar_shared=%llu solar_bypass=%llu solar_nonopaque_candidates=%llu reflection_nonopaque_candidates=%llu solar_prepass_rays=%llu solar_screen_shared=%llu solar_screen_rejected=%llu solar_stereo_reused=%llu solar_resolved_reads=%llu solar_resolve_rays=%llu solar_pixel_fallback=%llu solar_temporal_attempts=%llu solar_temporal_hits=%llu solar_temporal_misses=%llu solar_receivers_admitted=%llu solar_material_rejected=%llu solar_light_rejected=%llu\r\n",
                static_cast<unsigned long long>(s.frame),static_cast<unsigned long long>(s.counts[0]),
                static_cast<unsigned long long>(s.counts[2]),static_cast<unsigned long long>(s.counts[4]),
                static_cast<unsigned long long>(s.counts[5]),static_cast<unsigned long long>(s.counts[18]),
                static_cast<unsigned long long>(s.counts[20]),static_cast<unsigned long long>(s.counts[23]),
                static_cast<unsigned long long>(s.counts[24]),static_cast<unsigned long long>(s.counts[25]),
                static_cast<unsigned long long>(s.counts[26]),static_cast<unsigned long long>(s.counts[27]),
                static_cast<unsigned long long>(s.counts[28]),
                static_cast<unsigned long long>(s.counts[29]),static_cast<unsigned long long>(s.counts[30]),
                static_cast<unsigned long long>(s.counts[31]),static_cast<unsigned long long>(s.counts[32]),
                static_cast<unsigned long long>(s.counts[33]),static_cast<unsigned long long>(s.counts[34]),
                static_cast<unsigned long long>(s.counts[35]),static_cast<unsigned long long>(s.counts[36]),
                static_cast<unsigned long long>(s.counts[37]));
            DiagnosticLine(line);
        }
        std::array<DepthDiagnosticSample,6> depth{};
        const auto nd=graphics.ReadDepthDiagnostics(depth);
        for(size_t i=0;i<nd;++i){
            const auto& s=depth[i];
            std::snprintf(line,sizeof(line),"prism_depth=%llu candidates=%llu submitted=%llu native_meshlets=%llu mg2_meshlets=%llu rejected=%llu occluders=%llu occluded=%llu color_only=%llu raster_candidates=%llu raster_triangles=%llu raster_rejected_instances=%llu raster_rejected_meshlets=%llu depth_building_meshlets=%llu depth_forest_meshlets=%llu\r\n",
                static_cast<unsigned long long>(s.frame),static_cast<unsigned long long>(s.counts[0]),
                static_cast<unsigned long long>(s.counts[1]),static_cast<unsigned long long>(s.counts[2]),
                static_cast<unsigned long long>(s.counts[3]),static_cast<unsigned long long>(s.counts[4]),
                static_cast<unsigned long long>(s.counts[5]),static_cast<unsigned long long>(s.counts[6]),
                static_cast<unsigned long long>(s.counts[7]),static_cast<unsigned long long>(s.counts[8]),
                static_cast<unsigned long long>(s.counts[9]),static_cast<unsigned long long>(s.counts[10]),
                static_cast<unsigned long long>(s.counts[11]),static_cast<unsigned long long>(s.counts[12]),
                static_cast<unsigned long long>(s.counts[13]));
            DiagnosticLine(line);
        }
    }
    void Record(Graphics& graphics,const XRFrame& frame,const DlssDiagnosticCapture::Sample& timing,double elapsed){
        const int block=Block(elapsed);
        const auto now=QpcCounter();
        if(!lod)Collect(graphics);
        if(block<0||block>=int(Blocks()))return;
        const unsigned segment=lod?LodSegment(elapsed):0u;
        const int window=lod?block*int(LodSegments)+int(segment):block;
        if(lod&&frame.submitted&&lodSubmitted[size_t(window)]==0){
            char marker[192];std::snprintf(marker,sizeof(marker),"lod_segment block=%d segment=%u image=%llu elapsed_s=%.3f xyz=%.3f,%.3f,%.3f\r\n",block+1,segment+1,static_cast<unsigned long long>(frame.input.frameId),elapsed,frame.input.head.p.x,frame.input.head.p.y,frame.input.head.p.z);DiagnosticLine(marker);
        }
        double interval=-1.;
        if(frame.submitted){
            if(lastSubmit&&lastSubmitBlock==window)interval=1000.*QpcSeconds(now-lastSubmit);
            lastSubmit=now;lastSubmitBlock=window;++submitted[size_t(block)];
            if(lod)++lodSubmitted[size_t(window)];
        }
        const auto metrics=graphics.GetMetrics();
        const auto mg2=graphics.GetMg2ClusterStatus();
        const auto state=graphics.GetRenderingState();
        char line[1536];
        std::snprintf(line,sizeof(line),"prism_image=%llu block=%d elapsed_s=%.6f submitted=%u interval_ms=%.4f prep_ms=%.3f render_ms=%.3f head_x=%.6f head_y=%.6f head_z=%.6f width=%u height=%u views=%u dlss=%u solar=%u reflections=%u camera_tiles=%u camera_instances=%u mg2_pages=%u mg2_clusters=%u mg2_triangles=%u mg2_publications=%u mg2_age_ms=%.3f mg2_pending=%u mg2_failure=%u vram_mio=%llu budget_mio=%llu cpu_source_bytes=%llu cpu_raster_bytes=%llu gpu_accel_bytes=%llu omm_materials=%u omm_native_triangles=%u omm_clas_clusters=%u omm_clas_triangles=%u omm_array_bytes=%llu ptlas_active=%u ptlas_slots=%u ptlas_capacity=%u ptlas_writes=%u ptlas_address_updates=%u solar_prepass_active=%u solar_history_reject_mask=%u solar_display_gap=%u canopy_immutable_bytes=%llu canopy_geometry_upload_bytes=%llu canopy_geometry_uploads=%llu\r\n",
            static_cast<unsigned long long>(frame.input.frameId),block+1,elapsed,unsigned(frame.submitted),interval,
            timing.ms[DlssDiagnosticCapture::Prepare],timing.ms[DlssDiagnosticCapture::Render],
            frame.input.head.p.x,frame.input.head.p.y,frame.input.head.p.z,state.width,state.height,frame.viewCount,
            unsigned(state.dlss),unsigned(state.applied.solarVisibility),unsigned(state.applied.reflections),
            frame.cameraTiles,frame.cameraInstances,frame.forestPages,frame.forestClusters,frame.forestTriangles,
            mg2.publications,mg2.generationAgeMs,unsigned(state.dxrForestBuildPending),unsigned(frame.forestRequestFailed),
            static_cast<unsigned long long>(metrics.vramUsed>>20),static_cast<unsigned long long>(metrics.vramBudget>>20),
            static_cast<unsigned long long>(mg2.sourceGeometryBytes),static_cast<unsigned long long>(mg2.rasterCacheBytes),
            static_cast<unsigned long long>(mg2.accelerationCacheBytes),mg2.ommMaterials,mg2.ommNativeTriangles,
            mg2.ommClasClusters,mg2.ommClasTriangles,static_cast<unsigned long long>(mg2.ommArrayBytes),
            unsigned(state.frame==frame.input.frameId&&state.ptlasActive),
            state.frame==frame.input.frameId?state.dxrRaySlots:0u,
            state.frame==frame.input.frameId?state.ptlasCapacity:0u,
            state.frame==frame.input.frameId?state.ptlasWrites:0u,
            state.frame==frame.input.frameId?state.ptlasAddressUpdates:0u,
            unsigned(state.frame==frame.input.frameId&&state.solarPrepassActive),
            state.frame==frame.input.frameId?state.solarHistoryRejectMask:0xffffffffu,
            unsigned(state.frame==frame.input.frameId&&state.solarDisplayGap),
            static_cast<unsigned long long>(mg2.immutableGeometryBytes),
            static_cast<unsigned long long>(mg2.geometryUploadBytes),
            static_cast<unsigned long long>(mg2.immutableGeometryUploads));
        DiagnosticLine(line);
        if(lod&&frame.submitted&&mg2.traceRenderFrame==frame.input.frameId&&(lodSubmitted[size_t(window)]==1u||lodSubmitted[size_t(window)]%72u==0u)){
            std::snprintf(line,sizeof(line),"lod_mg2=%llu registry=%llu visited=%llu pruned=%llu readback_bytes=%llu compact_bytes=%llu unique=%llu\r\n",static_cast<unsigned long long>(frame.input.frameId),static_cast<unsigned long long>(mg2.registryInstances),static_cast<unsigned long long>(mg2.gpuSelectVisitedNodes),static_cast<unsigned long long>(mg2.gpuSelectPrunedNodes),static_cast<unsigned long long>(mg2.gpuSelectReadbackBytes),static_cast<unsigned long long>(mg2.gpuSelectCompactBytes),static_cast<unsigned long long>(mg2.gpuSelectUniqueCuts));DiagnosticLine(line);
        }
        if(frame.submitted&&mg2.traceRenderFrame==frame.input.frameId){
            std::snprintf(line,sizeof(line),"prism_work=%llu resident_runs=%u resident_run_capacity=%u resident_instances=%u transparent_draws=%u resident_cpu_ms=%.4f mg2_cpu_ms=%.4f ray_cpu_ms=%.4f graph_cpu_ms=%.4f mg2_select_ms=%.4f mg2_pack_ms=%.4f mg2_routed=%u mg2_eligible=%u mg2_raster_meshlets=%u mg2_select_candidates=%u mg2_ray_dirty=%u mg2_ray_compared=%u ray_slots=%u probe_dispatches=%u output_width=%u output_height=%u canopy_ptlas_partitions_dirty=%u canopy_ptlas_lease_relocations=%u\r\n",
                static_cast<unsigned long long>(frame.input.frameId),frame.prismResidentRuns,frame.prismResidentRunCapacity,
                frame.prismResidentInstances,frame.prismTransparentDraws,mg2.traceResidentMs,mg2.traceForestMs,
                mg2.traceRayMs,mg2.traceGraphMs,mg2.selectWorkerMs,mg2.packWorkerMs,mg2.selectionRouted,mg2.selectionEligible,
                mg2.rasterMeshlets,mg2.selectionCandidates,mg2.traceForestRayDirty,mg2.traceForestRayCompared,
                state.dxrRaySlots,state.dxrProbeDispatches,state.outputWidth,state.outputHeight,
                mg2.tracePtlasDirtyPartitions,mg2.tracePtlasLeaseRelocations);
            DiagnosticLine(line);
            // CPU-only accounting; existing asynchronous diagnostic writer.
            std::snprintf(line,sizeof(line),"prism_submission=%llu resident_buckets=%u ordered_buckets=%u resident_pso_sets=%u resident_indirect_calls=%u resident_compaction_dispatches=%u resident_cached_lists=%u resident_draw_groups=%u resident_order_boundaries=%u resident_cpu_rejected=%u resident_cache_hits=%u resident_cache_misses=%u resident_record_ms=%.4f\r\n",
                static_cast<unsigned long long>(frame.input.frameId),frame.prismResidentRuns,
                frame.prismResidentOrderedBuckets,frame.prismResidentPsoSets,
                frame.prismResidentIndirectCalls,frame.prismResidentCompactionDispatches,
                frame.prismResidentCacheHits,frame.prismResidentIndirectCalls,
                frame.prismResidentOrderBoundaries,frame.prismResidentCpuRejected,
                frame.prismResidentCacheHits,frame.prismResidentCacheMisses,
                frame.prismResidentRecordMs);
            DiagnosticLine(line);
        }
        if(!lod&&frame.forestDrawSampleFrame){
            const auto& c=frame.prismResidentSample;
            std::snprintf(line,sizeof(line),"prism_resident=%llu tree_meshlets=%u logo_meshlets=%u land_meshlets=%u tree_dispatches=%u logo_dispatches=%u land_dispatches=%u legacy_mg2_meshlets=%u\r\n",
                static_cast<unsigned long long>(frame.forestDrawSampleFrame),c[0],c[1],c[2],c[3],c[4],c[5],frame.forestDrawClusters);
            DiagnosticLine(line);
        }
    }
    bool Finish(Graphics& graphics,bool durationReached){
        if(!lod)Collect(graphics);
        bool valid=durationReached;
        for(unsigned b=0;b<Blocks();++b){
            char line[128];std::snprintf(line,sizeof(line),"prism_block_end=%u submitted=%llu\r\n",b+1,
                static_cast<unsigned long long>(submitted[b]));
            DiagnosticLine(line);valid=valid&&submitted[b]>0;
        }
        if(lod){
            for(unsigned i=0;i<lodSubmitted.size();++i){char line[160];std::snprintf(line,sizeof(line),"lod_segment_end block=%u segment=%u submitted=%llu\r\n",i/LodSegments+1u,i%LodSegments+1u,static_cast<unsigned long long>(lodSubmitted[i]));DiagnosticLine(line);valid=valid&&lodSubmitted[i]>0;}
            DiagnosticLine(valid?"lod_result=complete\r\n":"lod_result=incomplete\r\n");
        }else DiagnosticLine(valid?"prism_result=complete\r\n":"prism_result=incomplete\r\n");
        if(!lod){
            graphics.SetPrismProfile(0u);
            graphics.SetPrismSceneMask(0u);
            graphics.SetRenderingOptions(baseline);
        }
        return valid;
    }
};

// One process, one fixed stereo camera, DXR ON versus DXR OFF. GPU samples
// are assigned by their producing frame, not by readback arrival time.
// Begin a finite stationary warmup on the first submitted image after
// bootstrap. Open on a submitted image, never on an in-flight loading stall.
// Streaming status, tracking flags, and frame pacing cannot reset this clock.
struct BenchmarkStartup {
    int64_t since{};
    bool ready{};
    bool Observe(int64_t now,bool submitted,double warmup){
        if(ready)return true;
        if(!submitted)return false;
        if(!since)since=now;
        ready=QpcSeconds(now-since)>=warmup;
        return ready;
    }
};
struct SunBenchmark {
    struct Case {
        const char* name;
        SceneSolarVisibility sun;
        SceneReflections reflections;
        bool dxr;
    };
    static constexpr std::array<Case,2> Cases{{
        {"A_dxr_on",SceneSolarVisibility::Exact,SceneReflections::Full,true},
        {"B_dxr_off",SceneSolarVisibility::NoShadows,SceneReflections::Ambient,false}
    }};
    RenderingOptions options{};
    size_t index{};
    int64_t phaseStart{},measureStart{};
    uint64_t firstFrame{},submitted{},gpuSamples{},opticalSamples{};
    double directTotal{},computeTotal{},opaqueTotal{},residentTotal{},tailTotal{},reflectionTotal{};
    uint64_t opaqueN{},residentN{},tailN{},reflectionN{};
    std::array<uint64_t,23> optical{};
    std::array<double,Cases.size()> fps{},direct{};
    uint64_t rayFrames{},tlasFrames{},blasFrames{},probeDispatches{},maxRaySlots{};
    uint32_t mg2Pages{},mg2Clusters{},mg2Triangles{};
    bool complete{};
    BenchmarkStartup startup;
    void Apply(Graphics& graphics){
        graphics.SetDiagnosticRayTracing(Cases[index].dxr);
        options.solarVisibility=Cases[index].sun;
        options.reflections=Cases[index].reflections;
        if(!graphics.SetRenderingOptions(options))Fail("Sun benchmark rendering options");
        char line[160];
        std::snprintf(line,sizeof(line),"sun_phase=%s dxr=%u warmup_s=%u mesure_s=5\r\n",
            Cases[index].name,unsigned(Cases[index].dxr),index==0?6u:2u);
        DiagnosticLine(line);
    }
    void Start(Graphics& graphics){
        options=graphics.GetRenderingOptions();
        options.antialiasing=SceneAntialiasing::Native;
        options.peripheral=PeripheralShading::Auto;
        graphics.SetDlssScale(0.f);
        DiagnosticLine("sun_version=2 test=dxr_total_on_off camera=loop_8s soleil_temps=8s msaa=1 dlss=off vrs=auto mg2_selection=fixed\r\n");
        Apply(graphics);
    }
    bool Update(Graphics& graphics,const XRFrame& frame){
        if(complete)return true;
        const auto now=QpcCounter();
        if(!phaseStart&&frame.submitted)phaseStart=now;
        std::array<SphereGpuTimings,12> timings{};
        const auto count=graphics.ReadSphereGpuTimings(timings);
        std::array<OpticalDiagnosticSample,6> samples{};
        const auto sampleCount=graphics.ReadOpticalDiagnostics(samples);
        if(!phaseStart)return false;
        const auto applied=graphics.GetRenderingState();
        const double warmup=index==0?6.:2.;
        if(!measureStart){
            if(QpcSeconds(now-phaseStart)>60.)Fail("Sun benchmark warmup timeout or MG2 not resident");
            if(!startup.Observe(now,frame.submitted,warmup))return false;
            // SUN is an explicit fixed-geometry A/B diagnostic; keep its
            // original residency check and existing finite failure timeout.
            if(!frame.submitted||applied.dxrForestBuildPending||!frame.forestPages)return false;
            if(applied.applied.solarVisibility!=Cases[index].sun||
               applied.applied.reflections!=Cases[index].reflections||
               applied.applied.antialiasing!=SceneAntialiasing::Native||
               applied.dlss==DlssRenderStatus::Active||applied.dxrEnabled!=Cases[index].dxr)
                Fail("Sun benchmark settings not applied");
            if(index==0){mg2Pages=frame.forestPages;mg2Clusters=frame.forestClusters;mg2Triangles=frame.forestTriangles;}
            measureStart=now;
            firstFrame=frame.input.frameId+1u;
            char line[256];
            std::snprintf(line,sizeof(line),"sun_mesure_debut=%s image=%llu resolution=%ux%u yeux=%u\r\n",
                Cases[index].name,static_cast<unsigned long long>(firstFrame),applied.width,applied.height,frame.viewCount);
            DiagnosticLine(line);
            return false;
        }
        if(frame.submitted){
            ++submitted;
            if(frame.forestPages!=mg2Pages||frame.forestClusters!=mg2Clusters||frame.forestTriangles!=mg2Triangles||
               applied.dxrForestBuildPending)Fail("Sun benchmark MG2 geometry changed");
            rayFrames+=applied.dxrQueries?1u:0u;
            tlasFrames+=applied.dxrTlasWork?1u:0u;
            blasFrames+=applied.dxrDynamicBlasWork?1u:0u;
            probeDispatches+=applied.dxrProbeDispatches;
            maxRaySlots=std::max(maxRaySlots,uint64_t(applied.dxrRaySlots));
            if(!Cases[index].dxr&&(applied.dxrEnabled||applied.dxrQueries||applied.dxrTlasWork||
               applied.dxrDynamicBlasWork||applied.dxrRaySlots||applied.dxrProbeDispatches||frame.forestRayPages))
                Fail("Sun benchmark DXR off invariant violated");
        }
        for(size_t i=0;i<count;++i){
            const auto& t=timings[i];
            if(t.frame<firstFrame||t.frame>frame.input.frameId||t.directMs<0.f)continue;
            ++gpuSamples;directTotal+=t.directMs;computeTotal+=std::max(0.f,t.computeMs);
            auto add=[&](DirectGpuPass pass,double& total,uint64_t& n){
                const float ms=t.PassMs(pass);if(ms>=0.f){total+=ms;++n;}
            };
            add(DirectGpuPass::Opaque,opaqueTotal,opaqueN);
            add(DirectGpuPass::OpaqueResident,residentTotal,residentN);
            add(DirectGpuPass::OpaqueTail,tailTotal,tailN);
            add(DirectGpuPass::ReflectionPost,reflectionTotal,reflectionN);
        }
        for(size_t i=0;i<sampleCount;++i){
            if(samples[i].frame<firstFrame||samples[i].frame>frame.input.frameId)continue;
            ++opticalSamples;
            for(size_t j=0;j<optical.size();++j)optical[j]+=samples[i].counts[j];
        }
        const double elapsed=QpcSeconds(now-measureStart);
        if(elapsed<5.)return false;
        const auto avg=[](double total,uint64_t n){return n?total/double(n):-1.;};
        fps[index]=double(submitted)/elapsed;direct[index]=avg(directTotal,gpuSamples);
        char line[1024];
        std::snprintf(line,sizeof(line),
            "sun_resultat=%s duree_s=%.3f soumises=%llu fps=%.2f intervalle_ms=%.2f gpu_echantillons=%llu "
            "gpu_direct_ms=%.3f gpu_compute_ms=%.3f opaque_ms=%.3f opaque_resident_ms=%.3f opaque_tail_ms=%.3f reflection_post_ms=%.3f "
            "optique_echantillons=%llu soleil_demandes=%llu soleil_rayons=%llu soleil_partages=%llu soleil_cache_hits=%llu "
            "soleil_sans_ombres=%llu reflet_rayons=%llu\r\n",
            Cases[index].name,elapsed,static_cast<unsigned long long>(submitted),fps[index],
            fps[index]>0.?1000./fps[index]:-1.,static_cast<unsigned long long>(gpuSamples),
            direct[index],avg(computeTotal,gpuSamples),avg(opaqueTotal,opaqueN),avg(residentTotal,residentN),
            avg(tailTotal,tailN),avg(reflectionTotal,reflectionN),static_cast<unsigned long long>(opticalSamples),
            static_cast<unsigned long long>(optical[0]),static_cast<unsigned long long>(optical[2]),
            static_cast<unsigned long long>(optical[18]),static_cast<unsigned long long>(optical[1]),
            static_cast<unsigned long long>(optical[20]),static_cast<unsigned long long>(optical[5]));
        DiagnosticLine(line);
        std::snprintf(line,sizeof(line),
            "sun_dxr_preuve=%s ray_frames=%llu tlas_frames=%llu dynamic_blas_frames=%llu room_probe_dispatches=%llu "
            "max_ray_slots=%llu mg2_pages=%u mg2_clusters=%u mg2_triangles=%u\r\n",
            Cases[index].name,static_cast<unsigned long long>(rayFrames),static_cast<unsigned long long>(tlasFrames),
            static_cast<unsigned long long>(blasFrames),static_cast<unsigned long long>(probeDispatches),
            static_cast<unsigned long long>(maxRaySlots),mg2Pages,mg2Clusters,mg2Triangles);
        DiagnosticLine(line);
        if(!submitted||!gpuSamples)Fail("Sun benchmark missing frame or GPU samples");
        if(Cases[index].dxr&&(!rayFrames||!maxRaySlots))Fail("Sun benchmark DXR on not active");
        if(!Cases[index].dxr&&(optical[2]||optical[5]||rayFrames||tlasFrames||blasFrames||probeDispatches||maxRaySlots))
            Fail("Sun benchmark DXR off counters nonzero");
        if(++index==Cases.size()){
            std::snprintf(line,sizeof(line),
                "sun_synthese fps_dxr_on=%.2f fps_dxr_off=%.2f "
                "gpu_dxr_on_ms=%.3f gpu_dxr_off_ms=%.3f "
                "cout_dxr_total_ms=%.3f\r\n",
                fps[0],fps[1],direct[0],direct[1],direct[0]-direct[1]);
            DiagnosticLine(line);complete=true;return true;
        }
        phaseStart=measureStart=0;startup={};firstFrame=submitted=gpuSamples=opticalSamples=0;
        directTotal=computeTotal=opaqueTotal=residentTotal=tailTotal=reflectionTotal=0.;
        opaqueN=residentN=tailN=reflectionN=0;optical={};
        rayFrames=tlasFrames=blasFrames=probeDispatches=maxRaySlots=0;
        Apply(graphics);
        return false;
    }
};

void InstallBetaRockstar(SceneData& scene,WorldRegistry& world,const BuildingCampus& building,
                         const TerrBenchFlora& flora,XMFLOAT3 bigRedSite){
    const DWORD count=GetEnvironmentVariableW(L"OASIS_ROCKSTAR_GLB",nullptr,0);
    if(!count)return;
    std::wstring path(count,L'\0');
    const DWORD length=GetEnvironmentVariableW(L"OASIS_ROCKSTAR_GLB",path.data(),count);
    if(!length||length>=count)Fail("BETA Rockstar path");
    path.resize(length);

    const auto& master=building.MasterSpawn();
    // Stay on the Big Red's side of the facade, with room to walk around both.
    constexpr XMFLOAT3 offsets[]={{3.4f,0.f,0.f},{-3.4f,0.f,0.f},{4.6f,0.f,0.f},
        {-4.6f,0.f,0.f},{3.4f,0.f,-2.f},{-3.4f,0.f,-2.f},{3.4f,0.f,2.f},
        {-3.4f,0.f,2.f},{0.f,0.f,-3.8f},{0.f,0.f,3.8f},{5.8f,0.f,0.f},{-5.8f,0.f,0.f}};
    std::optional<XMFLOAT3> site;
    for(const auto& offset:offsets){
        auto point=Add(bigRedSite,master.PlaceDirection(offset));
        const auto ground=building.GroundHeight(point);
        if(!ground)continue;
        point.y=*ground;
        constexpr float clearance=1.34f;
        if(!flora.VehicleSpawnClear(building,point,clearance,1.4f))continue;
        bool level=true;
        for(const float x:{-.96f,.96f})for(const float z:{-.90f,.90f}){
            const auto corner=Add(point,master.PlaceDirection({x,0.f,z}));
            const auto support=building.GroundHeight(corner);
            if(!support||std::abs(*support-point.y)>.08f)level=false;
        }
        if(level){site=point;break;}
    }
    if(!site){DiagnosticLine("beta_rockstar absent=no_clear_site\r\n");return;}

    SceneData drums;
    try{drums=LoadSceneGLTF(path,false,false);}
    catch(const AssetImportError& error){
        const auto line=std::string("beta_rockstar absent=asset_import reason=")+error.what()+"\r\n";
        DiagnosticLine(line.c_str());return;
    }
    if(drums.objects.empty()){DiagnosticLine("beta_rockstar absent=no_visible_parts\r\n");return;}
    const auto pose=XMMatrixRotationY(master.PlacementYaw())*XMMatrixTranslation(site->x,site->y,site->z);
    const auto registered=scene.mg2ForestParts.size();
    const auto imported=AppendRigidAsset(scene,drums);
    scene.mg2ForestParts.resize(registered);
    std::vector<WorldObject> objects;
    objects.reserve(drums.objects.size());
    for(const auto& part:drums.objects){
        WorldObject object{};
        object.current=object.previous=FromMatrix(Matrix(part.current)*pose);
        object.scale=part.scale;
        object.mesh=part.mesh+imported.firstMesh;
        object.material=part.material+imported.firstMaterial;
        object.flags=part.flags;
        const auto& bounds=scene.meshes.ranges[object.mesh].bounds;
        object.boundRadius=std::max(.001f,bounds.w+Length({bounds.x,bounds.y,bounds.z}));
        objects.push_back(object);
    }
    world.CreateBatch(objects);
    char line[168];
    std::snprintf(line,sizeof(line),"beta_rockstar xyz=%.3f,%.3f,%.3f bigred_offset_m=%.3f\r\n",
        site->x,site->y,site->z,std::hypot(site->x-bigRedSite.x,site->z-bigRedSite.z));
    DiagnosticLine(line);
}


// Same physical endpoint as CHOKEPOINT, without its scripted pose or timing.
Pose BetaSpawn(const BuildingCampus& building){
    const auto& master=building.MasterSpawn();
    static_assert(BuildingCampus::MasterPlayerDistance==ChokepointEndMeters);
    if(const auto* mud=building.MudExperiment()){
        auto eye=mud->ParkingSite(false);const auto forward=mud->TrackForward();
        eye=Add(eye,{-3.f*forward.x,0.f,-3.f*forward.z});
        eye.y=building.GroundHeight(eye).value_or(eye.y)+1.72f;
        return SolarLookAt(eye,Add(eye,forward));
    }
    if(EarthFreeRoam()){
        const auto p=building.ReceptionSpawn();
        const auto up=building.Territory().Body().Up({p.x,p.y,p.z});
        const auto look=Yard::startHere?Yard::North()-up*.10:Sweni::startHere?SweniFrame().direction(Sweni::Population::shade()-Sweni::lookout)-up*1.18:Lamar::startHere?LamarValley{}.across-LamarValley{}.along*.31-up*.14:KenoMode==KenoPass::Adventure?MacMac::Right()*2.+KenogamiSurvey::BankRight(MacMac::Right(),up)*1.4-up*.68:
            MontrealParking::startHere?FaunaFlight::Facing(FaunaFlight::Garage,building.Territory().Body()).forward-up*.14:
            KenoMode==KenoPass::Beach?KenogamiLaunch::Radial(0.,0.)-KenogamiLaunch::Beach()-up*.82:
            KenoMode==KenoPass::Works?KenogamiSurvey::Works().Forward()*4.+KenogamiSurvey::Works().Right()*1.5-up*.48:
            KenogamiSurvey::Across()*3.5-up*1.05;
        const auto eye=Add(p,{float(up.x*1.72),float(up.y*1.72),float(up.z*1.72)});
        return SolarLookAt(eye,Add(eye,{float(look.x),float(look.y),float(look.z)}));
    }
    if(FirstPlanetReception){auto eye=building.ReceptionSpawn();eye.y+=1.72f;return SolarLookAt(eye,Add(eye,{0,0,1}));}
    auto eye=building.MasterFacadePoint(25.f,false);
    const auto ground=building.GroundHeight(eye);
    if(!ground)Fail("BETA master spawn has no ground support");
    eye.y=*ground+1.72f;
    return SolarLookAt(eye,Add(eye,master.PlaceDirection({0.f,0.f,1.f})));
}

// Earth uses the hydro descriptor as a cartographic map. The surface
// shader consumes this descriptor before any emissive material operations.
LoopResult RunVr(std::atomic<bool>& stop,std::atomic<bool>& frameSeen,HWND window,InputSystem& input,
                 const std::wstring& config,SceneData& scene,WorldRegistry& world,JobSystem& jobs,
                 RenderContributions contributions,bool logo,NavigationContinuity& navigation,
                 DiagnosticCapture& diagnostic,bool automatedDlss,
                 bool solarCalibration,bool shuttleCalibration,uint32_t passageOwner,OrbitProfile& profile,MaterialProfiles& materialProfiles,
                 const ShuttleAssets* shuttleAssets,BuildingCampus* building,bool buildingLoop,bool buildingPilot,TerrBenchFlora* terrFlora){
    StandardVrInput mappings;
    ShuttlePilot shuttle;
    shuttle.SetMaterialProfiles(materialProfiles);
    std::optional<ShuttleAssets::Contribution> shuttleContribution;
    std::optional<SphereCalibration> calibration;
    const bool passageCalibration=passageOwner!=Invalid;
    if(solarCalibration||shuttleCalibration||passageCalibration)
        calibration.emplace(solarCalibration||shuttleCalibration,
                            passageCalibration?&mappings:nullptr,passageOwner);
    if(shuttleCalibration)calibration->SetShuttle(shuttle);
    const bool sphereDiagnostic=calibration.has_value();
    const bool automated=automatedDlss||sphereDiagnostic;
    const bool targetMode=LaunchSessionMode()==SessionMode::Target;
    const bool betaMode=LaunchSessionMode()==SessionMode::Beta;
    const bool planetBenchmark=betaMode&&PlanetBenchmarkKm>0.;
    const bool mg2Review=false; // Historical survey is not the C2 reception.
    if((targetMode||betaMode)&&(!scene.solarSystem||!building||(!shuttleAssets&&!(betaMode&&FirstPlanetReception))||automated))Fail("Target/BETA requires campus and shuttle");
    if(betaMode&&!terrFlora)Fail("BETA requires territorial flora");
    wchar_t betaNightValue[4]{};
    const bool betaNight=betaMode&&GetEnvironmentVariableW(L"OASIS_BETA_NIGHT",betaNightValue,4u)==1u&&betaNightValue[0]==L'1';
    wchar_t betaSunValue[4]{};
    const bool betaSun=mg2Review||(betaMode&&!betaNight&&GetEnvironmentVariableW(L"OASIS_BETA_SUN",betaSunValue,4u)==1u&&betaSunValue[0]==L'1');
    const bool benchTest=IsBench(LaunchSessionMode());
    const bool coolpritTest=LaunchSessionMode()==SessionMode::Coolprit;
    const bool chokepointTest=LaunchSessionMode()==SessionMode::Chokepoint;
    const double benchMeasureSeconds=chokepointTest?ChokepointMeasureSeconds:BenchMeasureSeconds;
    float chokepointFacadeZ=0.f;
    const bool terrTest=LaunchSessionMode()==SessionMode::Terr||coolpritTest||chokepointTest;
    const std::span<const TerrBenchPhase> terrPhases=chokepointTest?std::span<const TerrBenchPhase>(ChokepointBenchPhases):coolpritTest?
        std::span<const TerrBenchPhase>(CoolpritBenchPhases):std::span<const TerrBenchPhase>(TerrBenchPhases);
    const unsigned terrExpectedMask=(1u<<terrPhases.size())-1u;
    if(coolpritTest)mappings.SetBenchmarkSpeedKmh(CoolpritWalkKmh);
    const bool benchGround=LaunchSessionMode()==SessionMode::Bench||terrTest;
    if(terrTest&&!terrFlora)Fail("TERR benchmark requires prepared flora");
    unsigned terrPhase=0,terrObserved=0;
    bool campusActive=!(betaMode&&FirstPlanetReception)||UrbanReception();
    if(benchTest&&(!scene.solarSystem||!building||automated||diagnosticLogPath.empty()))
        Fail("Benchmark requires live VR campus and log");
    const bool cosmosRooftop=(LaunchSessionMode()==SessionMode::Cosmos||LaunchSessionMode()==SessionMode::BenchRoof)&&scene.solarSystem&&building&&!automated;
    if(targetMode||cosmosRooftop)shuttle.SetParkingPosition(TargetCalibration::Parking(building->Pilot()));
    const bool sunTest=LaunchSessionMode()==SessionMode::Sun;
    if(sunTest&&(!scene.solarSystem||!building||automated))Fail("Fixed benchmark requires live OASIS campus");
    SunBenchmark sunBenchmark;
    const bool lodTest=LaunchSessionMode()==SessionMode::Lod;
    const bool prismTest=LaunchSessionMode()==SessionMode::Prism;
    const bool routeTest=prismTest||lodTest;
    if(routeTest&&(!scene.solarSystem||!building||automated||diagnosticLogPath.empty()))Fail("PRISM requires live VR campus and diagnostic log");
    PrismBenchmark prismBenchmark{lodTest};
    const auto lodRouteExtent=lodTest?building->LodExtent():XMFLOAT4{};
    if(lodTest&&!(lodRouteExtent.w>0.f))Fail("LOD route bounds");
    const uint32_t sphereCount=scene.sphereObjectOffsets.empty()?1u:uint32_t(scene.sphereObjectOffsets.size()-1u);
    const bool paired=sphereCount>1u;
    PostMessageW(window,OutputWindowMessage,0,0);
    auto atmosphere=DefaultAtmosphere(logo);
    if(scene.solarSystem){atmosphere.radius=0.f;atmosphere.density=0.f;atmosphere.membrane=false;atmosphere.forestAtmosphere=betaMode;}
    if(betaMode){
        const auto bounds=building->LodExtent();
        atmosphere.center={bounds.x,bounds.z,bounds.y}; // fixed planetary datum
        atmosphere.betaDayNight=true;
        // Static building envelopes; future city producers can supply local envelopes.
        size_t weatherIndex=0;
        if(!FirstPlanetReception||UrbanReception())for(const auto& letter:building->Letters()){
            if(weatherIndex>=atmosphere.weatherCenters.size())break;
            const auto& d=letter->Definition();
            const auto center=letter->Scene({d.width*.5f,d.height*.5f,d.depth*.5f});
            atmosphere.weatherCenters[weatherIndex]={center.x,center.y,center.z,letter->PlacementYaw()};
            atmosphere.weatherHalves[weatherIndex]={d.width*d.xScale*.5f,d.height*.5f,d.depth*.5f,0.f};
            ++weatherIndex;
        }
    }
    const auto city=CityAtmosphere();
    // The integrated portal belongs to the world, not to the sky preset.
    atmosphere.organicPortalEnabled=betaMode&&!mg2Review&&!FirstPlanetReception;
    OrbitProfile reviewProfile(std::wstring{});
    OrbitTool orbit(mg2Review?reviewProfile:profile,logo,atmosphere.density);
    orbit.EnablePauseMenu(betaMode&&!mg2Review&&!automated&&!planetBenchmark);
    if(mg2Review)orbit.SetMg2Review();
    orbit.EnableUrbanTool(UrbanReception()&&!mg2Review&&!automated);
    if(building&&(!(betaMode&&FirstPlanetReception)||UrbanReception()))orbit.SetBuilding(&building->Pilot());
    mappings.SetBuilding(buildingLoop?nullptr:building);
    mappings.SetBetaPosture(betaMode);

    std::optional<BuildingTour> buildingTour;
    if(buildingLoop)buildingTour.emplace(std::filesystem::path(diagnostic.path).parent_path());
    mappings.SetNavigationOptions((!automated||passageCalibration)&&!buildingLoop&&!sunTest&&!prismTest,!automated&&!buildingLoop&&!sunTest&&!prismTest);
    mappings.SetSpectaclePassage(logo&&!automated&&!scene.solarSystem,sphereCount);
    if(!automated&&!buildingLoop&&!sunTest&&!prismTest)mappings.SetOrbitTool(&orbit);
    const auto profileFolder=profile.LocalFile().empty()?std::filesystem::path(config).parent_path()/".oasis-local":
        profile.LocalFile().parent_path();
    if(!automated&&!mg2Review)orbit.LoadHaptics(profile.StorageFile().empty()?profileFolder:profile.StorageFile().parent_path());
    if(!passageCalibration&&!mappings.LoadConfiguration(config,automated?std::filesystem::path{}:profileFolder/"controls.ini"))
        DiagnosticLine("controls_ini=locomotion_usine\r\n");
    if(!automated&&!mg2Review)shuttle.LoadSettings(profileFolder/"shuttle.ini");
    if(shuttleAssets){
        shuttle.SetUnifiedInteraction(betaMode);
        orbit.BindShuttle(shuttle);
        mappings.SetShuttlePilot(&shuttle);
        shuttle.SetCanopy(shuttleAssets->Canopy(shuttle.Craft()));
        shuttleContribution.emplace(ShuttleAssets::Contribution{contributions,*shuttleAssets,shuttle,betaMode?&atmosphere:nullptr,&orbit});
        contributions=shuttleContribution->Bind();
    }
    // A population can outlive RunVr through the scene cache. Join its
    // outstanding recipes while the session's JobSystem still accepts work.
    struct ForestPreparation {
        SceneData& scene;
        ~ForestPreparation(){if(scene.forestPopulation)scene.forestPopulation->StopPreparation();}
    } forestPreparation{scene};
    const auto forestSave=profileFolder/"moteur"/(EarthFreeRoam()?"terre3-forest-deltas.bin":FirstPlanetReception?"reception-forest-deltas.bin":"forest-deltas.bin");
    bool persistForest=betaMode&&!automated&&!mg2Review&&!sunTest&&!prismTest&&!planetBenchmark&&!building->MudExperiment()&&!EarthFreeRoam();
    bool persistVehicles=persistForest&&!FirstPlanetReception&&!building->MudExperiment();
    const auto parkingSave=profileFolder/"moteur"/"vehicle-poses.bin";
    // Fixed canonical records: campus Big Red, then OASIS shuttle.
    constexpr uint32_t parkingVersion=2;
    if(betaMode){
        // Keep the continental catalogue and donor defaults; freeplay restores
        // the normal user profile before baking the actual population.
        atmosphere.betaDayNight=true;
        atmosphere.treeDensity=1.f;atmosphere.treeMin=.35f;atmosphere.treeMax=4.f;
        atmosphere.firShare=.005f;atmosphere.spruceShare=.005f;
        if(!mg2Review)profile.RestoreAtmosphere(atmosphere);
        if(ReceptionHasPlants()){
        terrFlora->ConfigureFreeplay(atmosphere);
        contributions=terrFlora->BindFreeplay(contributions,atmosphere);
        if(!mg2Review)terrFlora->PrepareContinentalUnderstory(scene,atmosphere);
        std::shared_ptr<const VisualHydrography> hydro;
        if(!mg2Review&&!FirstPlanetReception)hydro=std::make_shared<VisualHydrography>(InstallVisualHydrography(scene,*building));
        const auto spawnPoint=BetaSpawn(*building).p;
        scene.forestPopulation=std::make_shared<Forest::Population>(
            Forest::BuildPopulation(jobs,{spawnPoint.x,spawnPoint.y,spawnPoint.z},scene,*building,atmosphere,std::move(hydro)));
        if(PlanetBakeOnly){DiagnosticLine("world_bake_result=complete\r\n");return LoopResult::Exit;}
        if(persistForest){
            std::error_code ec;
            const bool exists=std::filesystem::exists(forestSave,ec);
            if(exists){
                DiskBake::Reader reader(forestSave);
                persistForest=scene.forestPopulation->Restore(reader);
            }else if(ec)persistForest=false;
            if(!persistForest)DiagnosticLine("forest_deltas=read_failed_original_preserved\r\n");
        }
        terrFlora->BindContinental(*scene.forestPopulation);
        if(!mg2Review)mappings.BindClimbing(scene,world);
        } // No botanical population in the non-vegetation isolation profiles.
        shuttle.SetFlightWeather(building->Territory().Body(),EarthFreeRoam()?0.f:Weather::EffectiveIntensity(atmosphere.weatherIntensity,0.),EarthFreeRoam()?0.f:atmosphere.weatherRain,0.);
        if(betaNight)shuttle.EnableNightTestLighting();
        if(mg2Review)shuttle.SetParkingPosition(TargetCalibration::Parking(building->MasterSpawn()));
        else if(!FirstPlanetReception){
            const auto masterSpawn=BetaSpawn(*building);
            const auto parking=BetaFacadeSite(*building,*terrFlora,masterSpawn,20.f,true,3.5f,3.f);
            if(!parking)Fail("BETA shuttle: no master rear facade spawn at 20 m");
            shuttle.SetParkingPosition(Add(*parking,{0.f,.925f,0.f}));
        }
    }
    std::optional<Sweni::Wildlife> wildlife;
    Lamar::Clock faunaSoil;
    std::optional<Lamar::Herd> bison;
    if(betaMode&&Lamar::population){
        atmosphere.mg2PixelError=1.1f;
        bison.emplace(scene,building->Territory().Body());
        contributions=bison->Bind(contributions);
    }
    std::optional<BetaVehicleManager> vehicles;
    if(betaMode&&!mg2Review&&!planetBenchmark){
        vehicles.emplace(scene,*building,*terrFlora,BetaSpawn(*building),shuttle.ParkingPosition(),betaNight,false);
        if(!FirstPlanetReception&&!building->MudExperiment())InstallBetaRockstar(scene,world,*building,*terrFlora,vehicles->BigRedSpawnSite());
        if(persistVehicles){
            std::error_code ec;
            if(std::filesystem::exists(parkingSave,ec)){
                DiskBake::Reader reader(parkingSave);
                uint32_t version{};
                VehicleLab::RoadPose atc{};
                XMFLOAT4X4 ship{};
                WorldPoint low{};
                persistVehicles=reader.Pod(version)&&(version==1||version==parkingVersion)&&reader.Pod(atc)&&
                    reader.Pod(ship)&&(version==1||reader.Pod(low))&&std::isfinite(low.Length())&&
                    reader.Finish()&&ShuttlePilot::ValidParking(ship)&&vehicles->RestoreBigRed(atc);
                if(persistVehicles)shuttle.RestoreParking(ship,low);
            }else if(ec)persistVehicles=false;
            if(!persistVehicles)DiagnosticLine("vehicle_poses=read_failed_original_preserved\r\n");
        }
        mappings.SetVehicles(&*vehicles);
        orbit.BindBigRed(vehicles->BigRedSettings());
        contributions=vehicles->Bind(contributions);
    }
    if(vehicles&&Sweni::visit){
        atmosphere.mg2PixelError=1.1f;
        wildlife.emplace(scene,building->Territory().Body(),vehicles->LivePoses());
        contributions=wildlife->Bind(contributions);
    }
    std::optional<MarineLife> marine;
    if(EarthFreeRoam()&&vehicles&&!automated){
        marine.emplace(scene,world,building->Territory().Body(),vehicles->LivePoses());
        mappings.BindMarine(*marine);
    }
    std::optional<VehicleGrassContact> vehicleGrass;
    if(vehicles&&scene.forestPopulation)vehicleGrass.emplace(scene.forestPopulation);
    std::optional<SurfaceSupply> surfaceSupply;
    SurfaceSupply::Opening opening;
    EarthApproach approach{};
    std::optional<BetaMugGun> mugGun;
    const UrbanTreeContact urbanTrees(scene);
    auto* soilProjector=betaMode&&building&&!automated&&!mg2Review&&!planetBenchmark?building->MudExperiment():nullptr;
    const bool planetaryProjector=betaMode&&EarthFreeRoam()&&!automated&&!mg2Review&&!planetBenchmark;
    if(soilProjector||planetaryProjector)orbit.EnableSoilProjector();
    std::optional<BetaResidentLamp> streetLamp;
    std::optional<ReceptionContent> receptionContent;
    if(betaMode&&!mg2Review&&!PlanetBenchmarkEmpty){
        if(FirstPlanetReception){
            if(ReceptionHasLamps()||ReceptionHasOffices()){
                receptionContent.emplace(scene,*building);
                const auto spawn=BetaSpawn(*building).p;
                receptionContent->Advance(world,{spawn.x,spawn.y,spawn.z});
                receptionContent->Connections(world,*building,scene,urbanTrees);
                contributions=receptionContent->Bind(contributions);
            }
            if(ReceptionHasSurface()){
                // Peak measured by test_earth_cut_load, 56 N, 55 E at focal/error
                // 3072. Keep both the published and incoming cuts in flight.
                // This allocation does not enter the MG2 refinement decision.
                constexpr uint32_t cutPages=(EarthMaterialCut::PeakTriangles+4095u)/4096u;
                if(vehicles&&!automated&&EarthFreeRoam()&&KenogamiHasWorks())
                    opening=SurfaceSupply::PrepareWorks({building->Territory().Body(),TerritorialCatalog::Side*.5,ReceptionResidentRadius});
                if(EarthFreeRoam())opening.groups=std::max<uint32_t>(opening.groups,Yard::DetailGroups);
                ReserveRuntimeMeshPages(scene,building->MudExperiment()?NativeMudTerrain::GeometryPages:0u,
                    EarthFreeRoam()?2u*cutPages:0u,opening.groups);
            }
            scene.residentLampCuts=ReceptionHasLamps();
        }else{
        streetLamp.emplace(scene,world,*building,
            betaMode&&!automated&&!sunTest&&!prismTest?profileFolder/"moteur"/"lamp-deltas.bin":std::filesystem::path{});
        contributions=streetLamp->Bind(contributions);
        if(soilProjector)ReserveRuntimeMeshPages(scene,NativeMudTerrain::GeometryPages);
        else mugGun.emplace(scene,world);
        }
        if(!automated&&ReceptionHasSurface()){
            std::vector<BuildingFootprint> localMatter;
            for(const auto* mud:building->MudSites())localMatter.push_back(mud->Bounds());
            surfaceSupply.emplace(scene,building->Territory().Body(),TerritorialCatalog::Side*.5,localMatter,std::move(opening));
            if(vehicles&&EarthFreeRoam()&&KenogamiHasWorks()){
                vehicles->PrepareWorksParking();
                if(KenoMode==KenoPass::Beach)
                    ActivePlanetSoil->Admit(building->Territory().Body().center+KenogamiLaunch::Beach());
            }
        }
    }
    const bool fixedDiagnosticFraming=automated&&logo;
    if(building&&!navigation.valid&&!scene.solarSystem)mappings.SetInitialPose(building->Pilot().Spawn());
    if(fixedDiagnosticFraming)mappings.SetInitialPose(OasisDiagnosticHead());
    else if(navigation.valid)mappings.SetInitialPose(navigation.pose);
    XR xr;Graphics graphics;
    MarkDiagnosticStartupProgress();
    DiagnosticLine("etape=openxr\r\n");xr.InitializeInstance({"OASIS","OASIS",1},input,
        calibration?calibration->Mapping():mappings.Mapping());
    MarkDiagnosticStartupProgress();
    DiagnosticLine("etape=dx12\r\n");graphics.Initialize(xr.GraphicsRequirements());
    MarkDiagnosticStartupProgress();
    DiagnosticLine("etape=session_vr\r\n");xr.InitializeSession(graphics.Device(),graphics.Queue());
    const bool loopRequested=IsSessionForwardTour(LaunchSessionMode());
    if(sphereDiagnostic||diagnostic.mg2||sunTest||loopRequested||prismTest||chokepointTest)
        graphics.EnableSphereBaselineTiming(diagnostic.mg2||sunTest||loopRequested||prismTest||chokepointTest);
    // Isolate timestamp injection from the scripted route. Preserve the
    // existing scene counters and CPU telemetry; do not alter the renderer's
    // developer mode, XR framing, MG2 cut, or sampling of non-timing counters.
    const bool chokepointGpuTiming=chokepointTest&&GetEnvironmentVariableW(L"OASIS_CHOKEPOINT_GPU_TIMING",nullptr,0)!=0;
    if(chokepointTest){
        graphics.SetGpuTimestampTiming(chokepointGpuTiming);
        DiagnosticLine(chokepointGpuTiming?"chokepoint_gpu_timing=on\r\n":"chokepoint_gpu_timing=off cpu_observer=on\r\n");
    }
    auto collectChokepointGpu=[&](){
        if(!chokepointGpuTiming)return;
        std::array<SphereGpuTimings,12> gpu{};
        const auto n=graphics.ReadSphereGpuTimings(gpu);
        for(size_t i=0;i<n;++i){const auto& s=gpu[i];
            char line[768];
            std::snprintf(line,sizeof(line),"chokepoint_gpu=%llu direct_ms=%.4f compute_ms=%.4f gpu_frame_span_ms=%.4f gpu_image_span_ms=%.4f depth_ms=%.4f opaque_ms=%.4f resident_ms=%.4f tlas_build_ms=%.4f tlas_update_ms=%.4f dynamic_blas_ms=%.4f solar_ms=%.4f present_ms=%.4f raster_cull_ms=%.4f raster_total_ms=%.4f\r\n",
                static_cast<unsigned long long>(s.frame),s.directMs,s.computeMs,s.gpuFrameSpanMs,s.gpuImageSpanMs,
                s.PassMs(DirectGpuPass::CpuDepth),s.PassMs(DirectGpuPass::Opaque),s.PassMs(DirectGpuPass::OpaqueResident),s.PassMs(DirectGpuPass::TlasBuild),s.PassMs(DirectGpuPass::TlasUpdate),s.PassMs(DirectGpuPass::DynamicBlas),s.PassMs(DirectGpuPass::SolarVisibility),s.PassMs(DirectGpuPass::Present),s.PassMs(DirectGpuPass::RasterCull),s.PassMs(DirectGpuPass::RasterTotal));
            DiagnosticLine(line);
        }
    };
    if(diagnostic.mg2)graphics.EnableMg2Diagnostic();
    if(paired)graphics.EnableSpherePair(city,sphereCount);
    graphics.SetMaterialTuning(materialProfiles.Values());
    if(chokepointTest){
        building->SetBenchmarkCampus(world,true);
        graphics.SetBuildingRevision(building->Revision(),building->Lights());
        DiagnosticLine("terr_phase=0 name=architecture_continuous elapsed_walk_s=-10 campus=1 flora=0 fruit=0\r\n");
    }else if(terrTest){
        building->SetBenchmarkCampus(world,false);campusActive=false;
        orbit.SetBuilding(nullptr);orbit.ClearBuildingContext();
        graphics.SetBuildingRevision(0,{});
        if(world.Count()!=1u)Fail("TERR benchmark initial ground is not isolated");
        DiagnosticLine("terr_phase=0 name=ground elapsed_walk_s=-10 campus=0 flora=0 fruit=0 routes=1\r\n");
    }else if(building&&!PlanetBenchmarkEmpty)graphics.SetBuildingRevision(building->Revision(),building->Lights());
    const auto betaSpawn=betaMode?std::optional<Pose>(mg2Review?TargetCalibration::Spawn(building->MasterSpawn()):BetaSpawn(*building)):std::nullopt;
    if(atmosphere.organicPortalEnabled){
        const auto site=BetaFacadeSite(*building,*terrFlora,*betaSpawn,30.f,false,2.5f,3.3f);
        if(!site)Fail("ORGANIC-TUBE-01 no clear master front facade site at 30 m");
        const auto portal=Add(*site,{0.f,1.65f,0.f});
        const auto& master=building->MasterSpawn();
        mappings.EnableOrganicTube(portal,*betaSpawn,master.PlacementYaw());graphics.EnableOrganicTube();
        char line[192];std::snprintf(line,sizeof(line),"organic_portal master=%llu xyz=%.3f,%.3f,%.3f facade_m=30 diameter_m=3\r\n",
            static_cast<unsigned long long>(master.Definition().id),portal.x,portal.y,portal.z);DiagnosticLine(line);
    }
    std::optional<BookSession> book;
    if(betaSpawn&&!mg2Review&&!FirstPlanetReception&&!building->MudExperiment()&&BookSession::Enabled()){
        book.emplace(scene,*betaSpawn,building->GroundHeight(betaSpawn->p).value());
        contributions=book->Bind(contributions);
        DiagnosticLine("fables=1668 spreads=4\r\n");
    }
    if(betaSpawn){
        // Prepare the territory catalogue before Configure and the first stereo image.
        world.SetViewer(betaSpawn->p.x,betaSpawn->p.z);
        if(ReceptionHasPlants())terrFlora->UpdateFreeplay(world,*building,betaSpawn->p);
    }
    MarkDiagnosticStartupProgress();
    DiagnosticLine("etape=chargement\r\n");FlushDiagnostic();
    if(PlanetComposition!=ReceptionComposition::Full){
        if(PlanetBenchmarkEmpty&&(world.Count()!=0u||scene.forestPopulation||!scene.objects.empty()||!scene.meshes.ranges.empty()))
            Fail("Empty benchmark must have zero scene geometry and routes");
        char line[384];std::snprintf(line,sizeof(line),"planet_composition=%s world_routes=%llu meshes=%llu terrain=%u roads=%u buildings=%u lamps=%u trees=%u grass=%u sky=1\r\n",
            ReceptionCompositionName(),(unsigned long long)world.Count(),(unsigned long long)scene.meshes.ranges.size(),
            unsigned(ReceptionHasSurface()),unsigned(ReceptionHasSurface()),
            unsigned(ReceptionHasOffices()),unsigned(ReceptionHasLamps()),unsigned(ReceptionHasTrees()),unsigned(ReceptionHasGrass()));
        DiagnosticLine(line);
    }
    if(betaMode){
        char line[256];
        std::snprintf(line,sizeof(line),
            "terrain_start earth=%u benchmark_km=%.0f campus=%u reception_offices=%u routes=%llu vehicle=%u\r\n",
            unsigned(EarthFreeRoam()),PlanetBenchmarkKm,unsigned(campusActive),
            unsigned(receptionContent.has_value()&&ReceptionHasOffices()),
            static_cast<unsigned long long>(world.Count()),unsigned(vehicles.has_value()));
        DiagnosticLine(line);
    }
    graphics.Configure(xr,scene,jobs,contributions);
    std::optional<OfficePcRuntime> officeRuntime;
    if(betaMode&&!mg2Review&&scene.officePcTexture!=Invalid)
        officeRuntime.emplace(std::filesystem::path(AssetPath(L"office1994/runtime")),profileFolder/"office-pc");
    DiagnosticLine(graphics.StartupCacheReport());
    StartupCheckpoint("graphics_configured");
    if(diagnostic.mg2){
        const auto cluster=graphics.GetMg2ClusterStatus();
        char line[256];
        std::snprintf(line,sizeof(line),
            "mg2_cluster_gpu demande=%s api=%s raison=%s code=%d pilote=%u adaptateur=%04x:%04x parties=%u pages_source=%u\r\n",
            cluster.request,Mg2BackendName(cluster.configured),cluster.capability,cluster.code,cluster.driver,
            cluster.adapterVendor,cluster.adapterDevice,cluster.meshes,cluster.sourcePages);
        DiagnosticLine(line);
    }
    graphics.SetDeveloperMode(!targetMode);
    orbit.EnableImmersion(betaMode&&!automated&&!mg2Review&&xr.ViewCount()==2u);
    orbit.Restore(graphics,atmosphere);
    if(mg2Review){
        graphics.SetDlssScale(0.f);graphics.SetGpuTimestampTiming(true);
        graphics.EnableSphereBaselineTiming(true);
        DiagnosticLine("mg2_review_version=1 levels=N0,N1,N2,N3,N4,N5,N6,N7 gpu_records_match_xr_frame=1 gpu_unavailable_ms=-1 counters_fresh_only_when_fresh_1=1 pass_intervals_can_overlap=1\r\n");
    }
    // Temporary product-only workaround for the historical first-image
    // GPU page fault: no overlap of engine queue work across bootstrap frames.
    // Count actual rendered stereo frames, not XR attempts or elapsed time.
    constexpr unsigned BetaBootstrapFrames=32u;
    unsigned betaBootstrapCompleted=0u;
    if(betaMode)graphics.WaitBootstrapFrame();
    // The first frame has no located XR views yet. Seed with a 90 degree
    // perspective, then use the most demanding tracked eye on later frames.
    double terrainFocalPixels=.5*std::max(xr.Width(),xr.Height());
    if(surfaceSupply&&betaSpawn){
        const auto p=betaSpawn->p;
        surfaceSupply->Prime(graphics,world,{p.x,p.y,p.z},terrainFocalPixels/atmosphere.mg2PixelError);
    }
    if(planetBenchmark)graphics.SetGpuTimestampTiming(true);
    if(sunTest)sunBenchmark.Start(graphics);
    if(routeTest)prismBenchmark.Start(graphics);
    DlssLoop dlssLoop;
    const bool reviewTraceEnabled=mg2Review&&!diagnosticLogPath.empty();
    const bool sessionTraceEnabled=!automated&&!diagnosticLogPath.empty()&&!mg2Review&&!planetBenchmark;
    SessionTrace sessionTrace;
    Mg2Trace mg2Trace;
    Mg2ReviewTrace reviewTrace;
    CutSessionTrace cutTrace;
    graphics.SetCutDiagnostic(sessionTraceEnabled&&!routeTest&&!benchTest);
    wchar_t microDiag[8]{};
    const bool microDiagnostic=GetEnvironmentVariableW(L"OASIS_MICRO_DIAG",microDiag,DWORD(std::size(microDiag)))==1u&&microDiag[0]==L'1';
    graphics.SetOpticalDiagnostic(prismTest||microDiagnostic);
    DlssDiagnosticCapture dlssTrace{!mg2Review&&!sphereDiagnostic&&!diagnosticLogPath.empty()&&!routeTest&&!benchTest&&!planetBenchmark};
    graphics.SetDlssDiagnostic(dlssTrace.enabled);
    if(automatedDlss){
        DiagnosticLine("dlss_loop=preparation_sdk\r\n");
        const int64_t started=QpcCounter();
        const bool ready=graphics.PrepareDlss(DlssPreset::E);
        char line[120];
        std::snprintf(line,sizeof(line),"dlss_preparation_ms=%.2f pret=%u\r\n",
            1000.0*QpcSeconds(QpcCounter()-started),unsigned(ready));
        DiagnosticLine(line);
        DiagnosticLine("dlss_loop=natif_avant\r\n");
    }
    HapticRuntime hapticRuntime(orbit.Haptics(),StandardVrActions().feedback);
    if(!automated&&!mg2Review){hapticRuntime.Migrate(shuttle.Profiles());orbit.RefreshHapticCounts();}
    std::optional<Feedback> feedback;
    if(!automated&&!mg2Review&&!planetBenchmark)feedback.emplace(profileFolder/"audio",shuttle.Profiles(),
                                  StandardVrActions().feedback,shuttleAssets!=nullptr,
                                  std::filesystem::path(config).parent_path()/"audio",&hapticRuntime);
    std::optional<WeatherAudio> weatherAudio;
    if(betaMode&&!mg2Review&&!planetBenchmark)weatherAudio.emplace();
    std::optional<double> weatherEpoch;
    double weatherIntensityClock=0.;
    EnvironmentClocks biology;
    double skyClock=0.,previousSkySource=-1.;
    if(betaNight)atmosphere.skyMode=3.f;
    else if(betaSun||(planetaryProjector&&atmosphere.skyMode==0.f))atmosphere.skyMode=1.f;
    float previousSkyHour=atmosphere.skyHour;
    float previousSkyMode=atmosphere.skyMode;
    double cycleSkyClock=0.;
    bool skyClockInitialized=false;
    double previousRainClock=0.;
    double weatherDriftX=0.,weatherDriftZ=0.;
    if(solarCalibration||shuttleCalibration||passageCalibration)calibration->StartSolarSystem();
    const auto sessionMode=LaunchSessionMode();
    const bool sessionTour=IsSessionForwardTour(sessionMode)&&scene.solarSystem&&!automated&&building;
    const double sessionTourDuration=SessionForwardDuration(sessionMode);
    if(loopRequested&&(!sessionTour||!sessionTraceEnabled))Fail("Loop requires VR campus and diagnostic log");
    if(sessionTour){
        mappings.EnableSessionTour(sessionTourDuration);
        sessionTrace.BeginLoop(sessionMode);
        if(sessionMode==SessionMode::Walk){
            char line[320];
            std::snprintf(line,sizeof(line),
                "loop_version=4 variante=walk duree_trajet_s=%.9f vitesse_kmh=%.3f distance_m=%.6f camera=avant vitesse=uniforme captures=0 journal=ram cadence=qpc_apres_xrEndFrame gpu=asynchrone\r\n",
                sessionTourDuration,SessionWalkKmh,SessionForwardDistanceMeters);
            DiagnosticLine(line);
        }else DiagnosticLine("loop_version=4 duree_trajet_s=24 camera=avant vitesse=uniforme captures=0 journal=ram cadence=qpc_apres_xrEndFrame gpu=asynchrone\r\n");
        DiagnosticLine("loop_telemetry_version=2 phases=historical_route_segments intervals=destination_image gpu_join=frame_id gpu_active=sum_batches gpu_span=first_begin_last_end_same_queue missing=-1 format=after_route\r\n");
        DiagnosticLine("world_version=V1 frame=campus_fixed membrane=absent planets=0 scale=metric_1m sun=orbiting starfield=on far_m=400\r\n");
    }
    // Standard loop only.
    if(sessionTour&&sessionTraceEnabled&&!diagnostic.mg2&&!sunTest&&!prismTest){
        sessionTrace.depthEnabled=true;
        graphics.EnableDepthDiagnostics();
        DiagnosticLine("depth_telemetry=v3 scope=CpuScene.Depth count_every_frames=8 counts=mean_per_sample rejected=instance_frustum_or_occluded_meshlets_before_dispatch timings=mean_per_frame\r\n");
    }
    if(sunTest)mappings.EnableFixedSessionTour(8.);
    if(lodTest){
        const auto eye=LodWalkStart(lodRouteExtent);
        const float distance=LodWalkMetersPerSecond*float(LodDuration);
        // Preserve the historical spawn; normal V03 body/collision controls altitude.
        if(!building->GroundHeight(eye))Fail("LOD walking start has no ground support");
        mappings.SetInitialPose(SolarLookAt(eye,Add(eye,{0.f,0.f,1.f})));
        mappings.EnableLodTour();
        char walk[160];
        std::snprintf(walk,sizeof(walk),"lod_walk_start x=%.3f y=%.3f z=%.3f direction=+Z max_distance_m=%.3f\r\n",
            eye.x,eye.y,eye.z,distance);
        DiagnosticLine(walk);
        char line[256];
        std::snprintf(line,sizeof(line),
            "lod_territory extents=%u center_x=%.3f center_z=%.3f ground_y=%.3f half_side=%.3f route_reference_extents=%u\r\n",
            LodExtents,lodRouteExtent.x,lodRouteExtent.y,lodRouteExtent.z,
            lodRouteExtent.w,LodRouteReferenceExtents);
        DiagnosticLine(line);
    }else if(prismTest)mappings.EnablePrismTour();
    if(scene.solarSystem&&!automated){
        if(!lodTest&&(!navigation.valid||betaMode||targetMode||chokepointTest)){
            const auto worktop=building&&diagnostic.mg2?building->Pilot().WorktopSpawn():std::nullopt;
            if(diagnostic.mg2)DiagnosticLine(worktop?"mg2_depart=bureau\r\n":"mg2_depart=parvis\r\n");
            const auto spawn=building?worktop.value_or(building->Pilot().Spawn()):SolarOasisApproach(0.);
            auto sessionSpawn=spawn;
            const auto body=SolarBodyToCosmos(0u,SolarBody(0u,0.));
            if(betaSpawn)sessionSpawn=*betaSpawn;
            else if(targetMode)sessionSpawn=TargetCalibration::Spawn(building->Pilot());
            else if(prismTest)sessionSpawn=PrismPose(0.);
            else if(sessionTour)sessionSpawn=SessionForwardTourPose(0.,0.);
            else if(benchGround){
                // Same initial world location as legacy LOD, no LOD code.
                auto eye=LodWalkStart(building->LodExtent());
                if(chokepointTest){
                    chokepointFacadeZ=building->Pilot().Scene({0.f,0.f,0.f}).z;
                    eye.z=chokepointFacadeZ-ChokepointStartMeters;
                    char line[320];
                    std::snprintf(line,sizeof(line),"chokepoint_route x=%.3f y=%.3f start_z=%.3f facade_z=%.3f end_z=%.3f speed_kmh=%.3f nominal_m=%.3f camera=locked_forward solar_time=8\r\n",eye.x,eye.y,eye.z,chokepointFacadeZ,chokepointFacadeZ-ChokepointEndMeters,ChokepointWalkKmh,double(ChokepointStartMeters-ChokepointEndMeters));
                    DiagnosticLine(line);
                }else if(coolpritTest){
                    // Same X and eye height as BENCH; reference the actual front
                    // plane of the authored campus, not the terrain centre.
                    const float facadeZ=building->Pilot().Scene({0.f,0.f,0.f}).z;
                    eye.z=facadeZ-CoolpritStartDistanceMeters;
                    char line[256];
                    std::snprintf(line,sizeof(line),
                        "coolprit_route x=%.3f y=%.3f start_z=%.3f facade_z=%.3f end_z=%.3f speed_kmh=%.3f nominal_m=%.3f\r\n",
                        eye.x,eye.y,eye.z,facadeZ,eye.z+float(BenchMeasureSeconds*CoolpritWalkKmh/3.6),
                        CoolpritWalkKmh,BenchMeasureSeconds*CoolpritWalkKmh/3.6);
                    DiagnosticLine(line);
                }
                if(!building->GroundHeight(eye))Fail("Benchmark ground start has no support");
                sessionSpawn=SolarLookAt(eye,Add(eye,{0.f,0.f,1.f}));
            }
            else if(sessionMode==SessionMode::Cosmos||sessionMode==SessionMode::BenchRoof){
                if(building){
                    // Reuse the authored rooftop and its actual helicopter pad.
                    const auto roofEye=TargetCalibration::Spawn(building->Pilot()).p;
                    sessionSpawn=SolarLookAt(roofEye,shuttle.ParkingPosition());
                    DiagnosticLine("cosmos_depart=helipad_oasis\r\n");
                }else sessionSpawn=SessionTourPose(0.,0.);
            }
            if(sessionMode==SessionMode::Hall&&building){
                const auto& pilot=building->Pilot();
                sessionSpawn=FromMatrix(Matrix(SolarLookAt(pilot.Scene({7.75f,1.52f,4.7f}),
                    pilot.Scene({3.f,1.53f,3.4f})))*body);
            }
            if(sessionMode==SessionMode::Forest&&diagnostic.sessionForestSpawn)
                sessionSpawn=FromMatrix(Matrix(*diagnostic.sessionForestSpawn)*body);
            mappings.SetInitialPose(sessionSpawn);
            if(chokepointTest)mappings.EnableChokepoint(sessionSpawn);
        }
        mappings.StartSolarSystem();
    }
    MarkDiagnosticStartupProgress();
    DiagnosticLine("etape=attente_image\r\n");FlushDiagnostic();
    int64_t menuClick=0;bool finishCapture=false,exitInitiated=false;
    auto handleMenu=[&](const FrameInput& input){
        if(!input.Pressed(StandardVrActions().quit,0))return;
        const int64_t now=QpcCounter();
        if(menuClick&&now-menuClick<=2*QpcFrequency()){
            stop.store(true,std::memory_order_relaxed);if(rtxVerbose)DiagnosticLine("rtx_stop_request source=vr_menu\r\n");menuClick=0;
        }else{
            menuClick=now;
            if(betaSpawn)mappings.RequestRespawn(*betaSpawn);
            else if(mappings.OrganicInside())mappings.ExitOrganicTube();
        }
    };
    BenchmarkStartup benchmarkStartup;
    int64_t benchOrigin=0,benchLastSubmit=0;
    uint64_t benchSubmitted=0,benchAttempts=0;
    int benchLastSecond=-1;
    XMFLOAT3 benchStart{};
    if(chokepointTest)DiagnosticLine(chokepointGpuTiming?
        "chokepoint_version=1 warmup_s=10 measure_s=212.4 scene=architecture_continuous pose=scripted_view_space journal=ram gpu_join=frame_id\r\n":
        "chokepoint_version=1 warmup_s=10 measure_s=212.4 scene=architecture_continuous pose=scripted_view_space journal=ram gpu_join=off\r\n");
    else if(coolpritTest)DiagnosticLine("coolprit_version=1 reference=0f619368 mg2_baseline=e20aaebe warmup_s=10 measure_s=180 schedule=0,20,40,60,80,100,120,140,160 scene=real_resident_routes\r\n");
    else if(terrTest)DiagnosticLine("terr_version=2 baseline=9ce37007 warmup_s=10 measure_s=180 schedule=0,10,55,75,100,115,130,140,155,165 scene=real_resident_routes\r\n");
    if(chokepointTest)DiagnosticLine("bench_version=1 spawn=ground warmup_s=10 measure_s=212.4 command=scripted_world_plus_z_5kmh journal=ram observer=cpu\r\n");
    else if(coolpritTest)DiagnosticLine("bench_version=1 spawn=ground warmup_s=10 measure_s=180 command=world_plus_z_0.8kmh journal=ram observer=cpu\r\n");
    else if(benchTest)DiagnosticLine(benchGround?
        "bench_version=1 spawn=ground warmup_s=10 measure_s=180 command=world_plus_z_5kmh journal=ram observer=cpu\r\n":
        "bench_version=1 spawn=roof warmup_s=10 measure_s=180 command=manual journal=ram observer=cpu\r\n");
    ULONGLONG exitRequestedAt=0;
    bool pageUpHeld=false,pageDownHeld=false,wasAboard=false,hadAvionics=false;
    bool hapticStateValid=false,hapticShipReady=false,hapticShipLight=false,hapticVehicle=false,hapticBook=false,hapticLaser=false,hapticClimb=false,hapticGravity=true,hapticTube=false,hapticHandLamp=false,hapticSeek=false,hapticWalk=false,hapticTurn=false;
    unsigned hapticCruise=0,hapticPosture=0,hapticPage=0;
    double hapticTime=0.;
    float hapticShipSpeed=0.f;
    XMFLOAT3 hapticVelocity{};
    std::array<std::array<float,3>,ShuttlePilot::PropulsorCount> hapticLoads{};
    std::array<float,2> hapticBrake{};
    std::array<bool,2> hapticGrip{};
    VehicleLab::BigRedTelemetry hapticRider{};
    RightHandTool hapticTool=RightHandTool::Empty;
    using HA=HapticAction;
    const HA wired[]={HA::CaptureSaved,HA::SurfaceEnter,HA::SurfaceSlide,HA::SurfaceExit,HA::ShuttleBoot,HA::ShuttleIgnition,HA::RotorReverse,HA::ShuttleJet,HA::ShuttleFan,HA::DustGlass,HA::DustHull,HA::MenuDetent,
        HA::ToolPush,HA::ToolClick,HA::ToolLevel,HA::ToolSelect,HA::ToolAdjust,HA::ToolSnap,HA::ToolLimit,HA::ToolSet,HA::ToolAux,HA::ToolCycle,HA::Recenter,HA::GravityOn,HA::GravityOff,HA::Posture,HA::Noclip,HA::BranchGrab,HA::BranchRelease,HA::Landing,HA::Walk,HA::Turn,HA::BookGrab,HA::BookPage,
        HA::ShipBoard,HA::ShipOff,HA::ShipGrip,HA::ShipRelease,HA::ThrustDelta,HA::ShipAccel,HA::ShipTurn,HA::AirBrake,HA::ShipAssist,HA::TravelOn,HA::TravelOff,HA::SeekTravel,HA::ShipLight,HA::ShipLeave,
        HA::VehicleBoard,HA::VehicleIgnition,HA::VehicleStart,HA::VehicleStop,HA::VehicleStall,HA::VehicleRestart,HA::GearUp,HA::GearDown,HA::GearNeutral,HA::GearReverse,HA::ClutchIn,HA::ClutchDrop,HA::VehicleAccel,HA::VehicleBrake,HA::WheelLift,HA::WheelLand,HA::Misfire,HA::Redline,HA::EngineSteady,HA::BercoRumble,HA::VehicleLight,HA::LampDetach,HA::LampAttach,HA::VehicleLeave,
        HA::Basalt,HA::Scoria,HA::LaserEnter,HA::LaserCutting,HA::LaserExit,HA::CutComplete,HA::Fragment,HA::Projectile,HA::Mug,HA::PortalEnter,HA::PortalExit};
    for(auto a:wired)orbit.Haptics().MarkConnected(unsigned(a));
    auto hapticToolEvents=[&](){const int probe=orbit.ConsumeHapticProbe();if(probe)hapticRuntime.Probe(xr,probe);const auto events=orbit.TakeHapticEvents();for(unsigned i=0;i<events.size();++i)if(events[i])hapticRuntime.Emit(HA(i),1u);int hand=0;const int preset=orbit.ConsumeHapticPreview(hand);if(preset)hapticRuntime.Preview(preset,hand);};
    BasaltStroke laser;
    LiveCapture liveCapture(config,diagnostic.path,sessionTour||prismTest);
    size_t tourCheckpoint=0;
    std::array<MembraneHands,SpectacleSphereCount> membraneHands;
    MembranePassages passages;
    OrganicMembraneHands organicMembraneHands;
    uint64_t materialRevision=materialProfiles.Revision();
    double previousBuildingTime=0.,previousMatterTime=0.,worldPauseOffset=0.;
    double nextMatterShot=0.;bool matterTriggerArmed=true;
    std::optional<FrameInput> lastWorldInput;
    auto stamp=[&]{return sphereDiagnostic||sessionTraceEnabled||reviewTraceEnabled||planetBenchmark?QpcCounter():dlssTrace.Stamp();};
    unsigned startupXrAttempts=0;
    bool rtxTourStarted=false;
    float lastOpticalFar=0.f;
    continentKeyPresses.exchange(0u,std::memory_order_relaxed);
    struct SpectatorScope {
        HWND window;
        ~SpectatorScope(){
            spectatorSession.store(false,std::memory_order_release);
            spectatorRequested.store(0u,std::memory_order_relaxed);
            PostMessageW(window,SpectatorWindowMessage,0,0);
        }
    } spectatorScope{window};
    spectatorRequested.store(0u,std::memory_order_relaxed);
    spectatorSession.store(!fixedDiagnosticFraming&&!benchTest&&!automated,std::memory_order_release);
    HandlingShovel shovel;
    Combustion::Trial fireTrial;
    bool fireKey=false,windKey=false,windTrigger=false;
    bool homeFallbackHeld=(GetAsyncKeyState(VK_HOME)&0x8000)!=0;
    // CAPACITES: observation camera for the Big Red soil experiment. The
    // rider's actual tracking/hand rig remains first-person for interaction.
    bool bigRedThirdPerson=true,wasDriving90=false;
    std::optional<std::array<float,3>> beforeGT;
    bool bigRedViewFallbackHeld=(GetAsyncKeyState('V')&0x8000)!=0;
    float bigRedOrbitYaw=0.f,bigRedOrbitPitch=.38f;
    bigRedViewPresses.exchange(0u,std::memory_order_relaxed);
    vehicleResetPresses.exchange(0u,std::memory_order_relaxed);
    bool vehicleResetFallbackHeld=(GetAsyncKeyState('X')&0x8000)!=0;
    std::optional<Pose> observationHeadAnchor;
    // One continuous pedestrian eye path along the same meridian as the
    // reception road, at 1.72 m above the native surface. No vehicle physics.
    int64_t planetStart=0,planetStageStart=0,planetLastSubmit=0,planetLastReport=0;
    unsigned planetStage=0;
    constexpr double planetSpeeds[]{50.,200.,800.};
    const unsigned planetSpeedOffset=PlanetShortBenchmark?1u:0u;
    const unsigned planetStageCount=unsigned(std::size(planetSpeeds))-planetSpeedOffset;
    double planetSpeed=planetSpeeds[planetSpeedOffset],planetLeg=0.,planetDistance=0.,planetWorstMs=0.;
    std::array<uint64_t,1002> planetGaps{};
    uint64_t planetGapCount=0,planetOver28=0,planetOver50=0,planetOver100=0;
    double planetGapSum=0.;
    bool planetFirstImage=false,planetComplete=false;
    const auto resetPlanetGaps=[&]{planetGaps.fill(0);planetGapCount=planetOver28=planetOver50=planetOver100=0;planetGapSum=0.;};
    const auto planetPercentile=[&](double p){
        if(!planetGapCount)return 0.;
        const auto rank=uint64_t(std::ceil(p*double(planetGapCount)));uint64_t count=0;
        for(size_t i=0;i<planetGaps.size();++i){count+=planetGaps[i];if(count>=rank)return double(i);}
        return double(planetGaps.size()-1);
    };
    uint64_t planetAttempts=0,planetSubmitted=0;
    WorldPoint planetRouteStart{};
    if(planetBenchmark){
        if(!building||diagnosticLogPath.empty())Fail("Planet benchmark requires VR and journal");
        const auto p=building->ReceptionSpawn();
        planetRouteStart=building->Territory().Body().Surface({p.x,p.y,p.z});
        char line[384];std::snprintf(line,sizeof(line),"planet_benchmark version=5 radius_km=%.0f tree=%s composition=%s warmup_s=12 warmup_after_bootstrap=1 warmup_fixed=1 leg_m=2000 speeds_kmh=%s vehicle=none camera=locked_forward start_x=%.3f start_z=%.3f\r\n",PlanetBenchmarkKm,ReceptionTreeName(),ReceptionCompositionName(),PlanetShortBenchmark?"200,800":"50,200,800",double(p.x),double(p.z));
        DiagnosticLine(line);
    }
    while(!xr.ExitRequested()){
        if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Loop);
        xr.PollEvents();if(xr.ExitRequested())break;
        if(stop.load(std::memory_order_relaxed)||finishCapture){
            if(!xr.Running())break;
            if(!exitInitiated){
                if(officeRuntime)officeRuntime->RequestStop();
                mappings.SetOrbitTool(nullptr);xr.RequestExit();exitInitiated=true;exitRequestedAt=GetTickCount64();
            }
            if(GetTickCount64()-exitRequestedAt>=2500)break;
        }
        if(!xr.Running()){Sleep(5);continue;}
        if(spectatorSession.load(std::memory_order_acquire)){
            if(!continentRawKeyboard){
                const bool down=(GetAsyncKeyState(VK_HOME)&0x8000)!=0;
                if(down&&!homeFallbackHeld)CycleSpectator();
                homeFallbackHeld=down;
            }
            const unsigned mode=spectatorRequested.load(std::memory_order_relaxed);
            if(!graphics.SetSpectator(window,mode))
                spectatorRequested.store(0u,std::memory_order_relaxed);
        }
        if(terrTest&&benchOrigin&&!exitInitiated&&!finishCapture){
            const double walk=QpcSeconds(QpcCounter()-benchOrigin)-BenchWarmupSeconds;
            const unsigned next=TerrBenchPhaseAt(walk,terrPhases);
            if(next!=terrPhase){
                terrPhase=next;const auto& phase=terrPhases[terrPhase];
                const auto changeStart=GetTickCount64();
                if(campusActive!=phase.campus){
                    building->SetBenchmarkCampus(world,phase.campus);
                    campusActive=phase.campus;
                    orbit.SetBuilding(campusActive?&building->Pilot():nullptr);
                    if(!campusActive){orbit.ClearBuildingContext();graphics.SetBuildingRevision(0,{});}
                    else graphics.SetBuildingRevision(building->Revision(),building->Lights());
                }
                char line[384];
                std::snprintf(line,sizeof(line),"terr_phase=%u name=%s elapsed_walk_s=%.6f campus=%u flora=%u fruit=%u routes_before_flora_delta=%llu campus_switch_ms=%llu\r\n",
                    terrPhase,phase.name,walk,unsigned(phase.campus),unsigned(phase.flora),unsigned(phase.fruit),
                    static_cast<unsigned long long>(world.Count()),static_cast<unsigned long long>(GetTickCount64()-changeStart));
                DiagnosticLine(line);
            }
        }
        DlssDiagnosticCapture::Sample timing;
        float orbitRenderCpuMs=-1.f;
        const bool orbitTelemetry=!automated&&!buildingTour&&!sessionTour&&!sunTest&&!prismTest&&!sphereDiagnostic&&!benchTest&&!exitInitiated;
        auto started=stamp();
        XRFrame frame;
        if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Begin);
        const bool startupXrTrace=sessionTraceEnabled&&startupXrAttempts++<128u;
        if(startupXrTrace)DiagnosticLine("xr_startup_begin_enter\r\n");
        const auto rtxBegin=rtxTimeline?QpcCounter():0;
        unsigned resetPresses=vehicleResetPresses.exchange(0u,std::memory_order_relaxed);
        if(!continentRawKeyboard){
            const bool down=(GetAsyncKeyState('X')&0x8000)!=0;
            if(down&&!vehicleResetFallbackHeld)++resetPresses;
            vehicleResetFallbackHeld=down;
        }
        if(resetPresses&&vehicles&&!automated&&!exitInitiated)vehicles->ResetCurrentVehicle();
        xr.SetImmersion(orbit.Immersion());
        const bool began=xr.BeginFrame(frame,(dlssTrace.enabled||sessionTraceEnabled||reviewTraceEnabled||sphereDiagnostic)?&timing.ms[DlssDiagnosticCapture::Wait]:nullptr,
                          !fixedDiagnosticFraming);
        if(rtxTimeline)RtxCpuSpan("XR.BeginFrame",frame.input.frameId,rtxBegin);
        if(!began)continue;
        if(betaMode&&frame.input.pauseFrame&&!planetBenchmark){
            // The menu owns input and this branch owns world suspension.
            // Never run gameplay ticks, cut publication, ghost updates or weather
            // integration. Render the frozen world with the current late XR eyes.
            const auto current=frame.input;
            const double frozen=lastWorldInput?lastWorldInput->worldTime:current.time;
            worldPauseOffset=std::max(0.,current.time-frozen);
            if(lastWorldInput)frame.input=*lastWorldInput;
            frame.input.head=current.head;
            frame.input.frameId=current.frameId;frame.input.trackingRevision=current.trackingRevision;
            frame.input.targetDisplayTime=current.targetDisplayTime;frame.input.targetDisplayQpc=current.targetDisplayQpc;
            frame.input.time=current.time;frame.input.worldTime=frozen;
            frame.input.focused=current.focused;frame.input.actionCount=current.actionCount;
            frame.input.actions=current.actions;frame.input.pauseFrame=true;
            frame.input.controlContext=ControlContext::PedestrianTool;
            frame.input.cameraWoodGuard=false;frame.input.crossingCount=0;
            hapticStateValid=false;
            matterTriggerArmed=false;
            hapticRuntime.Begin(xr,frame.input,!exitInitiated);
            if(!exitInitiated&&!orbit.Apply(graphics,atmosphere))DiagnosticLine("orbit_profil=echec_ecriture\\r\\n");
            hapticToolEvents();hapticRuntime.Tick(xr);
            frame.orbit=orbit.Display();
            if(vehicles)vehicles->UpdateAudio(false);
            if(weatherAudio)weatherAudio->Update(frame.input,atmosphere,*terrFlora,*building,false);
            if(!exitInitiated&&current.focused&&current.Pressed(StandardVrActions().capture,0))liveCapture.Queue();
            liveCapture.Poll();
            if(frame.render&&graphics.Prepare(frame.input)){
                xr.LocateLate(frame);
                if(!frame.tracked)frame.presentationFailure=XRFrameFailure::Tracking;
                if(frame.tracked&&xr.AcquireSwapchains(frame)){
                    liveCapture.Prepare(graphics);
                    const auto renderStart=QpcCounter();graphics.Render(frame);
                    liveCapture.Submitted(graphics);
                    orbitRenderCpuMs=float(1000.*QpcSeconds(QpcCounter()-renderStart));
                }
            }else if(frame.render)frame.presentationFailure=XRFrameFailure::Prepare;
            xr.EndFrame(frame);
            if(frame.submitted&&frame.tracked&&!frame.captureOnly)orbit.ObserveImmersion(frame.immersionObservation);
            graphics.PresentSpectator(frame.submitted);
            if(orbitTelemetry)orbit.RecordFrame(graphics,frame,orbitRenderCpuMs,world.Count());
            if(frame.submitted)frameSeen.store(true,std::memory_order_release);
            continue;
        }
        if(betaMode)frame.input.worldTime=frame.input.time-worldPauseOffset;
        if(officeRuntime&&building&&!exitInitiated)officeRuntime->Tick(frame.input,graphics,*building);
        if(startupXrTrace){
            char line[256];
            std::snprintf(line,sizeof(line),"xr_startup_begin_return xr=%llu wants_render=%u focused=%u\r\n",
                static_cast<unsigned long long>(frame.input.frameId),unsigned(frame.render),unsigned(frame.input.focused));
            DiagnosticLine(line);
        }
        timing.ms[DlssDiagnosticCapture::Begin]=dlssTrace.Elapsed(started);
        if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Input);
        timing.wanted=frame.render;
        int scaleStep=0;
        const auto& actions=StandardVrActions();
        const bool hapticActive=!automated&&!buildingTour&&!sessionTour&&!sunTest&&!prismTest&&!chokepointTest&&!exitInitiated;
        hapticRuntime.Begin(xr,frame.input,hapticActive);
        const bool tubeNow=frame.input.organicTubeMode==2u;
        if(tubeNow!=hapticTube)hapticRuntime.Emit(tubeNow?HA::PortalEnter:HA::PortalExit,HandCount);
        hapticTube=tubeNow;
        if(frame.input.organicTubeMode==2u){
            hapticStateValid=false;
            if(feedback)organicMembraneHands.Update(frame,atmosphere.organicRippleDuration,*feedback,xr,false);
            handleMenu(frame.input);
            orbit.SetOrganicContext(true);
            if(!exitInitiated&&!orbit.Apply(graphics,atmosphere))DiagnosticLine("orbit_profil=echec_ecriture\r\n");
            hapticToolEvents();hapticRuntime.Tick(xr);
            frame.orbit=orbit.Display();
            for(uint32_t hand=0;hand<HandCount;++hand){
                const auto& grip=frame.input.PoseState(actions.handPose,hand);
                frame.glovePoses[hand]=VrGlovePose(grip,hand);
                frame.gloveLow[hand]=grip.positionLow;
            }
            frame.rightTool=RightHandTool::Empty;
            if(vehicles)vehicles->UpdateAudio(false);
            if(weatherAudio)weatherAudio->Update(frame.input,atmosphere,*terrFlora,*building,false);
            if(frame.input.Pressed(actions.capture)||frame.input.Pressed(actions.next))liveCapture.Queue();
            liveCapture.Poll();
            if(frame.render&&graphics.Prepare(frame.input)){
                xr.LocateLate(frame);
                if(!frame.tracked)frame.presentationFailure=XRFrameFailure::Tracking;
                if(frame.tracked&&xr.AcquireSwapchains(frame)){
                    liveCapture.Prepare(graphics);
                    const auto tubeRenderStart=QpcCounter();graphics.Render(frame);
                    orbitRenderCpuMs=float(1000.*QpcSeconds(QpcCounter()-tubeRenderStart));
                    liveCapture.Submitted(graphics);
                }
            }else if(frame.render)frame.presentationFailure=XRFrameFailure::Prepare;
            xr.EndFrame(frame);
            if(frame.submitted&&frame.tracked&&!frame.captureOnly)orbit.ObserveImmersion(frame.immersionObservation);
            graphics.PresentSpectator(frame.submitted);
            if(orbitTelemetry)orbit.RecordFrame(graphics,frame,orbitRenderCpuMs,0);
            if(frame.submitted)frameSeen.store(true,std::memory_order_release);
            continue;
        }
        const bool aboard=shuttle.Active();
        const bool groundVehicle=vehicles&&frame.input.controlContext==ControlContext::GroundVehicle;
        // R3 selects the camera for every seated driver. F8 owns the XR diagnostic.
        const bool driving90=groundVehicle&&vehicles->DrivingAdventure();
        if(driving90&&!wasDriving90)bigRedThirdPerson=false;
        wasDriving90=driving90;
        const bool officePc=frame.input.controlContext==ControlContext::OfficePc;
        const bool climbing=mappings.ClimbingOwnsFrame();
        const bool swimming=marine&&marine->Swimming();
        if(marine&&!exitInitiated){
            marine->Tick(world,frame.input,terrainFocalPixels,atmosphere.mg2PixelError);
            orbit.SetMarineTools(marine->Active());
        }
        if(vehicles){
            vehicles->UpdateAudio(frame.input.focused&&frame.render&&!exitInitiated,&frame.input,bigRedThirdPerson,&atmosphere);
            if(vehicleGrass&&!exitInitiated)vehicleGrass->Tick(building->Territory(),vehicles->GrassWheelContacts(),frame.input.targetDisplayTime,
                [&](uint32_t id,auto contacts){return graphics.CrushContinentalGrass(id,contacts);});
        }
        if(fixedDiagnosticFraming&&!(shuttleCalibration&&aboard))
            ApplyOasisDiagnosticControllers(frame.input,actions,sphereDiagnostic);
        if(sunTest||prismTest||chokepointTest)ApplyOasisDiagnosticControllers(frame.input,actions,true);
        const double prismElapsed=mappings.PrismElapsed();
        if(routeTest&&!exitInitiated)prismBenchmark.Apply(graphics,prismBenchmark.Block(prismElapsed));
        passages.Update(frame,sessionTraceEnabled||passageCalibration||shuttleCalibration);
        if(planetBenchmark&&!exitInitiated&&!planetComplete){
            const auto now=QpcCounter();
            if(benchmarkStartup.ready&&planetStage==0){
                planetStage=1;planetStageStart=now;planetLastReport=0;
                planetAttempts=planetSubmitted=0;planetWorstMs=0.;planetLastSubmit=now;resetPlanetGaps();
                char line[128];std::snprintf(line,sizeof(line),"planet_stage_begin stage=1 speed_kmh=%.0f distance_m=0\r\n",planetSpeed);DiagnosticLine(line);
            }
            if(planetStage){
                planetLeg=std::min(2000.,QpcSeconds(now-planetStageStart)*planetSpeed/3.6);
                planetDistance=double(planetStage-1)*2000.+planetLeg;
            }
            const auto& body=building->Territory().Body();
            const auto radial=planetRouteStart-body.center;
            const double r=std::hypot(radial.y,radial.z);
            const double angle=std::atan2(radial.z,radial.y)+planetDistance/r;
            const WorldPoint ground=body.center+WorldPoint{radial.x,r*std::cos(angle),r*std::sin(angle)};
            const auto up=body.Up(ground);
            auto eye=ground+up*1.72;
            if(up.y>.5){
                const XMFLOAT3 p{float(ground.x),float(ground.y),float(ground.z)};
                if(auto height=building->GroundHeight(p))eye.y=double(*height)+1.72*up.y;
            }
            const auto fwd=XMVectorSet(0.f,float(-std::sin(angle)),float(std::cos(angle)),0.f);
            const auto normal=XMVectorSet(float(up.x),float(up.y),float(up.z),0.f);
            const auto right=XMVector3Normalize(XMVector3Cross(normal,fwd));
            const auto forward=XMVector3Cross(right,normal);
            frame.input.head=FromMatrix(XMMATRIX(right,normal,forward,XMVectorSet(float(eye.x),float(eye.y),float(eye.z),1.f)));
            frame.input.headResidual=eye-WorldPoint{frame.input.head.p.x,frame.input.head.p.y,frame.input.head.p.z};
            frame.input.sceneUnitsPerMeter=1.f;frame.input.insideSphere=0u;
            frame.input.controlContext=ControlContext::PedestrianTool;
            frame.input.cameraWoodGuard=false;frame.input.crossingCount=0;
            frame.input.pauseFrame=false;++frame.input.trackingRevision;
            ApplyOasisDiagnosticControllers(frame.input,actions,true);
            ++planetAttempts;
        }
        if(buildingTour){
            buildingTour->PoseForFrame(frame,building->Pilot());
            ApplyOasisDiagnosticControllers(frame.input,actions,true);
        }
        double mg2CampusMs=0.;
        if(building&&campusActive){
            const auto started=diagnostic.mg2?QpcCounter():0;
            const double worldTime=frame.input.worldTime>=0.?frame.input.worldTime:frame.input.time;
            const double dt=previousBuildingTime?worldTime-previousBuildingTime:0.;
            previousBuildingTime=worldTime;
            auto local=frame.input;
            // The campus, headset and aim already use the same fixed world frame.
            building->Projectiles(graphics.DrainBuildingImpacts());
            // Residency, view reach and building geometry all use metres.
            const float campusFarMeters=local.farClipMeters;
            building->Tick(world,local.head,float(std::clamp(dt,0.,.075)),
                campusFarMeters);
            graphics.SetBuildingRevision(building->Revision(),building->Lights());
            auto& selected=building->Select(local.head.p);
            orbit.SetBuilding(&selected);
            if(buildingTour&&!exitInitiated)buildingTour->Before(graphics,building->Pilot(),local.head.p);
            if(!mg2Review&&!building->MudExperiment()&&local.insideSphere==0u)orbit.BuildingContext(local);
            else orbit.ClearBuildingContext();
            if(started)mg2CampusMs=dlssTrace.Elapsed(started);
        }
        frame.orbit=orbit.Display();
        if(buildingTour)frame.orbit.buildingPage=true;
        if(driving90&&vehicles->FreeLeftHand()&&frame.input.focused){
            const auto& left=frame.input.PoseState(actions.handPose,0);
            frame.glovePoses[0]=VrGlovePose(left,0);
            frame.gloveLow[0]=left.positionLow;
        }
        if(!aboard&&(!groundVehicle||(marine&&vehicles->SpxSeated()))){
            for(uint32_t hand=0;hand<HandCount;++hand){
                const auto& grip=frame.input.PoseState(actions.handPose,hand);
                frame.glovePoses[hand]=VrGlovePose(grip,hand);
                frame.gloveLow[hand]=grip.positionLow;
            }
            frame.rightTool=fixedDiagnosticFraming?RightHandTool::Basalt:orbit.EquippedTool();
            if(mappings.EarthInHand()&&!frame.input.pauseFrame){
                mappings.PlaceEarthGloves(frame.glovePoses,frame.gloveLow);
                frame.earthInHand=true;
                frame.rightTool=RightHandTool::Empty;
            }
            if(climbing){mappings.ApplyClimbingGloves(frame.glovePoses);frame.gloveLow={};frame.rightTool=RightHandTool::Empty;}
            if(officePc){
                frame.rightTool=RightHandTool::Empty;
                if(frame.input.officePc.awake&&frame.input.officePc.travel>=.999f&&frame.glovePoses[1]){
                    frame.glovePoses[1]->p=frame.input.officePc.mouseGrip;
                    frame.gloveLow[1]={};
                }
            }
        }
        const bool liveInput=!planetBenchmark&&!automated&&!buildingTour&&!sessionTour&&!sunTest&&!prismTest&&!chokepointTest&&!exitInitiated&&frame.input.focused;
        if(book){
            const auto support=building->GroundHeight(book->Position()).value_or(book->Ground());
            book->Tick(frame.input,liveInput&&!aboard&&!groundVehicle&&!officePc&&!climbing&&frame.headValid,support);
            mappings.SetVehicleInteractionBlocked(book->Held());
            if(book->Held())frame.rightTool=RightHandTool::Empty;
        }
        const bool ignition=shuttle.ConsumeIgnition();
        const bool fresh=hapticStateValid&&liveInput&&frame.input.time>hapticTime&&frame.input.time-hapticTime<.2;
        const double hdt=fresh?frame.input.time-hapticTime:.014;
        const auto both=uint32_t(HandCount);
        auto hap=[&](HA a,uint32_t hand,float amount=1.f){hapticRuntime.Emit(a,hand,amount);};
        if(liveInput){
            if(aboard!=wasAboard)hap(aboard?HA::ShipBoard:HA::ShipLeave,both);
            const bool ready=shuttle.Ready(),light=shuttle.LightingEnabled();
            const auto cruise=shuttle.CruiseState();const bool seek=shuttle.LightbeamActive();
            const auto speed=shuttle.Speed();const auto velocity=shuttle.WorldVelocity();
            float delta[2]{};
            if(aboard){
                for(unsigned i=0;i<ShuttlePilot::PropulsorCount;++i){const auto& load=shuttle.Loads()[i];
                    const float force=float(Vaisseaux::Lunaire::Propulsion.reactor.curve.back().forceN);
                    const float rpm=float(Vaisseaux::Lunaire::Propulsion.fan.maxRpm);
                    std::array<float,3> cur{float(load.forceN.x)/std::max(1.f,force),float(load.forceN.y)/std::max(1.f,force),float(load.rpm)/std::max(1.f,rpm)};
                    const unsigned hand=(i%4)/2;
                    if(fresh&&wasAboard&&ready&&hapticShipReady){
                        const auto& old=hapticLoads[i];
                        const float d=std::hypot(cur[0]-old[0],cur[1]-old[1])+std::abs(cur[2]-old[2]);
                        delta[hand]=std::max(delta[hand],float(d/hdt));
                    }hapticLoads[i]=cur;
                }
                if(fresh&&wasAboard&&ready&&hapticShipReady){
                    for(unsigned hand=0;hand<2;++hand)if(delta[hand]>1.3f)hap(HA::ThrustDelta,hand,std::clamp((delta[hand]-1.3f)/6.f,.12f,1.f));
                    const float accel=float(std::abs(speed-hapticShipSpeed)/hdt);
                    if(accel>3.f)hap(HA::ShipAccel,both,std::clamp((accel-3.f)/12.f,.1f,1.f));
                    if(speed>2.f&&hapticShipSpeed>2.f){const float angle=std::acos(std::clamp(Dot(Unit(velocity),Unit(hapticVelocity)),-1.f,1.f));const float turn=float(angle/hdt);if(turn>1.1f)hap(HA::ShipTurn,both,std::clamp(turn/5.f,.1f,1.f));}
                    if(light!=hapticShipLight)hap(HA::ShipLight,1u);
                    if((cruise==2u)!=(hapticCruise==2u))hap(cruise==2u?HA::TravelOn:HA::TravelOff,both);
                    if(cruise&& !hapticCruise)hap(HA::ShipAssist,both);
                    if(seek!=hapticSeek)hap(HA::SeekTravel,1u);
                }
                for(unsigned hand=0;hand<2;++hand){
                    const auto brake=shuttle.Brake(hand);const bool grip=frame.input.Down(actions.grab,hand);
                    if(fresh&&wasAboard){if(brake>.35f&&hapticBrake[hand]<=.35f)hap(HA::AirBrake,hand,brake);if(grip!=hapticGrip[hand])hap(grip?HA::ShipGrip:HA::ShipRelease,hand);}
                    hapticBrake[hand]=brake;hapticGrip[hand]=grip;
                }
            }
            if(fresh&&wasAboard&&hapticShipReady&&!ready&&aboard)hap(HA::ShipOff,both);
            hapticShipReady=ready;hapticShipLight=light;hapticCruise=cruise;hapticSeek=seek;hapticShipSpeed=speed;hapticVelocity=velocity;
            if(groundVehicle!=hapticVehicle){if(!groundVehicle&&hapticRider.running)hap(HA::VehicleStop,both);hap(groundVehicle?HA::VehicleBoard:HA::VehicleLeave,both);}
            if(vehicles&&groundVehicle){
                const auto s=vehicles->RiderState();const bool bike=vehicles->RiderBike();
                if(fresh&&hapticVehicle){
                    if(s.seated&&!hapticRider.seated)hap(HA::VehicleIgnition,both);
                    if(s.running!=hapticRider.running)hap(s.running?(hapticRider.seated?HA::VehicleRestart:HA::VehicleStart):HA::VehicleStall,both);
                    if(s.gear!=hapticRider.gear)hap(s.gear==1?HA::GearNeutral:!bike&&s.gear==0?HA::GearReverse:s.gear>hapticRider.gear?HA::GearUp:HA::GearDown,both,vehicles->RiderFourTrax()?.56f:1.f);
                    if(s.light!=hapticRider.light)hap(HA::VehicleLight,1u);
                    if(bike){if(s.clutch>.65f&&hapticRider.clutch<=.65f)hap(HA::ClutchIn,0u);
                        if(hapticRider.clutch-s.clutch>.25f&&s.clutch<.3f&&s.gear!=1)hap(HA::ClutchDrop,both,std::clamp(hapticRider.clutch-s.clutch,0.f,1.f));
                        if(s.pitch>.06f&&hapticRider.pitch<=.06f)hap(HA::WheelLift,both);
                        if(s.pitch<.015f&&hapticRider.pitch>.015f)hap(HA::WheelLand,both);
                    }
                    const float acceleration=float((s.speed-hapticRider.speed)/hdt);
                    if(acceleration>2.5f)hap(HA::VehicleAccel,both,std::clamp(acceleration/9.f,.1f,1.f));
                    if(acceleration< -2.5f&&s.brake>.2f)hap(HA::VehicleBrake,both,std::clamp(-acceleration/9.f,.1f,1.f));
                    // A bite through the loader lever, then the full bucket through the chassis.
                    if(s.plowMounted!=hapticRider.plowMounted)hap(HA::ToolSnap,both);
                    if(s.bucketFill>=.05f&&hapticRider.bucketFill<.05f)hap(HA::ToolPush,1u,.76f);
                    if(s.bucketFill>=.97f&&hapticRider.bucketFill<.97f)hap(HA::ToolLimit,both,.85f);
                    if(s.missed&&!hapticRider.missed)hap(HA::Misfire,both);
                    if(s.rpm>7600&&hapticRider.rpm<=7600)hap(HA::Redline,both);
                }
                if(s.running)hap(HA::EngineSteady,both,std::clamp(s.rpm/7800.f,0.f,1.f));
                if(s.seated&&vehicles->Blowing())hap(HA::BercoRumble,both,.76f);
                hapticRider=s;
            }else hapticRider={};
            hapticVehicle=groundVehicle;
            const bool lamp=vehicles&&vehicles->HandLampActive();
            if(fresh&&lamp!=hapticHandLamp)hap(lamp?HA::LampDetach:HA::LampAttach,1u);hapticHandLamp=lamp;
            const bool held=book&&book->Held();
            if(held&&!hapticBook)hap(HA::BookGrab,0u);
            if(book&&book->HapticPageSerial()!=hapticPage)hap(HA::BookPage,1u);
            hapticBook=held;hapticPage=book?book->HapticPageSerial():0;
            const bool gravity=mappings.GravityEnabled();const unsigned posture=mappings.Posture();
            if(fresh&&!aboard&&!groundVehicle){
                if(gravity!=hapticGravity)hap(gravity?HA::GravityOn:HA::GravityOff,0u);
                if(posture!=hapticPosture&&!climbing)hap(HA::Posture,0u);
                if(frame.input.Pressed(actions.recenter))hap(HA::Recenter,0u);
                if(climbing!=hapticClimb)hap(climbing?HA::BranchGrab:HA::BranchRelease,both);
                if(frame.input.Pressed(actions.noclip,1u)&&gravity!=hapticGravity)hap(HA::Noclip,1u);
            }
            if(mappings.ClimbingLanded())hap(HA::Landing,both);
            const auto move=frame.input.Vector(actions.move),turn=frame.input.Vector(actions.turn);
            const bool walkNow=frame.input.controlContext==ControlContext::Pedestrian&&!climbing&&std::hypot(move.x,move.y)>.2f;
            const bool turnNow=frame.input.controlContext==ControlContext::Pedestrian&&!climbing&&std::hypot(turn.x,turn.y)>.2f;
            if(walkNow&&!hapticWalk)hap(HA::Walk,0u);if(turnNow&&!hapticTurn)hap(HA::Turn,1u);hapticWalk=walkNow;hapticTurn=turnNow;
            hapticGravity=gravity;hapticPosture=posture;hapticClimb=climbing;
        }
        hapticStateValid=liveInput;hapticTime=frame.input.time;
        const bool booting=shuttle.AvionicsOn()&&!hadAvionics;
        hadAvionics=shuttle.AvionicsOn();
        if((sessionTraceEnabled||shuttleCalibration)&&(aboard!=wasAboard||ignition)){
            char line[120];
            std::snprintf(line,sizeof(line),"navette_evenement=%s image=%llu\r\n",
                ignition?"allumage":aboard?"embarquement":"sortie",static_cast<unsigned long long>(frame.input.frameId));
            DiagnosticLine(line);
        }
        wasAboard=aboard;
        const auto reversals=shuttle.ConsumeRotorReversals();
        if(officePc||(groundVehicle&&!(marine&&vehicles->SpxSeated()))||(vehicles&&vehicles->HandLampActive()))frame.rightTool=RightHandTool::Empty;
        if(swimming)marine->Gloves(frame,xr);
        if(marine&&!exitInitiated)marine->Effects(frame,world,orbit.DiveLamp(),vehicles->SpxSeated());
        const auto* yard=ActivePlanetSoil?ActivePlanetSoil->YardRegion():nullptr;
        const auto hp=frame.input.head.p;
        const bool atYard=yard&&(WorldPoint{hp.x,hp.y,hp.z}+frame.input.headResidual-yard->anchor).Length()<200.;
        const bool canShovel=atYard&&!frame.input.faunaTravel&&!frame.earthInHand&&planetaryProjector&&liveInput&&!aboard&&!groundVehicle&&!officePc&&!climbing&&
            !orbit.PauseOpen()&&(!vehicles||(!vehicles->Mounted()&&!vehicles->HandLampActive()))&&
            (!book||!book->Held())&&(frame.input.insideSphere==0u||frame.input.insideSphere==Invalid);
        shovel.Input(canShovel,frame.input.Pressed(actions.shuttle,1u),frame.input.Down(actions.shuttle,1u),
                     frame.input.targetDisplayTime);
        if(canShovel&&shovel.Equipped()){
            frame.rightTool=RightHandTool::Empty;
            frame.shotHands[1].fired=false;
            const auto& grip=frame.input.PoseState(actions.handPose,1);
            const auto& aim=frame.input.PoseState(actions.aimPose,1);
            if(grip.tracked&&aim.tracked){
                frame.shovelPose=Pose{grip.pose.p,aim.pose.q};
                if(ActivePlanetSoil){
                    const auto p=grip.pose.p;
                    const auto dir=Unit(TransformDirection({0,0,1.f},Matrix(aim.pose)));
                    const auto low=grip.positionLow;
                    const auto hand=WorldPoint{p.x,p.y,p.z}+WorldPoint{low.x,low.y,low.z};
                    const WorldPoint forward{dir.x,dir.y,dir.z};
                    shovel.Stir(*ActivePlanetSoil,hand,forward,frame.input.targetDisplayTime);
                    if(shovel.Pull(frame.input.Analog(actions.secondary,1u))&&shovel.Use(*ActivePlanetSoil,hand,forward))hap(HA::Projectile,1u,.4f);
                }
                frame.shovelLoaded=shovel.Volume()>0.;
                if(frame.shovelLoaded){
                    const auto rgb=Matter::MatterColor(shovel.Contents());
                    frame.shovelColor={rgb[0],rgb[1],rgb[2]};
                }
            }
        }
        TrackRightTool(frame,actions,!frame.earthInHand&&!mg2Review&&liveInput&&!groundVehicle&&!climbing&&(!book||!book->Held()),betaMode);
        if(soilProjector||planetaryProjector){
            const bool equipped=frame.rightTool==RightHandTool::Scoria;
            if(equipped)frame.soilProjectorMode=orbit.ProjectorMode();
            auto& shot=frame.shotHands[1u];
            const bool held=frame.input.Down(actions.secondary,1u);
            const bool switching=frame.input.Pressed(actions.equipRightTool,1u);
            const bool ready=equipped&&liveInput&&!aboard&&!groundVehicle&&!climbing&&!officePc&&
                (!book||!book->Held())&&frame.toolExit&&shot.aim.tracked&&
                (frame.input.insideSphere==0u||frame.input.insideSphere==Invalid);
            // A held trigger repeats in world time. No catch-up volley when
            // focus returns, while switching, or when boarding the FourTrax.
            if(!held){matterTriggerArmed=true;nextMatterShot=0.;}
            else if(!ready||switching)matterTriggerArmed=false;
            if(held&&ready&&!switching&&matterTriggerArmed){
                const double now=frame.input.worldTime>=0.?frame.input.worldTime:frame.input.time;
                if(now>=nextMatterShot){
                    bool supplied=false;
                    const bool snow=frame.soilProjectorMode==SoilProjectorMode::Snow;
                    if(planetaryProjector&&ActivePlanetSoil){
                        const auto p=frame.toolExit->p;
                        const auto low=frame.toolExitLow;
                        const auto origin=WorldPoint{p.x,p.y,p.z}+WorldPoint{low.x,low.y,low.z};
                        const auto dir=Unit(TransformDirection({0,0,1.f},Matrix(*frame.toolExit)));
                        const auto mode=frame.soilProjectorMode;
                        if(mode>=SoilProjectorMode::Water){
                            const auto tool=mode==SoilProjectorMode::Wall?EarthSoilAdmission::PoolTool::Wall:
                                mode==SoilProjectorMode::Sand?EarthSoilAdmission::PoolTool::Sand:EarthSoilAdmission::PoolTool::Water;
                            supplied=ActivePlanetSoil->UsePoolTool(origin,{dir.x,dir.y,dir.z},tool);
                            if(!supplied&&tool!=EarthSoilAdmission::PoolTool::Wall){
                                Matter::SoilHistory h{};
                                if(tool==EarthSoilAdmission::PoolTool::Water)h.waterFraction=1.;
                                else h.sandFraction=1.;
                                supplied=ActivePlanetSoil->Project(origin,{dir.x,dir.y,dir.z},h);
                            }
                            if(mode==SoilProjectorMode::Wall&&supplied)matterTriggerArmed=false;
                        }else supplied=ActivePlanetSoil->Project(origin,{dir.x,dir.y,dir.z},snow);
                    }else if(auto* target=building->MudAt(frame.toolExit->p)){
                        Matter::SoilHistory material{};
                        if(snow)material.snowFraction=1.;
                        else if(frame.soilProjectorMode==SoilProjectorMode::Water)material.waterFraction=1.;
                        else material.forgivingMudFraction=1.;
                        supplied=target->ProjectMatter(*frame.toolExit,material);
                    }
                    if(supplied)hap(HA::Projectile,1u,.4f);
                    nextMatterShot=now+.20;
                }
            }
            // Never send this source through the spectacle projectile/crater
            // machinery. The destination is the real SoilPatch exclusively.
            // A tracked aim alone schedules Projectile.Laser, even at rest.
            if(equipped)shot={};
        }
        if(frame.input.faunaTravel)frame.glovePoses={};
        if(mg2Review||frame.input.faunaTravel){frame.rightTool=RightHandTool::Empty;frame.laserHeld=false;frame.laserCut=false;frame.shotHands[0].fired=frame.shotHands[1].fired=false;}
        if(liveInput&&frame.rightTool!=hapticTool){if(frame.rightTool==RightHandTool::Basalt)hap(HA::Basalt,1u);else if(frame.rightTool==RightHandTool::Scoria)hap(HA::Scoria,1u);}
        hapticTool=frame.rightTool;
        if(frame.rightTool==RightHandTool::Urban&&building&&UrbanReception()){
            frame.orbit.urbanPage=true;
            // In all early-return paths the trigger still belongs to this tool.
            const bool firing=frame.shotHands[1u].fired;
            const bool placed=UpdateUrbanBuildingTool(frame,*building,world,orbit.UrbanRecipe(),liveInput,scene,urbanTrees);
            if(firing&&liveInput)hap(placed?HA::ToolSet:HA::ToolDenied,1u);
            frame.shotHands[1u].fired=false;
        }else frame.orbit.urbanPage=false;
        if(!mugGun&&liveInput&&frame.shotHands[1u].fired)hap(HA::Projectile,1u);
        if(surfaceSupply&&!exitInitiated){
            const auto p=frame.input.head.p;
            const auto viewer=WorldPoint{p.x,p.y,p.z}+frame.input.headResidual;
            const auto basis=Matrix(frame.input.head);
            const auto axis=[&](XMFLOAT3 v){
                const auto d=TransformDirection(v,basis);
                return WorldPoint{d.x,d.y,d.z};
            };
            approach.forward=axis({0,0,1});
            approach.right=axis({1,0,0});
            approach.up=axis({0,1,0});
            if(ActivePlanetSoil)ActivePlanetSoil->dryingRate=atmosphere.dryCycle;
            const double surfaceTime=frame.input.worldTime>=0.?frame.input.worldTime:frame.input.time;
            frame.input.herdPaused=false;frame.input.lamarActive=false;
            if(wildlife)wildlife->Tick(frame.input,viewer,terrainFocalPixels,liveInput,
                frame.input.controlContext==ControlContext::Pedestrian&&frame.input.Pressed(actions.gravity,0u),
                approach,atmosphere.mg2PixelError);
            if(bison){
                const float pulse=bison->Tick(frame.input,viewer,terrainFocalPixels,liveInput,
                    frame.input.controlContext==ControlContext::Pedestrian&&frame.input.Pressed(actions.gravity,0u),approach,atmosphere.mg2PixelError);
                if(pulse>0.f)hap(HA::RoadImpact,both,pulse);
            }
            // Soil time must stay monotonic when the local animal clock changes
            // regions. X still freezes the physics of the occupied region.
            if(wildlife)faunaSoil.Advance(surfaceTime,liveInput&&!frame.input.herdPaused,false);
            surfaceSupply->Advance(graphics,world,viewer,wildlife?faunaSoil.seconds:bison?frame.input.herdTime:surfaceTime,
                terrainFocalPixels/atmosphere.mg2PixelError,double(frame.displayPeriod)*1.e-9,approach,frame.input.faunaStation,frame.input.faunaDestination);
        }
        if(receptionContent&&!exitInitiated){
            const auto p=frame.input.head.p;
            receptionContent->Advance(world,WorldPoint{p.x,p.y,p.z}+frame.input.headResidual);
            receptionContent->Connections(world,*building,scene,urbanTrees);
        }
        if(mugGun){
            mugGun->Tick(graphics,*building,frame.input.worldTime>=0.?frame.input.worldTime:frame.input.time);
            auto& shot=frame.shotHands[1u];
            if(shot.fired){
                if(frame.input.insideSphere==0u||frame.input.insideSphere==Invalid){
                    mugGun->Shoot(graphics,shot.aim.pose,frame.input.solarTime);hap(HA::Mug,1u);
                }
                shot.fired=false;
            }
        }
        bool laserContact=false;
        laser.Prepare(frame,betaMode);
        if(streetLamp)streetLamp->Tick(graphics,frame.input.worldTime>=0.?frame.input.worldTime:frame.input.time);
        if(building&&campusActive&&liveInput&&frame.basaltRay&&frame.laserHeld&&
           (frame.input.insideSphere==0u||frame.input.insideSphere==Invalid)){
            if(streetLamp&&frame.toolExit&&streetLamp->Laser(*frame.basaltRay,*frame.toolExit,frame.input.solarTime)){
                building->EndLaser();
                laserContact=true;frame.laserCut=false;
                laser.EndGpuSweep();
            }else if(betaMode){
                laserContact=building->LaserAll(*frame.basaltRay,frame.input.solarTime);
            }else if(building->Laser(*frame.basaltRay,frame.input.solarTime)){
                laserContact=true;frame.laserCut=false;
                laser.EndGpuSweep();
            }
        }else{
            if(streetLamp)streetLamp->EndLaser();
            if(building)building->EndLaser();
        }
        if(laserContact!=hapticLaser)hap(laserContact?HA::LaserEnter:HA::LaserExit,1u);
        if(laserContact)hap(HA::LaserCutting,1u);
        hapticLaser=laserContact;
        if(!automated&&!exitInitiated&&!sessionTour&&!prismTest&&!chokepointTest){
            const bool pageUp=(GetAsyncKeyState(VK_PRIOR)&0x8000)!=0;
            const bool pageDown=(GetAsyncKeyState(VK_NEXT)&0x8000)!=0;
            if(building&&scene.solarSystem){
                // TERR-01: the permanent square never grows.
                if(frame.input.focused)scaleStep=-int(pageDown&&!pageDownHeld);
            }else if(frame.input.focused)scaleStep=int(pageUp&&!pageUpHeld)-int(pageDown&&!pageDownHeld);
            pageUpHeld=pageUp;
            pageDownHeld=pageDown;
            if(liveInput&&(frame.input.Pressed(actions.capture)||frame.input.Pressed(actions.next))){
                liveCapture.Queue();
                if(mg2Review)DiagnosticLine("capture_live=queued\r\n");
            }
            handleMenu(frame.input);
        }
        if(feedback&&!automated)feedback->Tick(xr,frame.input);
        if(feedback&&!automated){
            feedback->UpdateShuttle(xr,shuttle,frame.input,aboard&&liveInput,booting,ignition,reversals);
            if(atmosphere.organicPortalEnabled)organicMembraneHands.Update(frame,atmosphere.organicRippleDuration,*feedback,xr,
                liveInput&&!aboard&&!groundVehicle&&!climbing&&frame.headValid);
            if(!scene.solarSystem){
                const auto owner=NearestSpectacle(frame.input.head.p,sphereCount,frame.input.solarTime);
                auto local=owner==0u?atmosphere:city;
                local.center=SolarSceneCenter(owner,frame.input.solarTime);
                local.radius=SolarSceneRadius(owner,frame.input.solarTime);
                frame.membraneHandSphere=owner;
                membraneHands[owner].Update(frame,local,*feedback,xr,liveInput&&!aboard);
            }
        }
        if(!sessionTour&&!prismTest)if(const auto saved=liveCapture.Poll()){
            if(*saved){
                if(mg2Review)DiagnosticLine("capture_live=saved\r\n");
                if(feedback&&!exitInitiated)
                    feedback->Emit(xr,frame.input.head,{FeedbackCue::CaptureSaved,0u,frame.input.time,frame.input.frameId});
            }else DiagnosticLine("capture_live=echec_ecriture\r\n");
        }
        hapticToolEvents();hapticRuntime.Tick(xr);
        const double tourTime=mappings.SessionTourElapsed();
        if(sessionTour&&!exitInitiated&&tourCheckpoint<SessionTourCaptureTimes.size()&&tourTime>=SessionTourCaptureTimes[tourCheckpoint]*(sessionTourDuration/SessionTourSeconds)){
            char line[256];
            std::snprintf(line,sizeof(line),"tour_seconde=%.3f image=%llu sphere=%u xyz=%.5f,%.5f,%.5f\r\n",
                tourTime,static_cast<unsigned long long>(frame.input.frameId),frame.input.insideSphere,
                frame.input.head.p.x,frame.input.head.p.y,frame.input.head.p.z);
            DiagnosticLine(line);
            ++tourCheckpoint;
        }
        const bool captureLoopFrame=automatedDlss&&dlssLoop.CaptureReady()&&!diagnostic.attempted&&!exitInitiated;
        const auto* captureView=fixedDiagnosticFraming&&captureLoopFrame?&OasisDiagnosticView:nullptr;
        if(captureView){
            frame.input.head=OasisDiagnosticHead();
            ++frame.input.trackingRevision;
        }
        if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Prepare);
        if(terrTest&&!exitInitiated&&!finishCapture){
            terrFlora->Update(world,*building,frame.input.head.p,frame.input.farClipMeters,terrPhases[terrPhase].flora,terrPhases[terrPhase].fruit);
            if(!campusActive&&world.Count()!=1u+terrFlora->Routes())Fail("TERR benchmark ground/flora route isolation");
        }
        // Collective source routes do not follow the player; MG2 owns the cut.
        if(betaMode&&!mg2Review&&!exitInitiated&&ReceptionHasPlants()){
            const auto mg2=graphics.GetMg2ClusterStatus();
            const auto renderState=graphics.GetRenderingState();
            terrFlora->UpdateFreeplay(world,*building,frame.input.head.p,mg2.floraRevision,
                mg2.meshes!=0u&&renderState.dxrEnabled);
            orbit.SetFloraStatus(terrFlora->FloraStatus(),terrFlora->ConsumeAppliedMark());
        }
        if(betaMode&&EarthFreeRoam()&&scene.forestPopulation){
            const bool manual=canShovel&&!shovel.Equipped();
            const bool basalt=manual&&frame.rightTool==RightHandTool::Basalt;
            const bool ignite=manual&&(GetAsyncKeyState('I')&0x8000)!=0;
            const bool wind=manual&&(GetAsyncKeyState('K')&0x8000)!=0;
            const auto* laserTip=basalt&&frame.laserHeld&&frame.toolExit?&*frame.toolExit:nullptr;
            // A tour chord consumes the trigger before it can change the wind.
            if(!basalt)windTrigger=false;
            else if(frame.input.Pressed(actions.primary,0u))windTrigger=true;
            const bool released=windTrigger&&!frame.input.Down(actions.primary,0u);
            const bool toggleWind=(wind&&!windKey)||released;
            if(released)windTrigger=false;
            if(fireTrial.update(scene,frame.input,laserTip,BetaBasaltReachMeters,ignite&&!fireKey,toggleWind))
                hap(HA::Basalt,1u);
            fireKey=ignite;windKey=wind;
        }
        if(building&&scene.solarSystem)building->AtmosphereContext(frame.input,betaMode);
        if(betaMode){
            const auto* gt=vehicles?vehicles->RiderGT():nullptr;
            const int gtWeather=gt?gt->Dashboard().state[GT94::Weather]:0;
            if(gt){
                if(!beforeGT)beforeGT=std::array<float,3>{atmosphere.skyMode,atmosphere.weatherRain,atmosphere.weatherSnow};
                constexpr float modes[]={0.f,4.f,1.f,2.f,3.f};
                atmosphere.skyMode=modes[gt->Dashboard().state[GT94::Clock]];
                atmosphere.weatherSnow=gtWeather==2?1.f:0.f;
                atmosphere.weatherRain=gtWeather==1||gtWeather==3?1.f:0.f;
            }else if(beforeGT){
                atmosphere.skyMode=(*beforeGT)[0];atmosphere.weatherRain=(*beforeGT)[1];atmosphere.weatherSnow=(*beforeGT)[2];
                beforeGT.reset();
            }
            // Only the analytic light uses this clock; leave vehicle and world time alone.
            if(frame.input.solarTime>=0.){
                const double source=frame.input.solarTime,period=BetaSkyPeriod;
                const auto phaseSeconds=[&](float hour){return std::fmod((double(hour)+12.)*period/24.,period);};
                const int mode=std::clamp(int(std::lround(atmosphere.skyMode)),0,4);
                if(!skyClockInitialized){
                    cycleSkyClock=phaseSeconds(atmosphere.skyHour);
                    skyClock=cycleSkyClock;skyClockInitialized=true;
                }else if(std::abs(atmosphere.skyHour-previousSkyHour)>.0001f){
                    cycleSkyClock=phaseSeconds(atmosphere.skyHour);
                    skyClock=cycleSkyClock;
                    if(mode>=1&&mode<=3)atmosphere.skyMode=4.f;
                }else if(mode==0&&previousSkyMode==0.f&&source>=previousSkySource){
                    cycleSkyClock=std::fmod(cycleSkyClock+(source-previousSkySource)*double(atmosphere.skyCycle),period);
                }
                const int effectiveMode=std::clamp(int(std::lround(atmosphere.skyMode)),0,4);
                if(effectiveMode==0)skyClock=cycleSkyClock;
                else if(effectiveMode==1)skyClock=0.;
                else if(effectiveMode==2||effectiveMode==3)skyClock=period*.5;
                previousSkyMode=atmosphere.skyMode;
                previousSkySource=source;
                frame.input.skyTime=skyClock;
                frame.input.skyMoonless=effectiveMode==3;
                atmosphere.skyHour=float(std::fmod(12.+24.*skyClock/period,24.));
                previousSkyHour=atmosphere.skyHour;
            }
            const double now=frame.input.worldTime>=0.?frame.input.worldTime:frame.input.time;
            if(!weatherEpoch&&now>0.)weatherEpoch=now;
            frame.input.weatherTime=weatherEpoch?std::max(0.,now-*weatherEpoch):0.;
            const double weatherDt=std::max(0.,frame.input.weatherTime-previousRainClock);
            const double rainDt=std::min(weatherDt,.1);
            previousRainClock=frame.input.weatherTime;
            biology.Advance(weatherDt,atmosphere.faunaCycle,atmosphere.floraCycle,atmosphere.seasonCycle);
            frame.input.faunaTime=(frame.input.lamarActive||SweniFrame().contains(WorldPoint{frame.input.head.p.x,frame.input.head.p.y,frame.input.head.p.z}+frame.input.headResidual-building->Territory().Body().center,820.))?frame.input.herdTime:biology.fauna;
            frame.input.floraTime=biology.flora;
            frame.input.cropDormancy=float(biology.Dormancy());
            // Integrate only the storm envelope clock: changing speed does not jump
            // its phase or change the movement/wiper/audio sampling clocks.
            weatherIntensityClock+=weatherDt*double(atmosphere.weatherCycle);
            frame.input.weatherPhysicalIntensity=mg2Review?0.f:Weather::EffectiveIntensity(atmosphere.weatherIntensity,weatherIntensityClock);
            const auto eyePoint=frame.input.head.p;
            const float altitude=frame.input.earthSurface?frame.input.radialAir.w:float(building->Territory().Body().Altitude(
                WorldPoint{eyePoint.x,eyePoint.y,eyePoint.z}+frame.input.headResidual));
            const bool clear=mg2Review||(gt?gtWeather==0:(frame.input.earthBareTerrain));
            if(gt&&!clear)frame.input.weatherPhysicalIntensity=gtWeather==3?2.f:.9f;
            frame.input.earthGust=0.f;
            if(frame.input.earthBarrenKind&&!mg2Review){
                const auto g=EarthGust::At(frame.input.weatherTime,frame.input.earthBarrenKind);
                const auto radial=frame.input.radialAir;
                const WorldPoint up{radial.x,radial.y,radial.z};
                const auto east=EarthGeo::LongitudeEast(EarthGeo::Geographic(up).lon);
                const WorldPoint north{east.y*up.z-east.z*up.y,east.z*up.x-east.x*up.z,east.x*up.y-east.y*up.x};
                const auto wind=east*std::cos(g.angle)+north*std::sin(g.angle);
                frame.input.earthGust=g.gain*std::clamp((18.f-altitude)/12.f,0.f,1.f);
                frame.input.earthGustPhase=g.phase;
                frame.input.earthGustDirection={float(wind.x),float(wind.y),float(wind.z)};
            }
            frame.input.weatherStorm=clear?0.f:Weather::Storm(altitude);
            frame.input.weatherRainEffective=clear?0.f:Weather::Rain(atmosphere.weatherRain,altitude);
            if(clear)frame.input.weatherPhysicalIntensity=0.f;
            shuttle.SetFlightWeather(building->Territory().Body(),frame.input.weatherPhysicalIntensity,clear?0.f:atmosphere.weatherRain,frame.input.weatherTime);
            const auto meanWind=Weather::MeanWind(frame.input.weatherPhysicalIntensity,frame.input.weatherTime)*Weather::WindScale(altitude);
            weatherDriftX+=double(meanWind.x)*rainDt;
            weatherDriftZ+=double(meanWind.z)*rainDt;
            frame.input.weatherDrift={float(weatherDriftX),0.f,float(weatherDriftZ)};
            // Four real canopy hits initiate the existing wiper animation.
            frame.input.shuttleRainPhase=shuttle.Active()?shuttle.RainPhase():0.f;
            if(!FirstPlanetReception&&!mg2Review&&!exitInitiated)terrFlora->UpdateFireflyFlights(frame.input,world,*building);
            if(weatherAudio)weatherAudio->Update(frame.input,atmosphere,*terrFlora,*building,!exitInitiated,
                marine?marine->WhalePosition():std::optional<WorldPoint>{},
                marine?marine->HandWash():std::array<float,2>{});
            // Ownership starts with the first grip, not with a valid running
            // flight pose. Publish rotor wash only from a seated running craft.
            frame.input.shuttleWashAxis={};
            frame.input.shuttleWash={};
            if(shuttle.Active()&&shuttle.SeatReached()&&shuttle.Ready()&&shuttle.HasValidWorldPose()){
                const auto root=shuttle.ModelToWorld();
                const auto axis=Unit(TransformDirection({0,1,0},root));
                const auto finite=[](XMFLOAT3 p){
                    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
                };
                bool anyRunning=false;
                if(finite(axis)&&Dot(axis,axis)>.5f){
                    for(unsigned i=0;i<4;++i){
                        const auto& mount=Vaisseaux::Lunaire::Mounts[4u+i];
                        const auto p=TransformPoint({float(mount.positionMetres.x),float(mount.positionMetres.z),float(mount.positionMetres.y)},root);
                        const float rpm=float(shuttle.Loads()[4u+i].rpm/3850.);
                        if(!finite(p)||!std::isfinite(rpm)||rpm<=0.f)continue;
                        frame.input.shuttleWash[i]={p.x,p.y,p.z,std::clamp(rpm,0.f,1.f)};
                        anyRunning=true;
                    }
                }
                if(anyRunning)frame.input.shuttleWashAxis={axis.x,axis.y,axis.z,1.f};
            }
        }
        if(building&&scene.solarSystem&&!automated&&!buildingTour&&!sessionTour&&!sunTest&&!prismTest&&!targetMode){
            const float residencyReach=frame.input.farClipMeters;
            frame.input.farClipMeters=building->OpticalFarMeters(frame.input.head.p,residencyReach);
            if(frame.input.farClipMeters!=lastOpticalFar){
                char line[192];std::snprintf(line,sizeof(line),"terr_optical far_m=%.0f residency_input_m=%.0f extents=%u\r\n",
                    frame.input.farClipMeters,residencyReach,LodExtents);DiagnosticLine(line);
                lastOpticalFar=frame.input.farClipMeters;
            }
        }
        world.SetViewer(frame.input.head.p.x,frame.input.head.p.z);
        if(materialRevision!=materialProfiles.Revision()){
            graphics.SetMaterialTuning(materialProfiles.Values());
            materialRevision=materialProfiles.Revision();
        }
        started=stamp();
        frame.headLockedDiagnostic=frame.input.faunaTravel||planetBenchmark||sphereDiagnostic||buildingTour.has_value()||sunTest||sessionTour||prismTest||chokepointTest;
        frame.captureOnly=captureView!=nullptr;
        if(building&&betaMode&&PlanetComposition==ReceptionComposition::Full){
            const bool humans=!automated&&!mg2Review&&!frame.headLockedDiagnostic&&campusActive&&
                (UrbanReception()||(!FirstPlanetReception&&profile.Effective(OrbitFeature::HumanGhosts).value_or(0.f)>.5f));
            const bool night=atmosphere.skyHour<6.f||atmosphere.skyHour>=18.f;
            if(building->TickGhosts(world,frame.input.head.p,humans,night&&!UrbanReception(),profileFolder/"ghost-clock.txt",worldPauseOffset))graphics.SetBuildingRevision(building->Revision(),building->Lights());
        }
        if(betaMode)lastWorldInput=frame.input;
        if(building&&!exitInitiated&&building->MudExperiment()){
            const double now=frame.input.worldTime>=0.?frame.input.worldTime:frame.input.time;
            const double elapsed=previousMatterTime>0.?std::max(0.,now-previousMatterTime):0.;
            previousMatterTime=now;
            // Flight follows elapsed world time, not the headset refresh period.
            for(auto* mud:building->MudSites()){
                mud->SetCohesionScale(atmosphere.soilCohesion);
                mud->Tick(graphics,world,elapsed,frame.input.head.p);
            }
        }
        // Read the key even outside the vehicle so stale presses cannot
        // toggle the camera on the next boarding. The raw-input sink works
        // while the headset owns focus; poll when registration failed.
        unsigned viewPresses=bigRedViewPresses.exchange(0u,std::memory_order_relaxed);
        if(!continentRawKeyboard){
            const bool down=(GetAsyncKeyState('V')&0x8000)!=0;
            if(down&&!bigRedViewFallbackHeld)++viewPresses;
            bigRedViewFallbackHeld=down;
        }
        const auto observationFocus=groundVehicle&&vehicles&&!automated&&!exitInitiated
            ?vehicles->BigRedObservationFocus():std::optional<WorldPoint>{};
        if(observationFocus&&frame.input.focused&&frame.headValid&&!frame.headLockedDiagnostic&&!captureView){
            if((viewPresses&1u)||frame.input.Pressed(actions.noclip,1u))
                bigRedThirdPerson=!bigRedThirdPerson;
            else vehicles->WheelView(bigRedThirdPerson);
            if(auto* gt=vehicles->RiderGT())gt->Exterior(bigRedThirdPerson);
            if(auto* truck=vehicles->RiderTruck())truck->Exterior(bigRedThirdPerson);
            vehicles->ExternalView(bigRedThirdPerson);
            if(bigRedThirdPerson){
                const auto held=[](int key){return (GetAsyncKeyState(key)&0x8000)!=0;};
                const float step=1.35f*float(std::clamp(double(frame.displayPeriod)*1.e-9,0.,.05));
                auto stick=(driving90||vehicles->RiderTour())?frame.input.Vector(actions.turn):
                    EarthFreeRoam()?vehicles->ObservationStick(frame.input):XMFLOAT2{};
                if(vehicles->RiderFourTrax()){
                    const auto look=frame.input.Vector(actions.turn);
                    if(std::abs(look.x)>.2f||std::abs(look.y)>.2f)stick=look;
                }
                const auto axis=[](float v){return std::abs(v)>.2f?v:0.f;};
                bigRedOrbitYaw=std::remainder(bigRedOrbitYaw+
                    step*(float(int(held(VK_RIGHT))-int(held(VK_LEFT)))+axis(stick.x)),6.283185307f);
                bigRedOrbitPitch=std::clamp(bigRedOrbitPitch+
                    step*(float(int(held(VK_UP))-int(held(VK_DOWN)))+axis(stick.y)),.05f,1.35f);
                const auto up=EarthFreeRoam()?building->Territory().Body().Up(*observationFocus):WorldPoint{0,1,0};
                const auto cross=[](WorldPoint a,WorldPoint b){return WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
                auto right=EarthFreeRoam()?EarthGeo::LongitudeEast(EarthGeo::Geographic(up).lon):WorldPoint{1,0,0};
                if(driving90)right=vehicles->AdventureRight();
                right=right*(1./right.Length());
                const auto forward=cross(right,up);
                const float distance=driving90?5.4f:vehicles->RiderTruck()?9.f:4.5f;
                const float horizontal=distance*std::cos(bigRedOrbitPitch);
                float orbitHeading=bigRedOrbitYaw;
                if(vehicles->RiderTruck()||vehicles->RiderGT()){
                    const auto heading=vehicles->RiderTruck()?vehicles->RiderTruck()->Heading():vehicles->RiderGT()->Heading();
                    orbitHeading-=float(std::atan2(EarthGeo::Dot(heading,right),EarthGeo::Dot(heading,forward)));
                }
                const auto offset=right*(horizontal*std::sin(orbitHeading))+up*(distance*std::sin(bigRedOrbitPitch))-forward*(horizontal*std::cos(orbitHeading));
                const auto center=driving90?*observationFocus+right*.392+forward*.239-up*.70:*observationFocus-up*.65;
                const auto eye=center+offset;
                const auto view=XMMatrixLookAtLH(XMVectorZero(),
                    XMVectorSet(float(-offset.x),float(-offset.y),float(-offset.z),1.f),
                    XMVectorSet(float(up.x),float(up.y),float(up.z),0.f));
                if(!observationHeadAnchor)observationHeadAnchor=frame.stableHead;
                auto tracking=XMMatrixInverse(nullptr,Matrix(*observationHeadAnchor))*XMMatrixInverse(nullptr,view);
                const auto relative=tracking.r[3];
                const auto exact=eye+WorldPoint{XMVectorGetX(relative),XMVectorGetY(relative),XMVectorGetZ(relative)};
                const XMFLOAT3 rounded{float(exact.x),float(exact.y),float(exact.z)};
                tracking.r[3]=XMVectorSet(rounded.x,rounded.y,rounded.z,1.f);
                frame.input.trackingResidual=exact-WorldPoint{rounded.x,rounded.y,rounded.z};
                frame.observationTracking.emplace();
                XMStoreFloat4x4(&*frame.observationTracking,tracking);
                frame.input.head=FromMatrix(Matrix(frame.stableHead)*tracking);
                const auto localHead=TransformDirection(frame.stableHead.p,tracking);
                const auto worldHead=exact+WorldPoint{localHead.x,localHead.y,localHead.z};
                frame.input.headResidual=worldHead-WorldPoint{frame.input.head.p.x,frame.input.head.p.y,frame.input.head.p.z};
            }else observationHeadAnchor.reset();
        }else observationHeadAnchor.reset();
        timing.prepared=frame.render&&graphics.Prepare(frame.input);
        if(frame.render&&!timing.prepared)frame.presentationFailure=XRFrameFailure::Prepare;
        timing.ms[DlssDiagnosticCapture::Prepare]=dlssTrace.Elapsed(started);
        if(rtxTimeline)RtxCpuSpan("Graphics.Prepare",frame.input.frameId,started);
        if(timing.prepared){
            started=stamp();
            if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Acquire);
            xr.LocateLate(frame,captureView);
            // BeginFrame clears fov. Cache the last tracked stereo envelope
            // for the next early terrain update, never a capture override.
            if(surfaceSupply&&frame.tracked&&!captureView&&frame.viewCount){
                // Globe framing uses the shared field. Streaming still uses
                // the full union of both eyes below, including the periphery.
                if(EarthFreeRoam())mappings.SetEarthFov(frame.fov,frame.viewCount);
                EarthApproach next{};
                double focal=0.;
                for(uint32_t eye=0;eye<frame.viewCount;++eye){
                    const auto& f=frame.fov[eye];
                    const double width=std::tan(double(f.angleRight))-std::tan(double(f.angleLeft));
                    const double height=std::tan(double(f.angleUp))-std::tan(double(f.angleDown));
                    if(!(width>0.&&height>0.))continue;
                    focal=std::max({focal,xr.Width()/width,xr.Height()/height});
                    next.left=std::min(next.left,std::tan(double(f.angleLeft)));
                    next.rightEdge=std::max(next.rightEdge,std::tan(double(f.angleRight)));
                    next.bottom=std::min(next.bottom,std::tan(double(f.angleDown)));
                    next.top=std::max(next.top,std::tan(double(f.angleUp)));
                }
                if(focal>0.&&std::isfinite(focal)){
                    approach=next;
                    terrainFocalPixels=focal;
                }
            }
            if(!frame.tracked)frame.presentationFailure=XRFrameFailure::Tracking;
            if(targetMode)frame.targetOrigin=TargetCalibration::Ruler(building->Pilot());
            if(calibration)calibration->ApplyView(frame);
            const bool acquired=frame.tracked&&xr.AcquireSwapchains(frame);
            timing.ms[DlssDiagnosticCapture::Acquire]=dlssTrace.Elapsed(started);
            if(rtxTimeline)RtxCpuSpan("XR.LocateAcquire",frame.input.frameId,started);
            if(acquired){
                if(!planetBenchmark&&!mg2Review&&!sunTest&&!routeTest&&!benchTest&&!sessionTour&&!buildingTour&&(!automated||captureLoopFrame||
                    (calibration&&calibration->CaptureReady()))&&!exitInitiated)
                    diagnostic.BeforeRender(graphics,automated,diagnostic.mg2&&building&&
                        frame.input.insideSphere==0u&&building->ResidentWorktops()>0u);
                if((feedback||mg2Review)&&!sessionTour&&!prismTest&&!automated&&!exitInitiated)liveCapture.Prepare(graphics);
                started=stamp();
                if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Render);
                if(sessionTraceEnabled&&!sessionTour&&!routeTest&&!benchTest)cutTrace.Collect(graphics);
                const auto orbitRenderStart=orbitTelemetry?QpcCounter():0;
                graphics.SetForestSpomTargets(mappings.ForestSpomTargets());
                graphics.Render(frame);
                if(orbitRenderStart)orbitRenderCpuMs=float(1000.*QpcSeconds(QpcCounter()-orbitRenderStart));
                if(betaMode&&frame.submitted&&betaBootstrapCompleted<BetaBootstrapFrames){
                    graphics.WaitBootstrapFrame();
                    ++betaBootstrapCompleted;
                }
                if(sessionTraceEnabled&&!sessionTour&&!routeTest&&!benchTest)sessionTrace.LogDepthMode(graphics);
                if((feedback||mg2Review)&&!sessionTour&&!prismTest&&!automated)liveCapture.Submitted(graphics);
                timing.ms[DlssDiagnosticCapture::Render]=dlssTrace.Elapsed(started);
                if(rtxTimeline)RtxCpuSpan("Graphics.Render",frame.input.frameId,started);
            }
        }
        started=stamp();
        if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Submit);
        xr.EndFrame(frame);
        if(EmptyCostEnabled())RtxCpuSpan("XR.EndFrame.native",frame.input.frameId,started);
        if(frame.submitted&&frame.tracked&&!frame.captureOnly)orbit.ObserveImmersion(frame.immersionObservation);
        const auto spectatorStart=EmptyCostEnabled()?QpcCounter():0;
        graphics.PresentSpectator(frame.submitted);
        if(EmptyCostEnabled())RtxCpuSpan("Graphics.PresentSpectator",frame.input.frameId,spectatorStart);
        if(rtxTimeline)RtxCpuSpan("XR.EndFrame",frame.input.frameId,started);
        if(startupXrTrace){
            char line[192];
            std::snprintf(line,sizeof(line),"xr_startup_end xr=%llu prepared=%u submitted=%u\r\n",
                static_cast<unsigned long long>(frame.input.frameId),unsigned(timing.prepared),unsigned(frame.submitted));
            DiagnosticLine(line);
        }
        if(sessionTour&&!exitInitiated){
            sessionTrace.LoopSubmitted(frame,QpcCounter(),tourTime);
            if(frame.ready&&frame.tracked&&frame.submitted&&!frame.captureOnly)
                frameSeen.store(true,std::memory_order_release);
        }
        laser.Submitted(frame);
        if(sessionTour&&sessionTraceEnabled)sessionTrace.LogDepthMode(graphics);
        timing.ms[DlssDiagnosticCapture::End]=dlssTrace.Elapsed(started);
        timing.submitted=frame.submitted;
        if(orbitTelemetry)orbit.RecordFrame(graphics,frame,orbitRenderCpuMs,world.Count());
        {
            if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Options);
            const auto before=dlssTrace.enabled||automatedDlss?graphics.GetDlssDiagnostic():DlssDiagnosticState{};
            started=stamp();
            if(automatedDlss&&!exitInitiated){
                dlssLoop.Update(graphics,frame.submitted,before);
                if(dlssLoop.CaptureReady())diagnostic.dlssLoopCompleted=dlssLoop.activeFrame;
            }
            if(!sessionTour&&!sunTest&&!prismTest&&!sphereDiagnostic&&(!automatedDlss||dlssLoop.phase!=DlssLoop::Phase::Native))
                graphics.UpdateDlss(scaleStep);
            if(microDiagnostic&&!prismTest){
                std::array<OpticalDiagnosticSample,6> samples{};
                const auto count=graphics.ReadOpticalDiagnostics(samples);
                for(size_t k=0;k<count;++k){
                    const auto& s=samples[k];char line[256];
                    std::snprintf(line,sizeof(line),"micro_sample=%llu contributions=%llu rays=%llu nonopaque=%llu blocked=%llu sample_1_per_256=1\r\n",
                        static_cast<unsigned long long>(s.frame),static_cast<unsigned long long>(s.counts[38]),
                        static_cast<unsigned long long>(s.counts[39]),static_cast<unsigned long long>(s.counts[40]),static_cast<unsigned long long>(s.counts[41]));
                    DiagnosticLine(line);
                }
            }
            if(vehicles){orbit.SetBigRedTelemetry(vehicles->BigRedState());}
            if(!sessionTour&&!sunTest&&!prismTest&&!sphereDiagnostic&&!exitInitiated&&!orbit.Apply(graphics,atmosphere))DiagnosticLine("orbit_profil=echec_ecriture\r\n");
            if(reviewTraceEnabled){
                timing.ms[DlssDiagnosticCapture::Update]=dlssTrace.Elapsed(started);
                reviewTrace.Record(graphics,frame,timing,atmosphere.mg2PixelError,betaBootstrapCompleted);
            }
            if(dlssTrace.enabled||sessionTraceEnabled){
                timing.ms[DlssDiagnosticCapture::Update]=dlssTrace.Elapsed(started);
                const auto state=(lodTest||benchTest)?DlssDiagnosticState{}:graphics.GetDlssDiagnostic();
                if(dlssTrace.enabled)dlssTrace.Record(timing,before,state,frame.input.frameId);
                if(sessionTraceEnabled&&!sunTest&&!routeTest&&!benchTest){
            
                    const auto metrics=graphics.GetMetrics();
                    sessionTrace.Record(timing,state,metrics,frame.input.frameId,graphics,frame.viewCount,
                        shuttleAssets?&shuttle:nullptr,double(frame.displayPeriod)*1.e-6);
                    if(diagnostic.mg2&&building)mg2Trace.Record(graphics,frame,timing,metrics,*building,world,mg2CampusMs);
                }
                if(!dlssTrace.enabled&&!sessionTraceEnabled)graphics.SetDlssDiagnostic(false);
            }
        }
        if(calibration&&!exitInitiated){
            calibration->Record(frame,timing.ms[DlssDiagnosticCapture::Prepare]+timing.ms[DlssDiagnosticCapture::Render]);
            calibration->Collect(graphics);
        }
        // Hold the initial position until startup has stopped blocking.
        // The regular benchmark clocks and all measured phase transitions
        // remain unmodified once this one-way gate opens.
        if((benchTest||routeTest||planetBenchmark||sessionTour)&&!benchmarkStartup.ready&&!exitInitiated){
            const bool submitted=frame.submitted&&!frame.captureOnly&&
                (!betaMode||betaBootstrapCompleted>=BetaBootstrapFrames);
            if(benchmarkStartup.Observe(QpcCounter(),submitted,planetBenchmark?12.:6.))
                DiagnosticLine("benchmark_startup_ready\r\n");
        }
        if(frame.submitted&&sessionTour&&benchmarkStartup.ready)mappings.StartSessionTour();
        if(frame.submitted)
            navigation={frame.input.head,true,frame.input.insideSphere!=Invalid};
        if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Capture);
        if(benchTest){
            if(chokepointTest)collectChokepointGpu();
            sessionFrame.store(frame.input.frameId,std::memory_order_relaxed);
            const bool submitted=frame.ready&&frame.tracked&&frame.submitted&&!frame.captureOnly;
            const auto now=QpcCounter();
            if(submitted){
                frameSeen.store(true,std::memory_order_release);
                if(!benchOrigin&&benchmarkStartup.ready){benchOrigin=now;benchStart=frame.input.head.p;if(chokepointTest)mappings.StartChokepoint(now);}
            }
            if(benchOrigin&&!exitInitiated&&!finishCapture){
                const double elapsed=QpcSeconds(now-benchOrigin);
                const bool measuring=elapsed>=BenchWarmupSeconds&&elapsed<BenchWarmupSeconds+benchMeasureSeconds;
                mappings.SetBenchmarkForward(!chokepointTest&&benchGround&&measuring);
                const double interval=submitted&&benchLastSubmit?1000.*QpcSeconds(now-benchLastSubmit):-1.;
                if(submitted)benchLastSubmit=now;
                if(measuring){++benchAttempts;if(submitted){++benchSubmitted;if(terrTest)terrObserved|=1u<<terrPhase;}}
                const auto& head=frame.input.head;
                char line[768];
                std::snprintf(line,sizeof(line),
                    "bench_image=%llu elapsed_s=%.6f measure=%u wanted=%u prepared=%u submitted=%u interval_ms=%.4f prep_ms=%.3f render_ms=%.3f head_x=%.6f head_y=%.6f head_z=%.6f head_qx=%.6f head_qy=%.6f head_qz=%.6f head_qw=%.6f camera_tiles=%u camera_instances=%u mg2_pages=%u mg2_clusters=%u mg2_triangles=%u mg2_failure=%u command_m=%.4f\r\n",
                    static_cast<unsigned long long>(frame.input.frameId),elapsed,unsigned(measuring),
                    unsigned(timing.wanted),unsigned(timing.prepared),unsigned(submitted),interval,
                    timing.ms[DlssDiagnosticCapture::Prepare],timing.ms[DlssDiagnosticCapture::Render],
                    head.p.x,head.p.y,head.p.z,head.q.x,head.q.y,head.q.z,head.q.w,
                    frame.cameraTiles,frame.cameraInstances,frame.forestPages,frame.forestClusters,
                    frame.forestTriangles,unsigned(frame.forestRequestFailed),mappings.BenchmarkCommanded());
                DiagnosticLine(line);
                if(chokepointTest){
                    std::snprintf(line,sizeof(line),"chokepoint_image=%llu distance_m=%.6f campus=%u plant_routes=%llu resident_slots=%llu\r\n",static_cast<unsigned long long>(frame.input.frameId),double(chokepointFacadeZ-head.p.z),unsigned(campusActive),static_cast<unsigned long long>(terrFlora->Routes()),static_cast<unsigned long long>(world.Resident().ResidentSlotCount()));
                    DiagnosticLine(line);
                }
                if(terrTest&&submitted&&int(elapsed)!=benchLastSecond){
                    std::snprintf(line,sizeof(line),"terr_sample=%llu elapsed_walk_s=%.6f phase=%u campus=%u flora=%u fruit=%u world_routes=%llu plant_routes=%llu resident_slots=%llu broadleaf_routes=%llu fruit_routes=%llu\r\n",
                        static_cast<unsigned long long>(frame.input.frameId),elapsed-BenchWarmupSeconds,terrPhase,
                        unsigned(campusActive),unsigned(terrPhases[terrPhase].flora),unsigned(terrPhases[terrPhase].fruit),
                        static_cast<unsigned long long>(world.Count()),static_cast<unsigned long long>(terrFlora->Routes()),
                        static_cast<unsigned long long>(world.Resident().ResidentSlotCount()),
                        static_cast<unsigned long long>(terrFlora->BroadleafRoutes()),static_cast<unsigned long long>(terrFlora->FruitRoutes()));
                    DiagnosticLine(line);
                }
                if(submitted&&int(elapsed)!=benchLastSecond){
                    benchLastSecond=int(elapsed);
                    const auto metrics=graphics.GetMetrics();
                    const auto mg2=graphics.GetMg2ClusterStatus();
                    const auto state=graphics.GetRenderingState();
                    std::snprintf(line,sizeof(line),
                        "bench_sample=%llu elapsed_s=%.3f mg2_publications=%u mg2_pending=%u ptlas_slots=%u width=%u height=%u dlss=%u solar=%u reflections=%u vram_mio=%llu budget_mio=%llu\r\n",
                        static_cast<unsigned long long>(frame.input.frameId),elapsed,mg2.publications,
                        unsigned(state.dxrForestBuildPending),state.dxrRaySlots,state.width,state.height,
                        unsigned(state.dlss),unsigned(state.applied.solarVisibility),unsigned(state.applied.reflections),
                        static_cast<unsigned long long>(metrics.vramUsed>>20),static_cast<unsigned long long>(metrics.vramBudget>>20));
                    DiagnosticLine(line);
                }
                if(elapsed>=BenchWarmupSeconds+benchMeasureSeconds&&(!chokepointTest||(submitted&&chokepointFacadeZ-head.p.z<=ChokepointEndMeters+.001f))){
                    mappings.SetBenchmarkForward(false);
                    diagnostic.benchCompleted=benchSubmitted>0&&!loopLogLost.load(std::memory_order_relaxed)&&
                        (!terrTest||(terrObserved==terrExpectedMask&&
                            (chokepointTest?(campusActive&&terrFlora->Routes()==0u&&std::abs((chokepointFacadeZ-head.p.z)-ChokepointEndMeters)<.01f):coolpritTest?(!campusActive&&terrFlora->Routes()==0u&&world.Count()==1u):
                                (terrFlora->BroadleafRoutes()>0&&terrFlora->FruitRoutes()>0))));
                    if(terrTest){std::snprintf(line,sizeof(line),"terr_end observed_phase_mask=%u expected=%u complete=%u\r\n",terrObserved,terrExpectedMask,unsigned(diagnostic.benchCompleted));DiagnosticLine(line);}
                    std::snprintf(line,sizeof(line),
                        "bench_end elapsed_s=%.6f measured_attempts=%llu measured_submitted=%llu commanded_m=%.4f head_delta_z_m=%.4f complete=%u\r\n",
                        elapsed,static_cast<unsigned long long>(benchAttempts),static_cast<unsigned long long>(benchSubmitted),
                        mappings.BenchmarkCommanded(),head.p.z-benchStart.z,unsigned(diagnostic.benchCompleted));
                    DiagnosticLine(line);finishCapture=true;
                }
            }
        }else if(routeTest){
            sessionFrame.store(frame.input.frameId,std::memory_order_relaxed);
            if(frame.submitted){frameSeen.store(true,std::memory_order_release);
                if(benchmarkStartup.ready){
                    mappings.StartPrismTour();
                    if(rtxTimeline&&!rtxTourStarted){rtxTourStarted=true;RtxTimelineRecord("rtx_benchmark_start");}
                }
            }
            if(!exitInitiated&&benchmarkStartup.ready){
                prismBenchmark.Record(graphics,frame,timing,prismElapsed);
                if(prismElapsed>=prismBenchmark.Duration()){
                    if(lodTest){
                        char route[256];std::snprintf(route,sizeof(route),"lod_walk_end commanded_m=%.3f nominal_m=%.3f head_delta_z_m=%.3f duration_s=%.3f\r\n",
                            mappings.LodDistance(),LodWalkMetersPerSecond*float(LodDuration),
                            frame.input.head.p.z-LodWalkStart(lodRouteExtent).z,prismElapsed);
                        DiagnosticLine(route);
                    }
                    diagnostic.prismCompleted=true;finishCapture=true;if(rtxTimeline)RtxTimelineRecord("rtx_benchmark_end");
                }
            }
        }else if(sunTest){
            sessionFrame.store(frame.input.frameId,std::memory_order_relaxed);
            if(frame.submitted)frameSeen.store(true,std::memory_order_release);
            if(!exitInitiated&&sunBenchmark.Update(graphics,frame)){
                diagnostic.sunCompleted=true;finishCapture=true;
            }
        }else if(buildingTour){
            if(frame.submitted)frameSeen.store(true,std::memory_order_release);
            if(!exitInitiated&&!buildingTour->Finished())buildingTour->After(graphics,frame);
            if(buildingTour->Finished()){
                diagnostic.captured=buildingTour->Complete();
                diagnosticCaptured.store(diagnostic.captured,std::memory_order_release);
                finishCapture=true;
            }
        }else if(planetBenchmark){
            if(planetComplete||exitInitiated)continue;
            const auto now=QpcCounter();
            sessionFrame.store(frame.input.frameId,std::memory_order_relaxed);
            if(frame.submitted){
                frameSeen.store(true,std::memory_order_release);
                if(!planetFirstImage){planetFirstImage=true;DiagnosticLine("planet_first_image\r\n");}
                if(!planetStart&&betaBootstrapCompleted>=BetaBootstrapFrames){
                    planetStart=now;planetAttempts=planetSubmitted=0;planetWorstMs=0.;planetLastSubmit=0;resetPlanetGaps();
                    DiagnosticLine("planet_warmup_begin\r\n");
                }
                if(planetLastSubmit){
                    const double gap=1000.*QpcSeconds(now-planetLastSubmit);
                    planetWorstMs=std::max(planetWorstMs,gap);
                    ++planetGapCount;planetGapSum+=gap;
                    ++planetGaps[size_t(std::min(1001.,std::ceil(std::max(0.,gap))))];
                    planetOver28+=gap>=28.;planetOver50+=gap>=50.;planetOver100+=gap>=100.;
                }
                planetLastSubmit=now;++planetSubmitted;
            }
            const bool legDone=planetStage&&planetLeg>=2000.&&frame.submitted;
            if(!planetLastReport||QpcSeconds(now-planetLastReport)>=1.||legDone){
                planetLastReport=now;
                const auto m=graphics.GetMetrics();
                const auto gpu=graphics.GetOrbitGpuMetrics();
                const auto mg2=graphics.GetMg2ClusterStatus();
                const auto state=graphics.GetRenderingState();
                const double elapsed=planetStage?QpcSeconds(now-planetStageStart):planetStart?QpcSeconds(now-planetStart):0.;
                const double gap=planetLastSubmit?1000.*QpcSeconds(now-planetLastSubmit):0.;
                char line[1536];std::snprintf(line,sizeof(line),
                    "planet_%s stage=%u speed_kmh=%.0f leg_m=%.3f total_m=%.3f elapsed_s=%.4f attempts=%llu submitted=%llu max_submit_gap_ms=%.3f current_gap_ms=%.3f fps=%.2f gpu_frame=%llu gpu_span_ms=%.3f direct_ms=%.3f compute_ms=%.3f prepare_ms=%.3f render_cpu_ms=%.3f vram_mio=%llu budget_mio=%llu routes=%llu mg2_publications=%u ptlas_slots=%u ptlas_writes=%u ptlas_updates=%u gap_mean_ms=%.3f gap_p95_ms=%.0f gap_p99_ms=%.0f gaps_ge28=%llu gaps_ge50=%llu gaps_ge100=%llu forest_cpu_ms=%.3f forest_request_ms=%.3f resident_cpu_ms=%.3f ray_cpu_ms=%.3f\r\n",
                    legDone?"stage_end":"progress",planetStage,planetStage?planetSpeed:0.,planetLeg,planetDistance,elapsed,
                    static_cast<unsigned long long>(planetAttempts),static_cast<unsigned long long>(planetSubmitted),planetWorstMs,gap,m.fps,
                    static_cast<unsigned long long>(gpu.frame),gpu.frameSpanMs,gpu.directMs,gpu.computeMs,
                    timing.ms[DlssDiagnosticCapture::Prepare],timing.ms[DlssDiagnosticCapture::Render],
                    static_cast<unsigned long long>(m.vramUsed>>20),static_cast<unsigned long long>(m.vramBudget>>20),
                    static_cast<unsigned long long>(world.Count()),mg2.publications,state.dxrRaySlots,state.ptlasWrites,state.ptlasAddressUpdates,
                    planetGapCount?planetGapSum/double(planetGapCount):0.,planetPercentile(.95),planetPercentile(.99),
                    (unsigned long long)planetOver28,(unsigned long long)planetOver50,(unsigned long long)planetOver100,
                    mg2.traceForestMs,mg2.traceForestRequestMs,mg2.traceResidentMs,mg2.traceRayMs);
                DiagnosticLine(line);
            }
            if(legDone&&!exitInitiated){
                if(planetStage==planetStageCount){
                    planetComplete=true;finishCapture=true;
                    char line[128];std::snprintf(line,sizeof(line),"planet_benchmark_complete stages=%u distance_m=%.0f\r\n",planetStageCount,2000.*planetStageCount);DiagnosticLine(line);continue;
                }
                ++planetStage;planetSpeed=planetSpeeds[planetSpeedOffset+planetStage-1];
                planetStageStart=now;planetLeg=0.;planetAttempts=planetSubmitted=0;planetWorstMs=0.;planetLastSubmit=now;planetLastReport=0;resetPlanetGaps();
                char line[192];std::snprintf(line,sizeof(line),"planet_stage_begin stage=%u speed_kmh=%.0f distance_m=%.3f\r\n",planetStage,planetSpeed,planetDistance);
                DiagnosticLine(line);
            }
        }else if(mg2Review){
            if(frame.submitted)frameSeen.store(true,std::memory_order_release);
        }else if(!sessionTour&&diagnostic.AfterRender(graphics,frame.submitted,false,frameSeen,
            frame.captureOnly||passageCalibration||shuttleCalibration?&frame:nullptr))
            finishCapture=true;
        if(sessionTour&&!exitInitiated&&sessionTrace.loopRouteFinished){
            diagnostic.attempted=true;
            finishCapture=true;
        }
    }
    // Join the PC worker (snapshot and process exit) BEFORE GPU/scene teardown.
    officeRuntime.reset();
    if(dlssTrace.enabled)dlssTrace.Finish(graphics.GetDlssDiagnostic(),automatedDlss);
    if(sessionTraceEnabled||planetBenchmark)MarkSession(SessionStage::Shutdown);
    graphics.WaitIdle();
    // Drain already-resolved GPU timestamps while the diagnostic journal is live.
    // WaitIdle above is the pre-existing shutdown wait, not a new render wait.
    if(EmptyCostEnabled()){
        std::array<SphereGpuTimings,12> remaining{};
        graphics.ReadSphereGpuTimings(remaining);
    }
    if(reviewTraceEnabled){liveCapture.Finish(graphics);reviewTrace.Finish(graphics);}
    if(chokepointTest)collectChokepointGpu();
    if(calibration){calibration->Collect(graphics);diagnostic.sphereBaselineCompleted=calibration->Write();}
    if(sessionTraceEnabled&&!lodTest&&!benchTest){cutTrace.Collect(graphics,true);if(!sunTest&&!prismTest){sessionTrace.CollectOptical(graphics,true);sessionTrace.CollectDepth(graphics,true);}}
    if(sessionTour)diagnostic.loopCompleted=sessionTrace.FinishLoop();
    if(routeTest)diagnostic.prismCompleted=prismBenchmark.Finish(graphics,diagnostic.prismCompleted);
    if(streetLamp&&!streetLamp->Save())DiagnosticLine("lamp_deltas=write_failed\r\n");
    if(persistVehicles&&vehicles){
        const auto ship=shuttle.SavedRoot();
        DiskBake::Writer writer(parkingSave);
        if(!ShuttlePilot::ValidParking(ship)||!writer.Pod(parkingVersion)||!writer.Pod(vehicles->BigRedParking())||
           !writer.Pod(ship)||!writer.Pod(shuttle.RootLow())||!writer.Finish())DiagnosticLine("vehicle_poses=write_failed\r\n");
    }
    if(persistForest&&scene.forestPopulation){
        DiskBake::Writer writer(forestSave);
        if(!scene.forestPopulation->Save(writer))DiagnosticLine("forest_deltas=write_failed\r\n");
    }
    if(planetBenchmark)DiagnosticLine(planetComplete?"planet_benchmark_end reason=complete\r\n":"planet_benchmark_end reason=session_exit\r\n");
    graphics.UnloadScene();
    if(!planetBenchmark&&!mg2Review&&!automated&&!sunTest&&!prismTest&&!shuttle.SaveSettings())DiagnosticLine("navette_profil=echec_ecriture\r\n");
    return LoopResult::Exit;
}

LoopResult RunDesktop(std::atomic<bool>& stop,std::atomic<bool>& frameSeen,HWND window,InputSystem& input,
                      const SceneData& scene,WorldRegistry& world,JobSystem& jobs,RenderContributions contributions,
                      bool logo,bool& developer,NavigationContinuity& navigation,DiagnosticCapture& diagnostic,
                      const OrbitProfile& profile,const MaterialProfiles& materialProfiles,BuildingCampus* building){
    PostMessageW(window,OutputWindowMessage,1,0);
    Graphics graphics;DiagnosticLine("etape=dx12_ecran\r\n");graphics.InitializeDesktop();
    RECT rectangle{};if(!GetClientRect(window,&rectangle))Fail("Desktop client area");
    uint32_t width=uint32_t(std::max<LONG>(1,rectangle.right-rectangle.left));
    uint32_t height=uint32_t(std::max<LONG>(1,rectangle.bottom-rectangle.top));
    graphics.SetMaterialTuning(materialProfiles.Values());
    DesktopOutput desktop;desktop.Create(window,graphics.Device(),graphics.Queue(),width,height);
    auto configure=[&]{
        OutputSurface output{};output.width=desktop.Width();output.height=desktop.Height();output.viewCount=1;
        output.format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;output.desktop=true;
        for(uint32_t i=0;i<DesktopOutput::BufferCount;++i)output.colors.push_back(desktop.Color(i));
        output.depths.push_back(desktop.Depth());graphics.ConfigureOutput(output,scene,jobs,contributions);
        DiagnosticLine(graphics.StartupCacheReport());
        auto atmosphere=DefaultAtmosphere(logo);
        if(scene.solarSystem){atmosphere.radius=0.f;atmosphere.density=0.f;atmosphere.membrane=false;atmosphere.forestAtmosphere=false;}
        profile.RestoreAtmosphere(atmosphere);
        profile.RestoreRendering(graphics);
        graphics.SetAtmosphere(atmosphere);graphics.SetDeveloperMode(developer);
    };
    MarkDiagnosticStartupProgress();
    DiagnosticLine("etape=chargement_ecran\r\n");configure();
    const bool traceEnabled=!diagnosticLogPath.empty();
    graphics.SetDlssDiagnostic(traceEnabled);
    graphics.SetCutDiagnostic(traceEnabled);
    SessionTrace sessionTrace;
    CutSessionTrace cutTrace;
    DesktopInput controller;
    controller.SetSolarSystem(scene.solarSystem);
    controller.SetSpectaclePassage(logo&&!scene.solarSystem);
    if(navigation.valid)controller.SetPose(navigation.pose,navigation.inside);
    MembranePassages passages;
    MarkDiagnosticStartupProgress();
    uint64_t frameId=0;bool switchOutput=false,pageUpHeld=false;int64_t previousFrameQpc=0;
    while(!stop.load(std::memory_order_relaxed)){
        if(!GetClientRect(window,&rectangle))break;
        const LONG w=rectangle.right-rectangle.left,h=rectangle.bottom-rectangle.top;
        if(w<=0||h<=0||IsIconic(window)){Sleep(10);continue;}
        width=uint32_t(w);height=uint32_t(h);
        if(width!=desktop.Width()||height!=desktop.Height()){graphics.ReleaseOutput();desktop.Resize(width,height);configure();}
        const auto controls=controller.Poll(++frameId,width,height,input.ActionCount(),GetForegroundWindow()==window);
        navigation={controls.input.head,true,controls.input.insideSphere!=Invalid};
        if(controls.toggleDeveloper){developer=!developer;graphics.SetDeveloperMode(developer);}
        if(controls.quit){stop.store(true,std::memory_order_relaxed);if(rtxVerbose)DiagnosticLine("rtx_stop_request source=desktop_controls\r\n");break;}
        if(controls.toggleOutput){switchOutput=true;break;}
        XRFrame frame{};frame.begun=frame.render=frame.ready=frame.tracked=true;frame.viewCount=1;
        frame.color=desktop.CurrentIndex();frame.depth=0;frame.input=controls.input;
        passages.Update(frame,traceEnabled);
        frame.vp[0]=controls.vp;frame.inverseVP[0]=controls.inverseVP;frame.eyes[0]=controls.eye;
        if(previousFrameQpc){
            const double elapsed=QpcSeconds(controls.input.targetDisplayQpc-previousFrameQpc);
            if(elapsed>0.0)frame.displayPeriod=XrDuration(std::clamp(elapsed,.00001,.05)*1e9);
        }
        previousFrameQpc=controls.input.targetDisplayQpc;
        const bool pageUp=(GetAsyncKeyState(VK_PRIOR)&0x8000)!=0;
        pageUpHeld=pageUp;
        if(building){
            building->Projectiles(graphics.DrainBuildingImpacts());
            building->Tick(world,frame.input.head,float(double(frame.displayPeriod)*1.e-9),
                frame.input.farClipMeters);
            graphics.SetBuildingRevision(building->Revision(),building->Lights());
        }
        const auto& actions=StandardVrActions();
        for(uint32_t hand=0;hand<2;++hand){
            auto& shot=frame.shotHands[hand];
            shot.aim.pose=frame.input.head;shot.aim.tracked=frame.input.focused;
            shot.fired=frame.input.Pressed(hand==0?actions.primary:actions.secondary,hand);
        }
        if(building&&scene.solarSystem)building->AtmosphereContext(frame.input);
        world.SetViewer(frame.input.head.p.x,frame.input.head.p.z);
        DlssDiagnosticCapture::Sample timing{};
        timing.wanted=true;
        if(traceEnabled)MarkSession(SessionStage::Prepare);
        auto started=traceEnabled?QpcCounter():0;
        timing.prepared=graphics.Prepare(frame.input);
        if(traceEnabled)timing.ms[DlssDiagnosticCapture::Prepare]=1000.0*QpcSeconds(QpcCounter()-started);
        if(timing.prepared){
            diagnostic.BeforeRender(graphics);
            if(traceEnabled){
                MarkSession(SessionStage::Render);
                cutTrace.Collect(graphics);
                started=QpcCounter();
            }
            graphics.Render(frame);
            if(traceEnabled)timing.ms[DlssDiagnosticCapture::Render]=1000.0*QpcSeconds(QpcCounter()-started);
        }
        if(traceEnabled){MarkSession(SessionStage::Submit);started=QpcCounter();}
        if(frame.submitted)desktop.Present();else SwitchToThread();
        if(traceEnabled){
            timing.submitted=frame.submitted;
            timing.ms[DlssDiagnosticCapture::End]=1000.0*QpcSeconds(QpcCounter()-started);
            sessionTrace.Record(timing,graphics.GetDlssDiagnostic(),graphics.GetMetrics(),frame.input.frameId,graphics,frame.viewCount);
        }
        if(diagnostic.AfterRender(graphics,frame.submitted,true,frameSeen))break;
    }
    if(traceEnabled){
        MarkSession(SessionStage::Shutdown);
        graphics.WaitIdle();
        cutTrace.Collect(graphics,true);
        sessionTrace.CollectOptical(graphics,true);
    }
    graphics.ReleaseOutput();
    return switchOutput&&!stop.load(std::memory_order_relaxed)?LoopResult::SwitchOutput:LoopResult::Exit;
}

int Run(std::atomic<bool>& stop,std::atomic<bool>& frameSeen,std::atomic<ULONGLONG>& startupProgress,HWND window,const std::wstring& worldPath,
        const std::wstring& capturePath,bool interactive,bool desktop,bool automatedDlss,
        bool solarCalibration,bool shuttleCalibration,uint32_t passageOwner,
        bool buildingPilot,bool buildingLoop,bool mg2){
    const bool betaMode=LaunchSessionMode()==SessionMode::Beta;
    Lamar::population=0;Yard::startHere=Sweni::visit=Sweni::startHere=Lamar::startHere=false;
    KenoMode=KenoPass::Beach;
    FirstPlanetReception=betaMode;
    PlanetBenchmarkKm=LaunchPlanetBenchmarkKm();
    wchar_t bakeOnly[4]{};
    PlanetBakeOnly=PlanetBenchmarkKm>0.&&GetEnvironmentVariableW(L"OASIS_PLANET_BAKE_ONLY",bakeOnly,4u)==1u&&bakeOnly[0]==L'1';
    ReceptionTreeProfile=ReceptionTrees::Low;
    PlanetBenchmarkEmpty=false;
    PlanetComposition=ReceptionComposition::Full;
    wchar_t shortBench[4]{};
    PlanetShortBenchmark=PlanetBenchmarkKm>0.&&GetEnvironmentVariableW(L"OASIS_PLANET_SHORT",shortBench,4u)==1u&&shortBench[0]==L'1';
    if(PlanetBenchmarkKm>0.){
        wchar_t tree[16]{};
        const DWORD n=GetEnvironmentVariableW(L"OASIS_PLANET_BENCHMARK_TREE",tree,DWORD(std::size(tree)));
        if(n&&n<std::size(tree)){
            if(!std::wcscmp(tree,L"empty")&&!PlanetBakeOnly)PlanetComposition=ReceptionComposition::Empty;
            else if(!std::wcscmp(tree,L"ground")&&!PlanetBakeOnly)PlanetComposition=ReceptionComposition::Ground;
            else if(!std::wcscmp(tree,L"grass")&&!PlanetBakeOnly)PlanetComposition=ReceptionComposition::Grass;
            else if(!std::wcscmp(tree,L"trees")&&!PlanetBakeOnly)PlanetComposition=ReceptionComposition::Trees;
            else if(!std::wcscmp(tree,L"lightpole")&&!PlanetBakeOnly)PlanetComposition=ReceptionComposition::Lightpole;
            else if(!std::wcscmp(tree,L"offices")&&!PlanetBakeOnly)PlanetComposition=ReceptionComposition::Offices;
            else if(!std::wcscmp(tree,L"none"))ReceptionTreeProfile=ReceptionTrees::None;
            else if(!std::wcscmp(tree,L"med"))ReceptionTreeProfile=ReceptionTrees::Med;
            else if(!std::wcscmp(tree,L"high"))ReceptionTreeProfile=ReceptionTrees::High;
            else if(!std::wcscmp(tree,L"max"))ReceptionTreeProfile=ReceptionTrees::Max;
            else if(std::wcscmp(tree,L"low"))Fail("Invalid planet benchmark tree profile");
        }
    }
    if(PlanetComposition!=ReceptionComposition::Full)
        ReceptionTreeProfile=PlanetComposition==ReceptionComposition::Trees?ReceptionTrees::Med:ReceptionTrees::None;
    PlanetBenchmarkEmpty=PlanetComposition==ReceptionComposition::Empty;
    ReceptionResidentRadius=PlanetBenchmarkKm>0.?PlanetBenchmarkKm*1000.:1000.;
    ActiveEarthMatter.reset();
    ActiveEarthAtlas.reset();
    wchar_t legacy[4]{};
    if(betaMode&&PlanetBenchmarkKm<=0.&&!(GetEnvironmentVariableW(L"OASIS_EARTH_LEGACY",legacy,4u)==1u&&legacy[0]==L'1')){
        wchar_t sweni[4]{};
        wchar_t forges[4]{};
        Yard::startHere=GetEnvironmentVariableW(L"OASIS_FORGES",forges,4u)==1u&&forges[0]==L'1';
        Sweni::startHere=GetEnvironmentVariableW(L"OASIS_SWENI",sweni,4u)==1u&&sweni[0]==L'1';
        wchar_t herd[24]{};
        const auto requested=GetEnvironmentVariableW(L"OASIS_BISONS",herd,24u);
        Lamar::startHere=!Sweni::startHere&&requested;
        FaunaFlight::speed=FaunaFlight::defaultSpeed;
        wchar_t rate[32]{};
        const auto lenRate=GetEnvironmentVariableW(L"OASIS_TOUR_SPEED",rate,32u);
        if(lenRate>0&&lenRate<32){
            wchar_t* end=nullptr;
            const auto value=std::wcstod(rate,&end);
            if(*end==0&&std::isfinite(value)&&value>0.&&6.e9/value<9.e18&&6.e9/value>=1.)FaunaFlight::speed=value;
        }
        Sweni::visit=true;
        Lamar::population=160000u;
        if(Lamar::startHere){
            if(requested>=24)Fail("Bisons: 1..2000000");
            wchar_t* end=nullptr;
            const auto count=std::wcstoul(herd,&end,10);
            if(!count||count>2000000||*end)Fail("Bisons: 1..2000000");
            Lamar::population=unsigned(count);
        }
        ActiveEarthAtlas=std::make_unique<EarthAtlas>(std::filesystem::path(AssetPath(L"earth")));
        ActiveEarthMatter=std::make_unique<EarthMatter>(*ActiveEarthAtlas);
        KenoMode=KenoPass::Beach; // Keep the lake and worksite active independently of the departure point.
        wchar_t keno[16]{};
        const auto len=GetEnvironmentVariableW(L"OASIS_KENO",keno,16u);
        MontrealParking::startHere=!len&&!Yard::startHere&&!Sweni::startHere&&!Lamar::startHere;
        if(len>0&&len<16){
            if(!_wcsicmp(keno,L"chantier"))KenoMode=KenoPass::Works;
            else if(!_wcsicmp(keno,L"aventure"))KenoMode=KenoPass::Adventure;
            else if(!_wcsicmp(keno,L"plage"))KenoMode=KenoPass::Beach;
            else if(!_wcsicmp(keno,L"riviere"))KenoMode=KenoPass::River;
            else if(!_wcsicmp(keno,L"bassin"))KenoMode=KenoPass::Basin;
            else if(!_wcsicmp(keno,L"champs"))KenoMode=KenoPass::Crops;
            else if(!_wcsicmp(keno,L"boise"))KenoMode=KenoPass::Woods;
        }
        PlanetComposition=(KenoMode==KenoPass::Adventure||KenoMode==KenoPass::Beach||KenoMode==KenoPass::Woods||KenoMode==KenoPass::Works)?ReceptionComposition::Woods:
            KenoMode==KenoPass::Crops?ReceptionComposition::Fields:ReceptionComposition::Ground;

        ReceptionTreeProfile=ReceptionHasTrees()?ReceptionTrees::Med:ReceptionTrees::None;
        char report[256];
        std::snprintf(report,sizeof(report),"terre1 atlas=real free_roam=1 soil=all_biomes water_depth=atlas arrival_s=3 plants=%u spawn=%s keno_pass=%u spx=hydro boost=agl_200m orbit=stereo_90pct\r\n",
            unsigned(ReceptionHasPlants()),Yard::startHere?"Forges":Sweni::startHere?"Sweni":Lamar::startHere?"Lamar":MontrealParking::startHere?"Montreal":KenoMode==KenoPass::Adventure?"Mac-Mac":"Kenogami",unsigned(KenoMode));
        DiagnosticLine(report);
    }
    const bool mg2Review=false;
    const bool continentalForest=betaMode;
    mg2StartupProgress=(mg2||LaunchSessionMode()!=SessionMode::Default)?&startupProgress:nullptr;
    const auto launchStarted=GetTickCount64();
    ComScope com;JobSystem jobs;jobs.Start();
    InputSystem input;DeclareStandardVrInputActions(input);
    const auto config=AssetPath(L"input.ini");
    const bool sphereDiagnostic=solarCalibration||shuttleCalibration||passageOwner!=Invalid;
    if(sphereDiagnostic)Fail("V1: orbital and membrane calibration removed");
    OrbitProfile orbitProfile(automatedDlss||sphereDiagnostic?std::wstring{}:config);
    const auto controlProfile=orbitProfile.LocalFile().parent_path()/"controls.ini";
    if(!input.LoadConfiguration(config,automatedDlss||sphereDiagnostic?std::wstring{}:controlProfile.wstring()))
        DiagnosticLine("controls_ini=repli_usine\r\n");
    const bool logo=worldPath.empty();
    MaterialProfiles materialProfiles;
    const OrbitProfile diagnosticFolder(shuttleCalibration?config:std::wstring{});
    const auto& local=shuttleCalibration?diagnosticFolder.LocalFile():orbitProfile.LocalFile();
    materialProfiles.Load(local.parent_path());
    SceneData scene;
    if(!(FirstPlanetReception&&logo))try{scene=LoadSceneGLTF(logo?AssetPath(L"oasis_logo.glb"):worldPath);if(scene.objects.empty())throw AssetImportError("empty world");}
    catch(const AssetImportError& error){
        const auto line=std::string("asset_unavailable source=world reason=")+error.what()+" action=emergency_site\r\n";DiagnosticLine(line.c_str());
        scene=BuildEmergencySite();
    }
    std::optional<Mg2Catalog> mg2Catalog;
    const bool useCampus=logo&&!sphereDiagnostic&&!automatedDlss;
    const auto pack=std::filesystem::path(AssetPath(L"packs/oasis_mg2_v1"));
    std::filesystem::path campusKey;
    const auto campusStart=GetTickCount64();
    if((!(betaMode&&FirstPlanetReception)||UrbanReception())&&(mg2||(useCampus&&!sphereDiagnostic&&!buildingLoop&&std::filesystem::exists(pack/"pack.json")))){
        try{
            // The campus cache retains architecture independently of the territory.
            mg2Catalog.emplace(pack,useCampus&&!buildingLoop);
        }catch(const std::bad_alloc&){throw;}
        catch(const std::exception& error){
            const auto line=std::string("asset_unavailable source=mg2_catalog reason=")+error.what()+"\r\n";DiagnosticLine(line.c_str());
        }
    }
    if(!local.empty())materialProfiles.Install(scene);
    WorldRegistry world;
    std::optional<BuildingCampus> building;
    if(useCampus){
        std::filesystem::path save;
        if(!buildingLoop){
            if(!betaMode)save=local.parent_path()/"buildings"/"oasis-metric";
            else if(!automatedDlss&&!sphereDiagnostic&&!mg2Review){
                const auto folder=local.empty()?std::filesystem::path(config).parent_path()/".oasis-local":local.parent_path();
                save=folder/"moteur"/"buildings";
            }
        }
        try{building.emplace(AssetPath(L"buildings/oasis"),save,betaMode,mg2Review||continentalForest);}
        catch(const std::bad_alloc&){throw;}
        catch(const std::exception& e){
            const auto line=std::string("asset_unavailable source=building_recipe reason=")+e.what()+"\r\n";DiagnosticLine(line.c_str());
        }
    }
    if(betaMode&&!building)Fail("BETA requires OASIS campus");
    const bool replacesLowVegetation=true;
    if(building){
        std::vector<BuildingFootprint> sites;
        for(const auto& letter:building->Letters()){
            const auto& d=letter->Definition();
            for(const auto band:Buildings::GlyphBands(d,0)){
                if(band.left>=band.right)continue;
                const float units=OasisSceneUnitsPerMeter;
                sites.push_back({letter->Scene({band.left,0.f,0.f}),
                    (band.right-band.left)*d.xScale*units,d.depth*units,letter->PlacementYaw()});
            }
        }
        building->SetPermanentTerrain(scene,sites);
        DiagnosticLine("terr01_source=ready legacy_forest=0 river=0\r\n");
    }
    if(UrbanReception()&&!mg2Catalog)Fail("Urban reception requires the complete office asset catalogue");
    if(mg2Catalog&&useCampus&&!buildingLoop){
        const auto keyStart=GetTickCount64();
        campusKey=CampusBake::Key(pack,local.parent_path(),desktop,replacesLowVegetation,betaMode||LaunchSessionMode()==SessionMode::Target,betaMode);
        char line[128];std::snprintf(line,sizeof(line),"arb0_campus_key_ms=%llu\r\n",
            static_cast<unsigned long long>(GetTickCount64()-keyStart));
        DiagnosticLine(line);
    }
    if(mg2Catalog)mg2Catalog->WriteSummary();
    bool campusKeyDesktop=desktop;
    std::optional<SceneData> pair;
    std::optional<ShuttleAssets> shuttleAssets;
    if(logo&&!automatedDlss&&!buildingLoop){
        pair.emplace(scene);
        pair->solarSystem=true; // fixed campus with analytic orbiting sun
        pair->sphereObjectOffsets.clear();
        pair->lights.clear();
        PrepareSpectacleGeometry(*pair);
        if(!(betaMode&&FirstPlanetReception)&&!mg2Review&&pair->solarSystem&&(!useCampus||betaMode||LaunchSessionMode()==SessionMode::Target)&&(!sphereDiagnostic||shuttleCalibration))try{shuttleAssets.emplace(*pair);}
        catch(const AssetImportError& error){pair->assetDegraded=true;const auto line=std::string("asset_unavailable source=navette_organes.glb reason=")+error.what()+"\r\n";DiagnosticLine(line.c_str());}
        if(!local.empty())materialProfiles.Install(*pair);
    }
    if(logo){
        if(useCampus){scene.solarSystem=true;scene.sphereObjectOffsets.clear();scene.lights.clear();}
        PrepareSpectacleGeometry(scene);
    }
    // Keep the logo's source instances in SceneData: the GPU cut source
    // is built from these same instances during Graphics::Configure.
    // Moving them to WorldRegistry clears scene.objects before that happens.
    if(!logo&&!scene.objects.empty()){
        std::vector<WorldObject> objects;objects.reserve(scene.objects.size());
        for(const auto& source:scene.objects){
            if(source.mesh>=scene.meshes.ranges.size()||source.material>=scene.materials.size())Fail("World references unavailable geometry or material");
            WorldObject object{};object.current=source.current;object.previous=source.previous;object.scale=source.scale;
            object.mesh=source.mesh;object.material=source.material;object.flags=source.flags;
            object.boundRadius=std::max(.001f,scene.meshes.ranges[source.mesh].bounds.w);objects.push_back(object);
        }
        world.CreateBatch(objects);scene.objects.clear();
    }
    auto contributions=WorldContributions(world,logo);bool developer=false;NavigationContinuity navigation;
    DiagnosticCapture diagnostic{capturePath,interactive};
    diagnostic.mg2=mg2;
    if(mg2Catalog)diagnostic.sessionForestSpawn=mg2Catalog->ForestSpawn();
    if(LaunchSessionMode()==SessionMode::Forest&&!diagnostic.sessionForestSpawn)
        DiagnosticLine("asset_unavailable source=forest_spawn action=default_spawn\r\n");
    if(building&&desktop)navigation={building->Pilot().Spawn(),true,true};
    while(!stop.load(std::memory_order_relaxed)){
        startupProgress.store(GetTickCount64(),std::memory_order_release);
        frameSeen.store(false,std::memory_order_release);
        auto& source=desktop||!pair?scene:*pair;
        std::optional<SceneData> campusScene;
        std::optional<Mg2Worktop> worktop;
        std::optional<Mg2ArchitecturalPalette> pbr;
        std::optional<TerrBenchFlora> terrFlora;
        if(building){
            world=WorldRegistry{};
            if(mg2Catalog&&!building->MudExperiment()){
                if(campusKeyDesktop!=desktop){
                    campusKey=CampusBake::Key(pack,local.parent_path(),desktop,replacesLowVegetation,betaMode||LaunchSessionMode()==SessionMode::Target,betaMode);
                    campusKeyDesktop=desktop;
                }
                const auto bakeStart=GetTickCount64();
                CampusBake::Data baked;
                const bool restored=!mg2Review&&CampusBake::Read(campusKey,baked);
                if(restored){
                    campusScene.emplace(std::move(baked.scene));
                    pbr.emplace(baked.palette);
                    worktop.emplace(std::move(baked.worktop));
                }else{
                    campusScene.emplace(source);
                    try{
                        mg2Catalog->PrepareGeometry();
                        DiagnosticLine("mg2_phase=pbr_begin\r\n");
                        pbr.emplace(mg2Catalog->AppendArchitecturalMaterials(*campusScene));
                        MarkDiagnosticStartupProgress();
                    }catch(const std::bad_alloc&){throw;}
                    catch(const std::exception& error){
                        campusScene->assetDegraded=true;
                        const auto line=std::string("asset_unavailable source=mg2_architectural_recipe reason=")+error.what()+"\r\n";DiagnosticLine(line.c_str());
                        if(UrbanReception())throw;
                    }
                    if(!mg2Review)try{
                        DiagnosticLine("mg2_phase=worktop_begin\r\n");
                        worktop.emplace(mg2Catalog->AppendWorktop(*campusScene));
                        MarkDiagnosticStartupProgress();
                    }catch(const std::bad_alloc&){throw;}
                    catch(const std::exception& error){
                        campusScene->assetDegraded=true;
                        const auto line=std::string("asset_unavailable source=mg2_placement_recipe reason=")+error.what()+" action=retain_structural_recipe\r\n";DiagnosticLine(line.c_str());
                        if(UrbanReception())throw;
                    }
                }
                mg2Catalog->ReleasePreparedGeometry();
                const auto assembled=GetTickCount64();
                const bool written=!restored&&worktop&&pbr&&!mg2Catalog->Degraded()&&!campusScene->assetDegraded&&CampusBake::Write(campusKey,*campusScene,*worktop,*pbr);
                char bakeLine[256];
                std::snprintf(bakeLine,sizeof(bakeLine),
                    "cache_campus=%s assemblage_ms=%llu ecriture_ms=%llu total_avant_foret_ms=%llu\r\n",
                    restored?"hit":written?"miss_written":"miss_uncached",
                    static_cast<unsigned long long>(assembled-bakeStart),
                    static_cast<unsigned long long>(GetTickCount64()-assembled),
                    static_cast<unsigned long long>(GetTickCount64()-campusStart));
                DiagnosticLine(bakeLine);
                MarkDiagnosticStartupProgress();
            }else campusScene.emplace(source);
            if(UrbanReception()){
                // A missing optional texture or legacy source sets the scene-wide
                // degraded flag. It does not invalidate the prepared office recipe.
                // Preserve the catalogue\'s per-asset fallback policy and diagnostics.
                if(!worktop||!pbr)Fail("Urban reception: office recipes not prepared");
                char line[256];std::snprintf(line,sizeof(line),
                    "urban_architecture recipes=ready pbr_sources=%zu pbr_mapped=%zu desk_parts=%zu chair_parts=%zu desktop_props=%zu scene_asset_warnings=%u\r\n",
                    pbr->sources,pbr->mapped,worktop->heroes[Mg2Worktop::Desk].parts.size(),
                    worktop->heroes[Mg2Worktop::OfficeChair].parts.size(),
                    worktop->surfaces[size_t(Buildings::MountSurface::OfficeDesktop)].size(),unsigned(campusScene->assetDegraded));
                DiagnosticLine(line);
            }
            MarkDiagnosticStartupProgress();
            DiagnosticLine("mg2_phase=building_install_begin\r\n");
            if(betaMode&&ReceptionHasSurface()){
                InstallForestGroundMaterial(*campusScene);
                if(FirstPlanetReception)for(size_t i=0;i<campusScene->materialNames.size();++i)
                    if(campusScene->materialNames[i]=="Island soil"){
                        auto& material=campusScene->materials[i];
                        if(EarthFreeRoam())ApplyPhysicalMaterial(material,"ground.soil_dry");
                        material.unlit=EarthFreeRoam()?19u:18u;
                    }
            }
            if(betaMode&&!mg2Review&&worktop&&mg2Catalog){
                try{mg2Catalog->InstallOfficePc(*campusScene,*worktop,std::filesystem::path(AssetPath(L"office1994")));}
                catch(const std::exception& e){const auto line=std::string("PC01 asset error: ")+e.what()+"\r\n";DiagnosticLine(line.c_str());}
            }
            if(betaMode&&FirstPlanetReception&&!UrbanReception()){
                // Keep the fixed datum and physical contact for every composition.
                // Only SurfaceSupply may publish BETA terrain geometry.
                building->InstallReceptionGround(*campusScene,world);
                if(!ReceptionHasSurface()){
                    *campusScene=SceneData{};
                    campusScene->solarSystem=true;
                }
            }
            else building->Install(*campusScene,world,mg2Review?nullptr:(worktop?&*worktop:nullptr),pbr?&*pbr:nullptr,mg2Review);
            if(betaMode&&!mg2Review&&(!FirstPlanetReception||UrbanReception())&&!building->MudExperiment())building->InstallGhostAssets(*campusScene);
            if(UrbanReception()){
                InstallUrbanStudio(*campusScene,world,building->Pilot());
                building->RestoreUrbanBuildings(world);
            }
            if(mg2Catalog&&LaunchSessionMode()==SessionMode::Chokepoint)
                for(const auto& letter:building->Letters())letter->WriteLeanInventory(*mg2Catalog);
            MarkDiagnosticStartupProgress();
            DiagnosticLine("mg2_phase=building_install_ready\r\n");
            // Opt-in offline authoring only; normal VR/COOLPRIT paths unchanged.
            if(const DWORD count=betaMode?0u:GetEnvironmentVariableW(L"OASIS_EXPORT_ARCHITECTURE",nullptr,0)){
                std::wstring directory(count,L'\0');
                const DWORD length=GetEnvironmentVariableW(L"OASIS_EXPORT_ARCHITECTURE",directory.data(),count);
                if(!length||length>=count)Fail("Architectural export directory");
                directory.resize(length);
                building->Pilot().ExportFirstArchitecturalOffice(*campusScene,world,std::filesystem::path(directory));
                DiagnosticLine("architectural_export=complete\r\nresultat=termine\r\n");
                jobs.Stop();
                return 0;
            }
            wchar_t architecturalBench[4]{};
            const bool architectureBench=!betaMode&&GetEnvironmentVariableW(L"OASIS_ARCHITECTURAL_BENCH",architecturalBench,4)==1&&
                architecturalBench[0]==L'1';
            const auto mode=LaunchSessionMode();
            const bool architectureFreeplay=!buildingLoop&&
                (mode==SessionMode::Default||mode==SessionMode::Cosmos||
                 mode==SessionMode::Forest||mode==SessionMode::Hall||mode==SessionMode::Beta);
            if(architectureBench&&mode!=SessionMode::Terr&&mode!=SessionMode::Coolprit&&mode!=SessionMode::Chokepoint)
                Fail("Architectural benchmark requires TERR, COOLPRIT or CHOKEPOINT");
            if(architectureBench||(architectureFreeplay&&mg2Catalog)){
                DiagnosticLine(architectureBench?"freeplay_architecture mode=benchmark\r\n":
                    "freeplay_architecture mode=live\r\n");
                PrepareArchitecturalBenchmark(*campusScene,world,*building);
                if(architectureBench)
                    for(const auto& letter:building->Letters())letter->WriteFreeplayInventory();
                MarkDiagnosticStartupProgress();
            }else if(architectureFreeplay)
                DiagnosticLine("freeplay_architecture mode=live fallback=no_mg2_catalog\r\n");
            if(betaMode||LaunchSessionMode()==SessionMode::Terr||LaunchSessionMode()==SessionMode::Coolprit||LaunchSessionMode()==SessionMode::Chokepoint){
                terrFlora.emplace();
                if(ReceptionHasPlants())terrFlora->Prepare(*campusScene,betaMode,mg2Review,continentalForest);
                // Review excludes BASALT; use the existing native cut-source bypass.
                // This flag is a legacy routing switch, not a lamp installation.
                if(mg2Review)campusScene->residentLampCuts=true;
                MarkDiagnosticStartupProgress();
            }
            DiagnosticLine("mg2_phase=static_meshlets_ready\r\n");
        }
        if(LaunchSessionMode()==SessionMode::Target){
            if(!campusScene||!building)Fail("Target rooftop is unavailable");
            TargetCalibration::Install(*campusScene,world,building->Pilot());
        }
        if(LaunchSessionMode()!=SessionMode::Default){
            char line[320];
            std::snprintf(line,sizeof(line),
                "cache_cpu glb_hits=%llu glb_misses=%llu glb_writes=%llu secteurs_hits=%llu secteurs_misses=%llu secteurs_writes=%llu preparation_cpu_ms=%llu\r\n",
                static_cast<unsigned long long>(DiskBake::glb.hits.load()),static_cast<unsigned long long>(DiskBake::glb.misses.load()),
                static_cast<unsigned long long>(DiskBake::glb.writes.load()),static_cast<unsigned long long>(DiskBake::building.hits.load()),
                static_cast<unsigned long long>(DiskBake::building.misses.load()),static_cast<unsigned long long>(DiskBake::building.writes.load()),
                static_cast<unsigned long long>(GetTickCount64()-launchStarted));
            DiagnosticLine(line);
        }
        {
            const auto& stats=SceneBakeChunks::stats;
            PROCESS_MEMORY_COUNTERS_EX memory{};memory.cb=sizeof(memory);
            const bool measured=K32GetProcessMemoryInfo(GetCurrentProcess(),
                reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory))!=FALSE;
            char line[640];
            std::snprintf(line,sizeof(line),
                "arb0_scene_cache payload_read_bytes=%llu payload_written_bytes=%llu payload_reused_bytes=%llu "
                "manifest_read_bytes=%llu manifest_written_bytes=%llu read_ms=%llu write_ms=%llu "
                "process_working_set_peak_bytes=%llu process_private_bytes=%llu process_commit_peak_bytes=%llu memory_measured=%u\r\n",
                static_cast<unsigned long long>(stats.payloadRead.load()),static_cast<unsigned long long>(stats.payloadWritten.load()),
                static_cast<unsigned long long>(stats.payloadReused.load()),static_cast<unsigned long long>(stats.manifestRead.load()),
                static_cast<unsigned long long>(stats.manifestWritten.load()),static_cast<unsigned long long>(stats.readMs.load()),
                static_cast<unsigned long long>(stats.writeMs.load()),static_cast<unsigned long long>(memory.PeakWorkingSetSize),
                static_cast<unsigned long long>(memory.PrivateUsage),static_cast<unsigned long long>(memory.PeakPagefileUsage),unsigned(measured));
            DiagnosticLine(line);
            const auto& memo=DiskBakeKeyMemo::stats;
            std::snprintf(line,sizeof(line),"arb0_key_memo hits=%llu misses=%llu unavailable=%llu records_written=%llu\r\n",
                static_cast<unsigned long long>(memo.hits.load()),static_cast<unsigned long long>(memo.misses.load()),
                static_cast<unsigned long long>(memo.unavailable.load()),static_cast<unsigned long long>(memo.recordsWritten.load()));
            DiagnosticLine(line);
        }
        auto& activeScene=campusScene?*campusScene:source;
        const auto result=desktop?RunDesktop(stop,frameSeen,window,input,activeScene,world,jobs,contributions,
                  logo,developer,navigation,diagnostic,orbitProfile,materialProfiles,building?&*building:nullptr):
            RunVr(stop,frameSeen,window,input,config,activeScene,world,jobs,
                  pair?WorldContributions(world,false,true):contributions,logo,navigation,diagnostic,
                  automatedDlss,solarCalibration,shuttleCalibration,
                  passageOwner,orbitProfile,materialProfiles,
                  shuttleAssets?&*shuttleAssets:nullptr,building?&*building:nullptr,buildingLoop,buildingPilot,terrFlora?&*terrFlora:nullptr);
        if(result!=LoopResult::SwitchOutput)break;
        desktop=!desktop;diagnostic.ResetPending();
    }
    jobs.Stop();
    if(PlanetBakeOnly)return 0;
    if(!orbitProfile.LocalFile().empty()){
        std::error_code error;
        if(!std::filesystem::exists(controlProfile,error)&&!error){
            if(!WriteLocalProfile(controlProfile,[&](std::ostream& out){
                out<<"# Remove # from the entries you want to customise.\n";
                std::ifstream defaults{std::filesystem::path(config)};
                for(std::string line;std::getline(defaults,line);)
                    if(line.starts_with("bind.")||line.starts_with("oasis."))out<<"# "<<line<<'\n';
            }))DiagnosticLine("controls_ini=echec_ecriture\r\n");
        }
    }
    if(!automatedDlss&&!sphereDiagnostic&&!materialProfiles.Save())DiagnosticLine("materials_ini=echec_ecriture\r\n");
    if(!orbitProfile.Flush())DiagnosticLine("orbit_profil=echec_ecriture\r\n");
    if(IsSessionForwardTour(LaunchSessionMode())){
        DiagnosticLine(diagnostic.loopCompleted?"resultat=termine\r\n":"resultat=loop_invalide\r\n");
        return diagnostic.loopCompleted?0:1;
    }
    if(IsBench(LaunchSessionMode())){
        const bool complete=diagnostic.benchCompleted&&!loopLogLost.load(std::memory_order_relaxed);
        DiagnosticLine(complete?"bench_result=complete\r\nresultat=termine\r\n":"bench_result=incomplete\r\nresultat=bench_incomplet\r\n");
        return complete?0:1;
    }
    if(LaunchSessionMode()==SessionMode::Prism||LaunchSessionMode()==SessionMode::Lod){
        DiagnosticLine(diagnostic.prismCompleted?"resultat=termine\r\n":LaunchSessionMode()==SessionMode::Lod?"resultat=lod_incomplet\r\n":"resultat=prism_incomplet\r\n");
        return diagnostic.prismCompleted?0:1;
    }
    if(LaunchSessionMode()==SessionMode::Sun){
        DiagnosticLine(diagnostic.sunCompleted?"resultat=termine\r\n":"resultat=sun_incomplet\r\n");
        return diagnostic.sunCompleted?0:1;
    }
    if(mg2Review){
        DiagnosticLine("resultat=mg2_review_termine\r\n");
        return 0;
    }
    if(PlanetBenchmarkKm>0.){
        DiagnosticLine("resultat=planet_benchmark_session_exit\r\n");
        return 0;
    }
    if(!capturePath.empty()){
        if(sphereDiagnostic&&!diagnostic.sphereBaselineCompleted){
            DiagnosticLine("resultat=reference_incomplete\r\n");
            return 1;
        }
        if(!diagnostic.captured){
            DiagnosticLine("capture=aucune\r\nresultat=sans_capture\r\n");
            return 1;
        }
        if(automatedDlss&&!diagnostic.dlssLoopCompleted){
            DiagnosticLine("resultat=sequence_dlss_incomplete\r\n");
            return 1;
        }
        DiagnosticLine("resultat=termine\r\n");
    }
    return 0;
}
void ReportSessionStall(ULONGLONG& lastStallReport,bool& stalled){
    if(!diagnosticLogPath.empty()){
        const auto now=GetTickCount64();
        const auto progress=sessionProgress.load(std::memory_order_acquire);
        const auto delay=progress&&now>=progress?now-progress:0;
        if(delay>=2000&&(!stalled||now-lastStallReport>=5000)){
            char line[192];
            std::snprintf(line,sizeof(line),"blocage_ms=%llu etape=%s derniere_image=%llu\r\n",delay,
                SessionStageName(sessionStage.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(sessionFrame.load(std::memory_order_relaxed)));
            DiagnosticLine(line);
            stalled=true;lastStallReport=now;
        }else if(stalled&&delay<2000){
            DiagnosticLine("reprise=progression\r\n");
            stalled=false;
        }
    }
}

LRESULT CALLBACK OutputWindowProcedure(HWND window,UINT message,WPARAM wparam,LPARAM lparam){
    if(message==WM_INPUT&&continentRawKeyboard){
        RAWINPUT raw{};UINT bytes=sizeof(raw);
        if(GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam),RID_INPUT,&raw,&bytes,sizeof(RAWINPUTHEADER))!=UINT(-1)&&
           raw.header.dwType==RIM_TYPEKEYBOARD){
            const bool down=(raw.data.keyboard.Flags&RI_KEY_BREAK)==0;
            if(raw.data.keyboard.VKey==VK_PRIOR){
                if(down&&!continentKeyDown)continentKeyPresses.fetch_add(1u,std::memory_order_relaxed);
                continentKeyDown=down;
            }else if(raw.data.keyboard.VKey==VK_HOME){
                if(down&&!spectatorHomeDown&&spectatorSession.load(std::memory_order_acquire))CycleSpectator();
                spectatorHomeDown=down;
            }else if(raw.data.keyboard.VKey=='V'){
                if(down&&!bigRedViewDown)bigRedViewPresses.fetch_add(1u,std::memory_order_relaxed);
                bigRedViewDown=down;
            }else if(raw.data.keyboard.VKey=='X'){
                if(down&&!vehicleResetDown)vehicleResetPresses.fetch_add(1u,std::memory_order_relaxed);
                vehicleResetDown=down;
            }
        }
        return DefWindowProcW(window,message,wparam,lparam);
    }
    if(message==SpectatorWindowMessage){
        if(!wparam){ShowWindow(window,SW_HIDE);return 0;}
        if(!spectatorSession.load(std::memory_order_acquire)||
           spectatorRequested.load(std::memory_order_relaxed)!=unsigned(wparam))return 0;
        RECT area{0,0,LONG(LOWORD(lparam)),LONG(HIWORD(lparam))};
        AdjustWindowRectEx(&area,DWORD(GetWindowLongPtrW(window,GWL_STYLE)),FALSE,
                          DWORD(GetWindowLongPtrW(window,GWL_EXSTYLE)));
        SetWindowTextW(window,wparam==2?L"OASIS - SPECTATOR + TOOL":L"OASIS - SPECTATOR");
        SetWindowPos(window,nullptr,0,0,area.right-area.left,area.bottom-area.top,
                     SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        ShowWindow(window,SW_SHOWNOACTIVATE);return 0;
    }
    if(message==OutputWindowMessage){ShowWindow(window,wparam?SW_SHOW:SW_HIDE);if(wparam){SetWindowTextW(window,L"OASIS");SetForegroundWindow(window);}return 0;}
    if(message==WM_CLOSE&&spectatorSession.load(std::memory_order_acquire)){
        spectatorRequested.store(0u,std::memory_order_relaxed);ShowWindow(window,SW_HIDE);return 0;
    }
    if(message==WM_CLOSE){if(rtxVerbose)DiagnosticLine("rtx_stop_request source=WM_CLOSE\r\n");PostQuitMessage(0);return 0;}
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProcW(window,message,wparam,lparam);
}
HWND CreateOutputWindow(HINSTANCE instance){
    WNDCLASSW windowClass{};windowClass.lpfnWndProc=OutputWindowProcedure;windowClass.hInstance=instance;
    windowClass.hCursor=LoadCursorW(nullptr,IDC_ARROW);windowClass.lpszClassName=L"OASIS.Output";
    if(!RegisterClassW(&windowClass))Fail("Desktop window class");
    RECT area{0,0,1280,720};if(!AdjustWindowRect(&area,WS_OVERLAPPEDWINDOW,FALSE))Fail("Desktop window size");
    HWND window=CreateWindowExW(0,windowClass.lpszClassName,L"OASIS",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,area.right-area.left,area.bottom-area.top,nullptr,nullptr,instance,nullptr);
    if(!window)Fail("Desktop window");
    RAWINPUTDEVICE keyboard{0x01,0x06,RIDEV_INPUTSINK,window};
    continentRawKeyboard=RegisterRawInputDevices(&keyboard,1,sizeof(keyboard))!=FALSE;
    DiagnosticLine(continentRawKeyboard?"sf8_keyboard=raw_input_sink\r\n":"sf8_keyboard=polling_fallback\r\n");
    return window;
}
}
