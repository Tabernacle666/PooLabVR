#include "../src/Bank.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <set>
#include <string>
using namespace fairlady;
void check(bool valid) { if(!valid) throw std::runtime_error("Invalid recipe"); }

// 1-second RMS windows measured from the four original 0.10.1
// renders, before fades or FLAC encoding. Allow platform math differences.
constexpr double referenceRms[4][28] = {
    {0.03596442, 0.03276949, 0.06944255, 0.24237514, 0.14694758, 0.17354399, 0.19856712, 0.22001465, 0.24458155, 0.25109228, 0.23189003, 0.20875783, 0.44401857, 0.43760702, 0.29304704, 0.27975543, 0.27749092, 0.29568784, 0.23322100, 0.17101433, 0.20995576, 0.49443436, 0.38966187, 0.19916630, 0.08854607, 0.04277416, 0.03273373, 0.03294686},
    {0.03725013, 0.03364790, 0.07001428, 0.17133227, 0.14381002, 0.17742882, 0.18288192, 0.16145642, 0.13368930, 0.11715203, 0.11162525, 0.11569411, 0.42144191, 0.42793616, 0.28008105, 0.26400783, 0.24901143, 0.23250869, 0.14646811, 0.12004823, 0.12482827, 0.48690246, 0.38514373, 0.19457136, 0.08797300, 0.04355220, 0.03506996, 0.03395430},
    {0.06487688, 0.07132537, 0.09897986, 0.20491979, 0.31550712, 0.29970254, 0.27137158, 0.25371558, 0.23629358, 0.22203440, 0.21146509, 0.23305109, 0.14920148, 0.10279484, 0.17332874, 0.25325789, 0.22198450, 0.25696586, 0.26756524, 0.24824043, 0.22754731, 0.18654898, 0.32155224, 0.16171465, 0.10617998, 0.06876958, 0.06989525, 0.07030979},
    {0.04015376, 0.02359970, 0.12279507, 0.15007484, 0.15473245, 0.22279803, 0.21678073, 0.21021010, 0.20424975, 0.18580125, 0.16178260, 0.20579981, 0.05729059, 0.01549643, 0.03852887, 0.11456411, 0.11427510, 0.15998712, 0.22252262, 0.21520877, 0.20121920, 0.02954487, 0.02340252, 0.02284753, 0.02447794, 0.02477125, 0.02527134, 0.02518274}
};
int main(int argc,char** argv) {
    std::set<std::wstring> ids;
    for (const auto& r:bank) {
        check(&Entry(r.preset)==&r && ids.insert(r.key).second);
        PowertrainSimulation sim;
        AudioParameters p;
        BuildFactoryPreset(r.preset,sim.Config(),p);
        sim.Reset();
        sim.SetInstalled(ModuleType::Engine,true);
        sim.SetInstalled(ModuleType::TransferCase,sim.Config().transferCaseRequired);
        sim.StartEngine();
        check(sim.HasCompleteDrivetrain());
        BankVoice voice(r.preset);
        std::array<float,800> samples{};
        AudioMeters m;
        float peak=0, high=0;
        // Keep the original reference files numbered 0..3.
        const int index=int(r.preset)-int(VehiclePreset::Fairlady300ZX);
        const bool reference=(argc==2) && index>=0 && index<4;
        double energy=0;
        FILE* output=nullptr;
        if(reference && std::string(argv[1])!="--reference"){
            output=std::fopen((std::string(argv[1])+"/"+std::to_string(index)+".raw").c_str(),"wb");
            check(output!=nullptr);
        }
        for(int n=0;n<(reference?28:6)*120;++n){
            const float t=n/120.f;
            auto ramp=[&](float start,float length){
                float v=std::clamp((t-start)/length,0.f,1.f);
                return v*v*(3-2*v);
            };
            float pedal=.39f*ramp(2.f,.64f)+.61f*ramp(4.5f,.66f)-ramp(12.f,.22f)+.33f*ramp(14.6f,.42f)
                       +.67f*ramp(17.5f,.37f)-ramp(20.7f,.3f);
            float brake=1.f-ramp(1.85f,.2f)+.87f*(ramp(21.15f,.45f)-ramp(26.8f,.4f));
            sim.SetControls(pedal,brake);
            sim.Update(1.f/240); sim.Update(1.f/240);
            auto f=Capture(sim);
            high=std::max(high,f.rpm);
            if(!reference && n%4)continue;
            voice.Render(samples.data(),400,f,p,m,nullptr);
            for(float y:samples)check(std::isfinite(y)&&std::abs(y)<=1);
            if(reference){
                for(int i=0;i<400;++i){
                    const float y=samples[2*i];
                    energy+=double(y)*y;
                    if(output)check(std::fwrite(&y,sizeof(float),1,output)==1);
                }
                if(n%120==119) {
                    const auto expected=referenceRms[index][n/120];
                    check(std::abs(std::sqrt(energy/48000.)-expected)<.001+expected*.04);
                    energy=0.;
                }
            }
            if(t>2.5f)peak=std::max(peak,m.masterRms);
        }
        if(output)std::fclose(output);
        std::printf("%d cylinders %d high %.0f rms %.5f speed %.1f\n",int(r.preset),sim.Config().cylinderCount,high,peak,sim.SpeedKmh());
        check(high>sim.Config().idleRpm && peak>.00001f);
        p.muted=true;
        for(int i=0;i<14;++i) voice.Render(samples.data(),400,Capture(sim),p,m,nullptr);
        voice.Render(samples.data(),400,Capture(sim),p,m,nullptr);
        check(m.masterPeak<.00001f);
    }
}
