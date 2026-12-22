#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>

namespace OASIS::F15094 {

struct Vec3 { double x, y, z; };
constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
constexpr Vec3 operator*(Vec3 a, double b) { return {a.x*b, a.y*b, a.z*b}; }
constexpr Vec3 operator*(double b, Vec3 a) { return a*b; }

inline constexpr double pi = 3.14159265358979323846;
inline constexpr double wheelbaseM = 116.8 * .0254;
inline constexpr double trackM = 1.626;
inline constexpr double axleZ = .7379 / 2.0;
inline constexpr double ballDiameterM = .0508;
inline constexpr double maxFrontJounceM = .065;
inline constexpr double maxFrontDroopM = .045;
inline constexpr double maxRearJounceM = .074;
inline constexpr double maxRearDroopM = .052;

enum class Gear { Reverse = -1, Neutral = 0, First, Second, Third, Fourth, Fifth };

// Poses are in the unmirrored glTF coordinates, +X right / +Y up / -Z forward.
struct Sink {
    virtual ~Sink() = default;

    // Rotate on top of the bind local orientation about the supplied local axis.
    virtual void rotate(std::string_view node, Vec3 axis, double radians) = 0;

    // Add to the bind translation, measured in the immediate parent's axes.
    virtual void move(std::string_view node, Vec3 delta) = 0;

    // Put the node's origin at anchorA and point its local +Y toward anchorB,
    // in chassis coordinates. Preserve bind roll via the shortest arc from
    // bind aim. Stretch only Y, if requested, by current / bind distance.
    virtual void aim(std::string_view node, Vec3 anchorA, Vec3 anchorB, bool stretch) = 0;

    // Resolve Compression and Détente per mesh. Weight is in [0,1].
    virtual void morph(std::string_view node, unsigned target, double weight) = 0;

    // Ordered deltas in the local shifter frame, first across, then fore-aft.
    virtual void shift(double acrossRadians, double foreAftRadians) = 0;
};

struct Controls {
    double steeringWheelRadians{}; // Positive to the driver's right.
    double throttle{}, clutch{}, brake{};   // 0…1, from the player's controls.
    Gear gear{Gear::Neutral};
    std::array<double,4> jounceM{};         // FL, FR, RL, RR. Positive upwards.
};

struct Speeds {
    double crankRpm{};     // Signed. Read from the independent engine simulation.
    double gearboxInputRpm{};
    double gearboxOutputRpm{};
    double propShaftRpm{};
    std::array<double,4> wheelRpm{};        // FL, FR, RL, RR. Positive forward.
};

struct Angles {
    double crank{}, gearboxInput{}, gearboxOutput{}, propShaft{};
    std::array<double,4> wheel{};
    std::array<double,4> bearing{};  // cage, in order L inner, L outer, R inner, R outer
    std::array<double,4> roller{};   // rotation per roller, same order
    std::array<double,2> rearBearing{};
    double carrierBearing{};
    double pinion{};
    double carrier{};
    double layshaft{};
    double fan{}, alternator{}, steeringPump{};
};

namespace detail {

constexpr Vec3 gltf(Vec3 p) { return {p.x, p.z, -p.y}; }
inline double length(Vec3 p) { return std::hypot(std::hypot(p.x,p.y),p.z); }

inline Vec3 aroundY(Vec3 v, double t) {
    return {v.x*std::cos(t)+v.z*std::sin(t), v.y, -v.x*std::sin(t)+v.z*std::cos(t)};
}

inline Vec3 aroundZ(Vec3 v, double t) {
    return {v.x*std::cos(t)-v.y*std::sin(t), v.x*std::sin(t)+v.y*std::cos(t), v.z};
}

inline double finite(double x) { return std::isfinite(x) ? x : 0.; }
inline double unit(double x) { return std::clamp(finite(x), 0., 1.); }

inline double angle(double before, double rpm, double dt) {
    return std::remainder(finite(before + finite(rpm) * (2*pi/60) * dt), 2*pi);
}

inline constexpr std::array<std::string_view,4> wheel{
    "F150_SPIN_FL","F150_SPIN_FR","F150_SPIN_RL","F150_SPIN_RR"
};
inline constexpr std::array<std::string_view,2> beam{"F150_BEAM_L","F150_BEAM_R"};
inline constexpr std::array<std::string_view,2> knuckle{"F150_KNUCKLE_L","F150_KNUCKLE_R"};
inline constexpr std::array<std::string_view,2> radius{"F150_RADIUS_ARM_L","F150_RADIUS_ARM_R"};
inline constexpr std::array<std::string_view,2> tie{"F150_TIE_ROD_L","F150_TIE_ROD_R"};
inline constexpr std::array<std::string_view,2> slide{"F150_CALIPER_SLIDE_L","F150_CALIPER_SLIDE_R"};
inline constexpr std::array<std::string_view,2> piston{"F150_CALIPER_PISTON_L","F150_CALIPER_PISTON_R"};
inline constexpr std::array<std::string_view,2> coil{"F150_COIL_MESH_L","F150_COIL_MESH_R"};
inline constexpr std::array<std::array<std::string_view,5>,2> leaf{{
    {"Lame à ressort L 1","Lame à ressort L 2","Lame à ressort L 3","Lame à ressort L 4","Lame à ressort L 5"},
    {"Lame à ressort R 1","Lame à ressort R 2","Lame à ressort R 3","Lame à ressort R 4","Lame à ressort R 5"}
}};
inline constexpr std::array<std::string_view,4> damper{"F150_SHOCK_FL","F150_SHOCK_FR","F150_SHOCK_RL","F150_SHOCK_RR"};
inline constexpr std::array<std::string_view,4> damperRod{
    "F150_SHOCK_FL_ROD","F150_SHOCK_FR_ROD","F150_SHOCK_RL_ROD","F150_SHOCK_RR_ROD"
};
inline constexpr std::array<std::string_view,4> cage{
    "F150_BRG_L_INNER_CAGE","F150_BRG_L_OUTER_CAGE","F150_BRG_R_INNER_CAGE","F150_BRG_R_OUTER_CAGE"
};
inline constexpr std::array<std::string_view,2> axleBearing{"F150_REAR_BRG_L","F150_REAR_BRG_R"};
inline constexpr std::array<std::string_view,2> diffBearing{"F150_DIFF_BRG_L","F150_DIFF_BRG_R"};
inline constexpr std::array<std::array<std::string_view,2>,2> shoe{{
    {"F150_REAR_SHOE_L_1","F150_REAR_SHOE_L_2"},
    {"F150_REAR_SHOE_R_1","F150_REAR_SHOE_R_2"}
}};
inline constexpr std::array<std::string_view,6> enginePiston{
    "F150_PISTON_1","F150_PISTON_2","F150_PISTON_3","F150_PISTON_4","F150_PISTON_5","F150_PISTON_6"
};
inline constexpr std::array<std::string_view,6> conrod{
    "F150_CONROD_1","F150_CONROD_2","F150_CONROD_3","F150_CONROD_4","F150_CONROD_5","F150_CONROD_6"
};

inline constexpr std::array<std::array<std::string_view,16>,4> rollers{{
    {
        "F150_BRG_L_INNER_ROLLER_01", "F150_BRG_L_INNER_ROLLER_02", "F150_BRG_L_INNER_ROLLER_03", "F150_BRG_L_INNER_ROLLER_04",
        "F150_BRG_L_INNER_ROLLER_05", "F150_BRG_L_INNER_ROLLER_06", "F150_BRG_L_INNER_ROLLER_07", "F150_BRG_L_INNER_ROLLER_08",
        "F150_BRG_L_INNER_ROLLER_09", "F150_BRG_L_INNER_ROLLER_10", "F150_BRG_L_INNER_ROLLER_11", "F150_BRG_L_INNER_ROLLER_12",
        "F150_BRG_L_INNER_ROLLER_13", "F150_BRG_L_INNER_ROLLER_14", "F150_BRG_L_INNER_ROLLER_15", "F150_BRG_L_INNER_ROLLER_16"
    },
    {
        "F150_BRG_L_OUTER_ROLLER_01", "F150_BRG_L_OUTER_ROLLER_02", "F150_BRG_L_OUTER_ROLLER_03", "F150_BRG_L_OUTER_ROLLER_04",
        "F150_BRG_L_OUTER_ROLLER_05", "F150_BRG_L_OUTER_ROLLER_06", "F150_BRG_L_OUTER_ROLLER_07", "F150_BRG_L_OUTER_ROLLER_08",
        "F150_BRG_L_OUTER_ROLLER_09", "F150_BRG_L_OUTER_ROLLER_10", "F150_BRG_L_OUTER_ROLLER_11", "F150_BRG_L_OUTER_ROLLER_12",
        "F150_BRG_L_OUTER_ROLLER_13", "F150_BRG_L_OUTER_ROLLER_14"
    },
    {
        "F150_BRG_R_INNER_ROLLER_01", "F150_BRG_R_INNER_ROLLER_02", "F150_BRG_R_INNER_ROLLER_03", "F150_BRG_R_INNER_ROLLER_04",
        "F150_BRG_R_INNER_ROLLER_05", "F150_BRG_R_INNER_ROLLER_06", "F150_BRG_R_INNER_ROLLER_07", "F150_BRG_R_INNER_ROLLER_08",
        "F150_BRG_R_INNER_ROLLER_09", "F150_BRG_R_INNER_ROLLER_10", "F150_BRG_R_INNER_ROLLER_11", "F150_BRG_R_INNER_ROLLER_12",
        "F150_BRG_R_INNER_ROLLER_13", "F150_BRG_R_INNER_ROLLER_14", "F150_BRG_R_INNER_ROLLER_15", "F150_BRG_R_INNER_ROLLER_16"
    },
    {
        "F150_BRG_R_OUTER_ROLLER_01", "F150_BRG_R_OUTER_ROLLER_02", "F150_BRG_R_OUTER_ROLLER_03", "F150_BRG_R_OUTER_ROLLER_04",
        "F150_BRG_R_OUTER_ROLLER_05", "F150_BRG_R_OUTER_ROLLER_06", "F150_BRG_R_OUTER_ROLLER_07", "F150_BRG_R_OUTER_ROLLER_08",
        "F150_BRG_R_OUTER_ROLLER_09", "F150_BRG_R_OUTER_ROLLER_10", "F150_BRG_R_OUTER_ROLLER_11", "F150_BRG_R_OUTER_ROLLER_12",
        "F150_BRG_R_OUTER_ROLLER_13", "F150_BRG_R_OUTER_ROLLER_14"
    },
}};

inline void springWeights(Sink& sink, std::string_view node, double jounce,
                          double compressM, double droopM) {
    sink.morph(node, 0, unit(jounce / compressM));
    sink.morph(node, 1, unit(-jounce / droopM));
}

inline void strut(Sink& sink, std::size_t i, Vec3 top, Vec3 rest, Vec3 current) {
    sink.aim(damper[i], gltf(top), gltf(current), false);
    sink.move(damperRod[i], {0, length(current-top)-length(rest-top), 0});
}

inline void front(Sink& sink, const Controls& c, const Angles& a, double brake) {
    constexpr Vec3 pitman{-.353,.344,.392}, pitmanEnd{-.325,.228,.369};
    constexpr Vec3 dragEnd{.271,.161,.349};
    const double turn = std::clamp(finite(c.steeringWheelRadians), -1.55*2*pi, 1.55*2*pi);
    const double steer = turn / (1.55*2*pi) * .42;
    // Ackermann targets from the vehicle wheelbase and the designed wheel track.
    const double tangent = std::tan(steer);
    const double pitAngle = -1.34*steer;
    const Vec3 dragA = pitman+aroundZ(pitmanEnd-pitman,pitAngle);
    const Vec3 dragB = dragEnd+(dragA-pitmanEnd);
    sink.rotate("F150_STEERING_WHEEL",gltf({0,.785,-.619}),turn);
    sink.rotate("F150_PITMAN",gltf({0,0,1}),pitAngle);
    sink.aim("F150_DRAG_LINK",gltf(dragA),gltf(dragB),false);
    for (std::size_t i=0;i<2;++i) {
        const double side = 2.*double(i)-1.;
        const double jounce = std::clamp(finite(c.jounceM[i]),-maxFrontDroopM,maxFrontJounceM);
        const double yAngle = -side*std::asin(jounce/(trackM/2+.193));
        const double zAngle = -std::atan2(tangent,1.-side*.5*trackM/wheelbaseM*tangent);
        const Vec3 hinge{-side*.193,.050*side,.312};
        const Vec3 upright{side*(trackM/2-.119),-.015,axleZ};
        const Vec3 arm{side*.685,.145,axleZ-.029};
        const auto onBeam = [=](Vec3 v) { return hinge+aroundY(v-hinge,yAngle); };
        const Vec3 tieEnd = onBeam(upright+aroundZ(arm-upright,zAngle));
        sink.rotate(beam[i],gltf({0,1,0}),yAngle);
        sink.rotate(knuckle[i],gltf({0,0,1}),zAngle);
        sink.rotate(wheel[i],{-1,0,0},a.wheel[i]);
        sink.aim(tie[i],gltf(i==0 ? dragA : dragB),gltf(tieEnd),true);
        const Vec3 anchor{side*.413,-.758,.331};
        const Vec3 beamArm{side*.559,-.051,.343};
        sink.aim(radius[i],gltf(anchor),gltf(onBeam(beamArm)),false);
        const Vec3 shockTop{side*.538,-.182,.732};
        const Vec3 shockEye{side*.550,-.177,.377};
        strut(sink,i,shockTop,shockEye,onBeam(shockEye));
        springWeights(sink,coil[i],jounce,maxFrontJounceM,maxFrontDroopM);
        sink.move(slide[i], {-side*.00045*brake,0,0});
        sink.move(piston[i],{side*.00115*brake,0,0});
        for (std::size_t layer=0;layer<2;++layer) {
            const auto k=2*i+layer;
            sink.rotate(cage[k],{-1,0,0},a.bearing[k]);
            const unsigned n=layer==0 ? 16u : 14u;
            for (unsigned roller=0;roller<n;++roller) {
                const double theta = 2*pi*double(roller)/double(n);
                const auto local=gltf({side,.132*std::cos(theta),.132*std::sin(theta)});
                sink.rotate(rollers[k][roller],local,a.roller[k]);
            }
        }
    }
}

inline void rear(Sink& sink, const Controls& c, const Angles& a, double brake) {
    constexpr Vec3 rear{0,-wheelbaseM,axleZ};
    const double l = std::clamp(finite(c.jounceM[2]),-maxRearDroopM,maxRearJounceM);
    const double r = std::clamp(finite(c.jounceM[3]),-maxRearDroopM,maxRearJounceM);
    const Vec3 shift{0,0,.5*(l+r)};
    const double roll = -std::asin((r-l) / trackM);
    const auto onAxle = [&](Vec3 p) { return rear+shift+aroundY(p-rear,roll); };
    sink.move("F150_REAR_AXLE",gltf(shift));
    sink.rotate("F150_REAR_AXLE",gltf({0,1,0}),roll);
    for (std::size_t i=0;i<2;++i) {
        const auto k=i+2;
        const double side=2.*double(i)-1.;
        const Vec3 top{side*.370,rear.y+.216*side,.609};
        const Vec3 eye{side*.544,rear.y-.115*side,axleZ-.050};
        strut(sink,k,top,eye,onAxle(eye));
        for (auto name : leaf[i]) springWeights(sink,name,i==0 ? l : r,maxRearJounceM,maxRearDroopM);
        sink.rotate(wheel[k],{-1,0,0},a.wheel[k]);
        sink.rotate(axleBearing[i],{-1,0,0},a.rearBearing[i]);
        sink.rotate(diffBearing[i],{-1,0,0},a.carrierBearing);
        sink.rotate(shoe[i][0],{1,0,0},.015*brake);
        sink.rotate(shoe[i][1],{1,0,0},-.015*brake);
    }
    constexpr Vec3 out{1.8*.0254,-1.455-.040,.636};
    constexpr Vec3 pinion{1.8*.0254*.35,-wheelbaseM+.198,axleZ+.048};
    sink.aim("F150_PROP_ALIGN",gltf(out),gltf(onAxle(pinion)),false);
    sink.rotate("F150_PROP_SPIN",{0,1,0},a.propShaft);
    sink.rotate("F150_PINION",gltf({0,-1,0}),a.pinion);
    sink.rotate("F150_DIFF_CARRIER",{-1,0,0},a.carrier);
}

inline void motor(Sink& s, const Angles& a) {
    s.rotate("F150_CRANK",gltf({0,1,0}),a.crank);
    s.rotate("F150_PUMP_FAN",gltf({0,1,0}),a.fan);
    s.rotate("F150_ALT",gltf({0,1,0}),a.alternator);
    s.rotate("F150_PS_PULLEY",gltf({0,1,0}),a.steeringPump);
    s.rotate("F150_GEAR_INPUT",gltf({0,1,0}),a.gearboxInput);
    s.rotate("F150_GEAR_OUTPUT",gltf({0,1,0}),a.gearboxOutput);
    s.rotate("F150_LAYSHAFT",gltf({0,1,0}),a.layshaft);
    constexpr double x=1.8*.0254, z=.636, rod=.1577, rad=3.98*.0254/2;
    constexpr std::array<double,6> throws{0,2*pi/3,4*pi/3,4*pi/3,2*pi/3,0};
    for(std::size_t i=0;i<throws.size();++i) {
        const double y=.164-.113*double(i);
        const auto lift = [&](double t) {
            const double dx=rad*std::sin(t);
            return rad*std::cos(t)+std::sqrt(rod*rod-dx*dx);
        };
        const double t=throws[i]+a.crank;
        const Vec3 crankPin{x+rad*std::sin(t),y,z+rad*std::cos(t)};
        const Vec3 wrist{x,y,z+lift(t)};
        s.move(enginePiston[i],gltf({0,0,lift(t)-lift(throws[i])}));
        s.aim(conrod[i],gltf(crankPin),gltf(wrist),false);
    }
}
} // namespace detail

class Rig {
    Angles phase_{};

public:
    const Angles& angles() const { return phase_; }

    // Optional phase seed from a saved vehicle state or from the host clock.
    void reset(const Angles& phase = {}) { phase_ = phase; }

    // No torque is computed here. All powertrain speeds come from the host.
    void update(Sink& s, const Controls& c, const Speeds& rpm, double deltaSeconds) {
        using namespace detail;
        const double dt=std::max(0., finite(deltaSeconds));
        phase_.crank=angle(phase_.crank,rpm.crankRpm,dt);
        phase_.gearboxInput=angle(phase_.gearboxInput,rpm.gearboxInputRpm,dt);
        phase_.gearboxOutput=angle(phase_.gearboxOutput,rpm.gearboxOutputRpm,dt);
        phase_.propShaft=angle(phase_.propShaft,rpm.propShaftRpm,dt);
        phase_.pinion=angle(phase_.pinion,rpm.propShaftRpm,dt);
        const double carrierRpm=.5*finite(rpm.wheelRpm[2])+.5*finite(rpm.wheelRpm[3]);
        phase_.carrier=angle(phase_.carrier,carrierRpm,dt);
        phase_.carrierBearing=angle(phase_.carrierBearing,.47*carrierRpm,dt);
        phase_.layshaft=angle(phase_.layshaft,-1.15*rpm.gearboxInputRpm,dt);
        phase_.fan=angle(phase_.fan,.83*rpm.crankRpm,dt);
        phase_.alternator=angle(phase_.alternator,1.8*rpm.crankRpm,dt);
        phase_.steeringPump=angle(phase_.steeringPump,1.35*rpm.crankRpm,dt);
        for (std::size_t i=0;i<2;++i) {
            phase_.rearBearing[i]=angle(phase_.rearBearing[i],.47*rpm.wheelRpm[i+2],dt);
        }
        for (std::size_t i=0;i<4;++i) {
            phase_.wheel[i]=angle(phase_.wheel[i],rpm.wheelRpm[i],dt);
            const std::size_t frontSide=i/2;
            phase_.bearing[i]=angle(phase_.bearing[i],.45*rpm.wheelRpm[frontSide],dt);
            phase_.roller[i]=angle(phase_.roller[i],-2.0*rpm.wheelRpm[frontSide],dt);
        }

        const double brake=unit(c.brake);
        const double clutch=unit(c.clutch);
        const double pedal=unit(c.throttle);
        s.rotate("F150_PEDAL_BRAKE",{1,0,0},.245*brake);
        s.rotate("F150_PEDAL_CLUTCH",{1,0,0},.320*clutch);
        s.rotate("F150_PEDAL_THROTTLE",{1,0,0},.310*pedal);
        s.rotate("F150_THROTTLE_BODY",{1,0,0},-1.31*pedal);
        s.move("F150_BRAKE_PUSHROD",{0,0,-.024*brake});
        s.move("F150_CLUTCH_RELEASE",{0,0,-.010*clutch});
        switch (c.gear) {
        case Gear::Reverse: s.shift(.19,-.27); break;
        case Gear::First: s.shift(-.19,.27); break;
        case Gear::Second: s.shift(-.19,-.27); break;
        case Gear::Third: s.shift(0,.27); break;
        case Gear::Fourth: s.shift(0,-.27); break;
        case Gear::Fifth: s.shift(.19,.27); break;
        default: s.shift(0,0); break;
        }
        front(s,c,phase_,brake);
        rear(s,c,phase_,brake);
        motor(s,phase_);
    }
};
} // namespace OASIS::F15094
