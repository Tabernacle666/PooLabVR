#pragma once
#include "InputSystem.h"
#include "SolarPassage.h"
#include "EarthGeo.h"
#include "EarthTourCamera.h"
#include <map>
#include "OrganicTube.h"
#include "TreeClimbing.h"
#include "BuildingSession.h"
#include <filesystem>
namespace OASIS {
struct VrInputActions {
    ActionSetId navigationSet{},interactionSet{},trackingSet{},shuttleSet{};
    ActionId move{},turn{},recenter{},heightUp{},heightDown{},gravity{},noclip{};
    ActionId grab{},primary{},secondary{},touch{},physical{},proximity{},equipRightTool{},shuttle{},capture{},next{},quit{},feedback{};
    ActionId vehicleRearBrake{},handPose{},aimPose{},shuttleMixReset{},shuttleOptions{},shuttleOptionsPage{},shuttleSystems{},shuttleCalibrate{},shuttleBrake{};
};
const VrInputActions& StandardVrActions() noexcept;
void DeclareStandardVrInputActions(InputSystem& input);
struct LocomotionSettings {
    enum class Reference {Head,LeftHand,RightHand,World};
    Reference reference{Reference::Head};
    float speed{1.35f},yawSpeed{1.35f};
    float heightSpeed{0.55f},heightMin{-1.25f},heightMax{1.25f};
};
class OrbitTool;
class BuildingCampus;
class ShuttlePilot;
class BetaVehicleManager;
struct XRFrame;
class StandardVrInput {
    Tour::Selection selection_;
    Tour::Guide guide_;
    Tour::Route tour_;
    Tour::Playback playback_;
    Tour::Controls axes_;
    std::filesystem::path cameraFolder_;
    std::map<std::string,Tour::Camera> cameras_;
    bool reachPending_{},tourEnabled_{},advanceTour_{},photoRequested_{};
    enum class PhotoState {None,Pending,Saved,Failed};
    PhotoState photoState_{};
    void AdjustTour(double elapsed);
    void StartVisit(const Pose& raw);
    bool ReadTourPad(const Pose& raw);
    LocomotionSettings locomotion_;
    OrbitTool* orbit_{};
    BuildingCampus* building_{};
    bool buildingGravity_{true};
    int liftStick_{};
    int64_t buildingTime_{};
    ShuttlePilot* shuttle_{};
    BetaVehicleManager* vehicles_{};
    bool vehicleInteractionBlocked_{};
    struct PcSeat {
        std::optional<OfficePcStation> station;
        Pose standingRig{},seatedRig{};
        float travel{};
        bool mouseHeld{},returning{},waitRelease{};
        int64_t lastTime{};
        std::optional<XMFLOAT3> lastMouse;
        XMFLOAT2 mouseSlide{};
    } pc_;
    bool OfficePcFrame(FrameInput&,const Pose*,XMFLOAT4X4&,bool allow);
    bool shuttleSeatTransition_{},shuttleReturn_{},shuttleCancel_{};
    XMFLOAT4X4 shuttleBoardFrom_{};
    WorldPoint shuttleBoardOrigin_{};
    int64_t locomotionTime_{},pauseLastDisplay_{};uint64_t trackingRevision_{};
    bool pauseResumeGuard_{};
    void PauseFrame(FrameInput&,const Pose*,XMFLOAT4X4&);
    float heightOffset_{};
    int stance_{3};
    int64_t nextStanceStep_{};
    TreeClimbing climbing_;
    bool climbingOwnsFrame_{},climbingLanded_{};
    bool betaPostureEnabled_{};
    unsigned betaPosture_{}; // standing, crouched, prone
    float betaPostureOffset_{};
    Pose initialPose_{};
    std::optional<Pose> respawnPending_;
    bool globeRequested_{};
    bool respawnGripLock_{};
    bool initialPosePending_{};
    bool locomotionFocused_{},anchored_{},anchorPending_{true},locomotionEnabled_{},heightAdjustEnabled_{};
    bool spectacleEnabled_{},trackingContinuous_{};
    bool hasLastHead_{};
    XMFLOAT3 lastHead_{};
    bool solarSystem_{},solarRecenterPending_{},solarEntryBrake_{};
    int64_t solarOrigin_{};
    double lastSolarTime_{-1.};
    Pose lastSolarRaw_{};
    SolarPassage solarPassage_;
    bool globeStartPending_{true};
    EarthFlight earthFlight_{PedestrianEyeHeight};
    double EarthFloor(WorldPoint point)const;
    bool landingRelease_{};
    void PrepareArrival(bool guided=false);
    void MoveEarthView(const FrameInput&,double elapsed);
    bool tubeEnabled_{},tubeInside_{},tubeExitPending_{};
    XMFLOAT3 tubePortal_{},tubeBody_{},tubeRawPivot_{};
    float tubePortalYaw_{};
    XMFLOAT4X4 tubePortalTransform_{},tubeTracking_{};
    Pose tubeRespawn_{},tubeLastRaw_{};
    double tubeZ_{};int64_t tubeEpoch_{};
    void TubeFrame(FrameInput&,const Pose*,XMFLOAT4X4&);
    void EnterTube(FrameInput&,const Pose&,XMFLOAT3,XMFLOAT4X4&);
    bool sessionTour_{},sessionTourStarted_{},sessionTourFixed_{},prismTour_{};
    int64_t prismOrigin_{};
    double prismElapsed_{};
    bool lodTour_{};
    bool benchmarkForward_{};
    bool chokepoint_{};
    Pose chokepointStart_{};
    int64_t chokepointOrigin_{};
    double benchmarkCommanded_{};
    double benchmarkMetersPerSecond_{5./3.6};
    float lodDistance_{};
    double sessionTourElapsed_{},sessionTourOrigin_{-1.},sessionTourDuration_{24.};

    SpectaclePassage spectacle_;
    void Anchor(const Pose&,bool,XMFLOAT4X4&);
    VrTravel Locomotion(const FrameInput&,const Pose&,FXMMATRIX,XMFLOAT2 turn,std::optional<double> earthFloor={});
    void SolarFrame(FrameInput&,const Pose*,XMFLOAT4X4&,XMFLOAT2 turn,bool recenter,bool boardShuttle,int liftStep);
public:
    bool LoadConfiguration(const std::wstring&,const std::filesystem::path& user={});
    void SetNavigationOptions(bool locomotion,bool heightAdjust)noexcept{locomotionEnabled_=locomotion;heightAdjustEnabled_=heightAdjust;if(!locomotion&&!heightAdjust){locomotionTime_=0;locomotionFocused_=false;}}
    void SetLocomotionEnabled(bool enabled)noexcept{SetNavigationOptions(enabled,heightAdjustEnabled_);}
    void EnableOrganicTube(XMFLOAT3 p,const Pose& spawn,float yaw=0.f){
        tubeEnabled_=true;tubePortal_=p;tubeRespawn_=spawn;tubePortalYaw_=yaw;
        XMStoreFloat4x4(&tubePortalTransform_,OrganicPortalTransform(p,yaw));
    }
    bool OrganicInside()const noexcept{return tubeInside_;}
    void ExitOrganicTube()noexcept{tubeExitPending_=tubeInside_;}
    void SetBetaPosture(bool enabled)noexcept{betaPostureEnabled_=enabled;}
    void BindClimbing(const SceneData& scene,const WorldRegistry& world){climbing_.Bind(scene,world);}
    bool ClimbingOwnsFrame()const noexcept{return climbingOwnsFrame_;}
    std::array<uint32_t,2> ForestSpomTargets()const{return climbing_.ForestSpomTargets();}
    bool ClimbingLanded()const noexcept{return climbingLanded_;}
    bool GravityEnabled()const noexcept{return buildingGravity_;}
    unsigned Posture()const noexcept{return betaPosture_;}
    void ApplyClimbingGloves(std::array<std::optional<Pose>,HandCount>& gloves)const{climbing_.ApplyGloves(gloves);}
    template<class Eyes>
    void SetEarthFov(const Eyes& eyes,unsigned count){earthFlight_.SetFov(eyes,count);}
    void EnableTourPad(bool enabled,const std::filesystem::path& folder);
    const Tour::Selection* TourPhoto()const{
        return photoRequested_&&tour_.active&&!tour_.Moving()&&selection_.Site()?&selection_:nullptr;
    }
    void PhotoResult(bool ok){
        if(photoState_==PhotoState::Pending&&!photoRequested_)photoState_=ok?PhotoState::Saved:PhotoState::Failed;
    }
    void RememberCamera(const Tour::Camera& camera){
        cameras_[Tour::Key(*selection_.Site())]=camera;
        photoRequested_=false;
    }
    void PlaceTourSign(XRFrame&)const;
    WorldPoint PrismFocus(WorldPoint viewer,const Planet& body)const{
        if(tour_.active&&selection_.Site()&&EarthInHand()){
            const auto* site=selection_.Site();
            return EarthGeo::Direction(site->lat,site->lon);
        }
        if(EarthInHand()&&!earthFlight_.Landing()&&body.Altitude(viewer)>=earthFlight_.Exit())return {};
        return viewer-body.center;
    }
    bool Landing()const{return earthFlight_.Landing();}
    WorldPoint EarthHead()const{return solarPassage_.WorldHead();}
    bool EarthInHand()const{return earthFlight_.Active();}
    void PlaceEarthGloves(std::array<std::optional<Pose>,HandCount>& gloves,
                          std::array<RelativePoint,HandCount>& low)const;
    void RequestGlobe()noexcept{globeRequested_=true;}
    bool GlobeMenuActive()const{return globeRequested_||globeStartPending_||(EarthInHand()&&!earthFlight_.Landing());}
    void RequestRespawn(const Pose& pose)noexcept{respawnPending_=pose;}
    void SetInitialPose(const Pose& pose)noexcept{
        tour_.active=false;
        earthFlight_.Reset();
        initialPose_=pose;initialPosePending_=anchorPending_=true;
    }
    void EnableSessionTour(double duration) noexcept {sessionTour_=true;sessionTourDuration_=duration;}
    void EnableFixedSessionTour(double seconds) noexcept {sessionTour_=true;sessionTourFixed_=true;sessionTourElapsed_=seconds;}
    void StartSessionTour() noexcept {sessionTourStarted_=true;}
    void EnablePrismTour() noexcept {sessionTour_=true;prismTour_=true;}
    void EnableChokepoint(const Pose& start)noexcept{chokepoint_=true;chokepointStart_=start;}
    void StartChokepoint(int64_t origin)noexcept{if(!chokepointOrigin_)chokepointOrigin_=origin;}
    void SetBenchmarkForward(bool enabled)noexcept{benchmarkForward_=enabled;}
    void SetBenchmarkSpeedKmh(double kmh)noexcept{benchmarkMetersPerSecond_=kmh/3.6;}
    double BenchmarkCommanded()const noexcept{return benchmarkCommanded_;}
    void EnableLodTour() noexcept {lodTour_=true;prismElapsed_=-1.;}
    void StartPrismTour() noexcept {if(!prismOrigin_)prismOrigin_=QpcCounter();}
    double PrismElapsed()const noexcept{return prismElapsed_;}
    float LodDistance()const noexcept{return lodDistance_;}
    double SessionTourElapsed() const noexcept {return sessionTourElapsed_;}
    void StartSolarSystem(int64_t origin=0)noexcept{
        solarSystem_=true;solarOrigin_=origin;solarRecenterPending_=solarEntryBrake_=false;
        anchored_=false;trackingContinuous_=false;
    }
    void SetSpectaclePassage(bool enabled,uint32_t count=1u)noexcept{
        spectacleEnabled_=enabled;spectacle_.SetCount(count);
    }
    void SetBuilding(BuildingCampus* building)noexcept{building_=building;}
    void SetOrbitTool(OrbitTool* orbit)noexcept{orbit_=orbit;}
    void SetShuttlePilot(ShuttlePilot* pilot) noexcept {shuttle_=pilot;}
    void SetVehicles(BetaVehicleManager* vehicles) noexcept {vehicles_=vehicles;}
    void SetVehicleInteractionBlocked(bool blocked) noexcept {vehicleInteractionBlocked_=blocked;}
    bool LocomotionEnabled()const noexcept{return locomotionEnabled_;}
    bool HeightAdjustEnabled()const noexcept{return heightAdjustEnabled_;}
    TrackingMapping Mapping();
    bool Frame(FrameInput&,const Pose*,bool,XMFLOAT4X4&);
    void Event(TrackingEvent);
};
}
