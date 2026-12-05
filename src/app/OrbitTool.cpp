#include "OrbitTool.h"
#include "VrInputMapping.h"
#include "Graphics.h"
#include <string>
#include <string_view>
#include <iterator>
namespace OASIS {
namespace {
XMUINT4 PackOrbitText(std::string_view text){
    std::array<uint32_t,4> bits{};
    for(size_t i=0;i<std::min(text.size(),size_t(16));++i)
        bits[i/4]|=uint32_t(static_cast<unsigned char>(text[i]))<<(8*(i%4));
    return {bits[0],bits[1],bits[2],bits[3]};
}


constexpr const char* Rows[]={"FRAMETIME","FPS","GPU MS","DIRECT COMPUTE","VRAM","POSITION"};
std::string Value(const char* label,float v){char b[64];if(v<0.f)std::snprintf(b,sizeof(b),"%s -",label);else std::snprintf(b,sizeof(b),"%s %.2f",label,double(v));return b;}
}
OrbitTool::OrbitTool(){
    for(auto& v:display_.shellHistory)v={-1,-1,0,-1};
    for(auto& v:display_.shellGpuHistory)v={-1,-1,-1,-1};
    Refresh();
}
void OrbitTool::UpdatePointer(const PoseActionState& aim,FXMMATRIX model){
    const auto previous=display_.hover;
    display_.hover=OrbitControl::None;
    display_.pointer.reset();
    const auto inverse=XMMatrixInverse(nullptr,model);
    const auto forward=Sub(Transform({0,0,1},aim.pose),aim.pose.p);
    XMFLOAT3 origin,direction;
    XMStoreFloat3(&origin,XMVector3TransformCoord(XMLoadFloat3(&aim.pose.p),inverse));
    XMStoreFloat3(&direction,XMVector3TransformNormal(XMLoadFloat3(&forward),inverse));
    if(direction.z<=.15f*Length(direction)||origin.z>=-.44f)return;
    const XMFLOAT2 slope{direction.x/direction.z,direction.y/direction.z};
    const XMFLOAT2 intercept{origin.x-slope.x*origin.z,origin.y-slope.y*origin.z};
    const float faceDistance=(-.64f-origin.z)/direction.z;
    if(faceDistance>=0.f&&faceDistance<=1.2f)
        display_.pointer=XMFLOAT4{intercept.x,intercept.y,slope.x,slope.y};

    float best=1.f;
    for(const auto& zone:OrbitControlZones){
        if(zone.control!=OrbitControl::Select&&zone.control!=OrbitControl::Aux)continue;
        if(zone.control==OrbitControl::Aux&&row_!=1u)continue;
        // The preview catalogue and AUX are available independently of live features.
        const float t=(zone.front-origin.z)/direction.z;
        if(t<0.f||t>1.2f)continue;
        const float dx=(intercept.x+slope.x*zone.front-zone.center.x)/zone.halfSize.x;
        const float dy=(intercept.y+slope.y*zone.front-zone.center.y)/zone.halfSize.y;
        const float distance=dx*dx+dy*dy;
        if(zone.control==previous&&distance<=1.35f){
            display_.hover=previous;
            break;
        }
        if(distance<best){
            best=distance;
            display_.hover=zone.control;
        }
    }
}


void OrbitTool::Refresh(){
    display_.shellMeta={3u,row_,view_,row_==1u?2u:1u};
    const bool gpu=row_==2u||row_==3u;
    const bool graph=row_==0u||gpu;
    display_.shellContext={0u,graph?1u:row_==1u?7u:0u,1u|(count_?8u:0u)|(gpu?16u:0u)|(row_==3u?32u:0u)|(display_.locked==OrbitControl::Aux?2u:0u),0u};
    display_.shellRows={};for(unsigned i=0;i<std::size(Rows);++i)display_.shellRows[i]=PackOrbitText(Rows[i]);
    display_.shellInfo={PackOrbitText(Rows[row_]),PackOrbitText("PERFORMANCE"),PackOrbitText("SELECT / AUX"),{}};
}
bool OrbitTool::ReadInput(const FrameInput& input){
    const auto& a=StandardVrActions();
    const auto left=VrGlovePose(input.PoseState(a.handPose,0),0);
    const auto& aim=input.PoseState(a.aimPose,1);
    const bool canPoint=input.focused&&left&&aim.tracked;
    if(canPoint)UpdatePointer(aim,PhosphorOrbitModel(*left));
    else{display_.hover=OrbitControl::None;display_.pointer.reset();}
    const auto stick=input.Vector(a.turn);
    const bool neutral=std::hypot(stick.x,stick.y)<=.16f;
    if(!canPoint||!input.Down(a.grab,1)){
        if(display_.locked!=OrbitControl::None)awaitNeutral_=true;
        display_.locked=OrbitControl::None;armed_=false;
    }
    if(canPoint&&input.Pressed(a.grab,1)&&display_.hover!=OrbitControl::None){
        display_.locked=display_.hover;armed_=neutral;awaitNeutral_=false;
        if(display_.locked==OrbitControl::Aux&&row_==1u)view_=(view_+1u)%2u;
    }
    if(display_.locked!=OrbitControl::None){
        if(neutral)armed_=true;
        if(armed_&&display_.locked==OrbitControl::Select&&std::abs(stick.y)>=.52f&&std::abs(stick.y)>1.1f*std::abs(stick.x)){
            row_=unsigned(std::clamp(int(row_)+(stick.y>0.f?-1:1),0,int(std::size(Rows))-1));
            view_=0;armed_=false;display_.shellRight={};
        }
        Refresh();return true;
    }
    const bool consume=awaitNeutral_;if(neutral)awaitNeutral_=false;Refresh();return consume;
}
void OrbitTool::RecordFrame(Graphics& graphics,const XRFrame& frame,float cpu){
    if(!frame.submitted||frame.captureOnly)return;
    const auto now=QpcCounter();
    const float interval=lastSubmit_?float(1000.*QpcSeconds(now-lastSubmit_)):-1.f;lastSubmit_=now;
    const auto gpu=graphics.GetOrbitGpuMetrics();
    display_.shellTelemetry={interval,cpu,-1.f,-1.f};
    peakFrame_=std::max(peakFrame_,interval);peakCpu_=std::max(peakCpu_,cpu);
    peakGpu_.x=std::max(peakGpu_.x,gpu.queueMaxMs);peakGpu_.y=std::max(peakGpu_.y,gpu.directMs);peakGpu_.z=std::max(peakGpu_.z,gpu.computeMs);
    if(!binStart_)binStart_=now;else ++submits_;
    const double seconds=QpcSeconds(now-binStart_);
    if(seconds>=.25){
        history_[next_]={peakFrame_,peakCpu_,0,-1};peakGpu_.w=float(submits_/seconds);gpuHistory_[next_]=peakGpu_;
        next_=(next_+1)%80;count_=std::min(count_+1,80u);
        peakFrame_=peakCpu_=-1;peakGpu_={-1,-1,-1,0};submits_=0;binStart_=now;
        for(unsigned i=0;i<count_;++i){const auto j=(next_+80-count_+i)%80;display_.shellHistory[80-count_+i]=history_[j];display_.shellGpuHistory[80-count_+i]=gpuHistory_[j];}
    }
    auto line=[&](unsigned n,const std::string& s){display_.shellRight[n]=PackOrbitText(s);};
    if(row_==2u||row_==3u){line(0,Value("GPU",gpu.queueMaxMs));line(1,Value("DIRECT",gpu.directMs));line(2,Value("COMPUTE",gpu.computeMs));line(3,"MS");}
    else if(row_==4u){const auto m=graphics.GetMetrics();line(0,"VRAM MIO");line(1,m.vramBudget?std::to_string(m.vramUsed/(1024ull*1024ull)):"-");line(2,"BUDGET MIO");line(3,m.vramBudget?std::to_string(m.vramBudget/(1024ull*1024ull)):"-");}
    else if(row_==5u){const auto p=frame.input.head.p;char b[64];std::snprintf(b,sizeof(b),"X %.1f M",double(p.x));line(0,b);std::snprintf(b,sizeof(b),"Y %.1f M",double(p.y));line(1,b);std::snprintf(b,sizeof(b),"Z %.1f M",double(p.z));line(2,b);line(3,"100 KM2");}
    else{display_.shellRight={};}
    Refresh();
}
}
