#pragma once
#include "Manipulation.h"
namespace OASIS::Interaction {
enum Stock { Pot,Kettle,Bucket,Plate,Box,Knife,Pliers,Spade,Fork,Axe,Hose,Rock,
             Hot,Cold,Drain,Burner,Door,Feed,Video,Shard,Count=Shard+12 };
struct Workshop {
    std::vector<Body> bodies=std::vector<Body>(Count);
    std::array<Hand,2> hands{};
    std::array<Link,2> cables{{{{1.29,1.33,.325},{2.09,1.33,.325}},
                               {{1.29,1.13,.325},{2.09,1.13,.325},.55,0,false}}};
    std::array<Vessel,3> vessels{{{3.75},{1.65,.6},{18.9}}};
    Vessel sink{21.};
    bool broken[3]{},served{};
    static constexpr V outlet{-.48,1.005,-.005},stove{-1.91,.979,-.17},spill{-.48,.86,-.344};
    static constexpr double radius[]{.106,.052,.143},height[]{.127,.152,.338};
    static constexpr V reel{-2.55,.039,-1.95},coupler{-.134,.041,.3295};
    static constexpr V shed{-3.88,0,.12},pivot{-.5,.162,1.553};
    static constexpr double pi=3.141592653589793;
    double flow{},overflow{};
    struct Jet {V from,to;};
    std::vector<Jet> jets;
    Workshop(){
        bodies[Pot]={{{.26,.858,-.045}},{{.162,.099,0},{-.162,.099,0}},{1.1,5,.18},{0,0,.11}};
        bodies[Kettle]={{{-1.45,.98,-.17}},{{0,.25,0}},{.93,5,.19},{0,.16,.185}};
        bodies[Bucket]={{{-3.03,.012,-1.85}},{{0,.46,0}},{.58,2,.06},{0,0,.15}};
        bodies[Plate]={{{.76,.86,-.03}},{{0,.015,-.113}},{.46,6,.22},{0,.02,.12}};
        bodies[Box]={{{.97,.965,.16}},{{}},{.23,1,.05},{0,.1,.02}};
        bodies[Knife]={{{1.43,.899,0}},{{}},{.24,7,.97},{0,.019,.273}};
        bodies[Pliers]={{{1.66,.888,0}},{{}},{.32,7,.8,4.},{0,0,.147}};
        bodies[Spade]={{{-4.76,.055,-1.57}},{{0,.72,0},{0,1.1,0}},{1.74,6,.58},{0,.012,-.048}};
        bodies[Fork]={{{-4.51,.05,-1.57}},{{0,.72,0}},{1.55,5.5,.48},{0,.016,-.067}};
        bodies[Axe]={{{-5.,.05,-1.57}},{{0,.26,0}},{1.48,7,.94},{.184,.71,0}};
        bodies[Hose]={{reel},{{-.17,.041,.33}},{1.9,3,.12},{-.285,.041,.277}};
        bodies[Hose].alignTool=true;bodies[Hose].tether=reel;bodies[Hose].length=15.;
        bodies[Knife].alignTool=true;
        bodies[Rock]={{{1.92,.877,-.18}},{{0,.021,0}},{.61,6.5,.34},{0,.02,.05}};
        bodies[Hot]={{{-.667,.91,.234}},{{}}, {},{},Constraint::Twist};
        bodies[Cold]={{{-.293,.91,.234}},{{}}, {},{},Constraint::Twist};
        bodies[Drain]={{{-.48,.723,0}},{{}}, {},{},Constraint::Pull};
        bodies[Burner]={{{-2.01,.79,-.406}},{{}}, {},{},Constraint::Twist};
        bodies[Door]={{},{{.3,1.12,1.63}}, {},{},Constraint::Door};
        for(int i=0;i<2;++i)bodies[Feed+i]={{},{{}}, {},{},Constraint::Twist};
        for(int i=Shard;i<Count;++i){
            bodies[i]={{},{{}},{.052,5.7,.97},{.006,0,.098}};
            bodies[i].enabled=false;bodies[i].alignTool=true;
        }
        Fixtures();
    }
    void Fixtures(){
        auto& d=bodies[Door];
        d.pose=Frame::Turn({},pi-1.65*d.setting);
        d.pose.p=Frame::Turn(shed,pi).At(pivot)-d.pose.Dir(pivot);
        bodies[Drain].pose.p.y=.723+.068*bodies[Drain].setting;
        for(int i=0;i<2;++i){
            auto& b=bodies[Feed+i];
            b.pose.p=cables[i].Split();b.enabled=!cables[i].joined;
        }
    }
    bool Powered()const{return cables[0].joined;}
    double Heat()const{return Powered()?bodies[Burner].setting:0.;}
    double Support(V p)const{
        if(std::abs(p.z)<.325&&std::abs(p.x)<1.21){
            if(std::abs(p.x+.48)<.171&&std::abs(p.z)<.143)return .708;
            return .858;
        }
        if(std::abs(p.z)<.389&&std::abs(p.x+1.69)<.46)return .979;
        if(std::abs(p.z)<.34&&p.x>1.25&&p.x<3.01)return .868;
        return 0.;
    }
    void BreakPane(int pane,V hit){
        broken[pane]=true;
        for(int k=0;k<4;++k){
            auto& b=bodies[Shard+4*pane+k];
            b.enabled=b.moving=true;
            b.pose=Frame::Turn(hit+V{.099*(k-1.5),.028*k,-.12-.16*k},k*2.39);
        }
    }
    template<class Ground> void Fall(double dt,Ground floor){
        for(int i=0;i<Count;++i){
            auto& b=bodies[i];if(!b.enabled||!b.moving||b.owner>=0)continue;
            auto& p=b.pose.p;
            if(i==Hose&&p.y<reel.y&&(p-reel).Length()<.32){
                b.pose={reel};b.moving=false;b.verticalSpeed=0.;continue;
            }
            const double level=Support(p);
            const double y=(level>0.?level:floor(p))+(i==Box?.106:i==Knife?.033:i==Pliers?.02:i==Rock?.009:i==Hose?.006:.002);
            b.verticalSpeed-=dt*9.81;p.y+=dt*b.verticalSpeed;
            if(p.y>y)continue;
            p.y=y;b.moving=false;b.verticalSpeed=0;
            b.pose=Frame::Turn(p,std::atan2(b.pose.z.x,b.pose.z.z));
        }
    }
    int Catch(V p,int exclude=-1)const{
        int best=-1;double top=-1.e6;
        for(int i=0;i<3;++i){
            const auto& b=bodies[i].pose;
            const auto mouth=b.At({0,height[i],0});
            if(i==exclude||b.y.y<.62||mouth.y>p.y+.032||mouth.y<top)continue;
            if(std::hypot(p.x-mouth.x,p.z-mouth.z)<radius[i]){best=i;top=mouth.y;}
        }
        return best;
    }
    template<class Pour> void Water(double dt,Pour pour){
        jets.clear();overflow=0.;
        const double hot=bodies[Hot].setting,cold=bodies[Cold].setting;
        flow=.23*(hot+cold);const auto receiver=Catch(outlet);
        const auto stream=[&](V p,double amount,double temp,int dest){
            if(amount<=0.)return;
            const auto at=dest<0?p:bodies[dest].pose.p;
            const bool basin=std::abs(at.x+.48)<.197&&std::abs(at.z)<.178;
            double end=basin?.708+.158*sink.litres/sink.capacity:Support(at);
            if(dest>=0){
                auto& v=vessels[dest];
                amount=v.Fill(amount,temp);
                end=std::max(end,at.y+.014+(height[dest]-.016)*v.litres/v.capacity);
            }
            jets.push_back({p,{p.x,end,p.z}});
            if(!amount)return;
            if(basin)overflow+=sink.Fill(amount,temp);
            else pour(V{p.x,0,Support(p)>0.?-.42:p.z},amount);
        };
        if(flow>0.)stream(outlet,flow*dt,(hot*62.+cold*12.)/(hot+cold),receiver);
        for(int i=0;i<3;++i){
            auto& v=vessels[i];const auto& b=bodies[i].pose;
            const auto& p=b.p;
            const bool heating=(p-stove).Length()<.145&&i!=Bucket;
            v.Heat(dt,heating?Heat()*2800.:0.);
            if(b.y.y<.68&&v.litres>0.){
                auto lip=b.At({0,height[i],0})+unit(b.y*b.y.y-V{0,1,0})*radius[i];
                if(i==Kettle)lip=b.At({0,.16,.185});
                stream(lip,v.Drain(dt*(.68-b.y.y)*1.6),v.temperature,Catch(lip,i));
                if(v.cooked>=1.&&(lip-bodies[Plate].pose.p).Length()<.28){served=true;v.pasta=false;}
            }
        }
        auto& box=bodies[Box];
        if(box.enabled&&box.pose.y.y<.5&&Catch(box.pose.At({0,.106,0}))==Pot){
            vessels[Pot].pasta=true;box.enabled=false;
        }
        sink.Drain(dt*bodies[Drain].setting*.87);
        if(overflow>0.)pour(spill,overflow);
    }
};
}
