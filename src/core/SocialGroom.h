#pragma once
#include <vector>
#include <mutex>
#include <atomic>
#include <cstdint>
namespace OASIS::SocialGroom {
inline constexpr unsigned scalp=64663,brows=300,axilla=236;
inline constexpr unsigned fineFibres=scalp/5;
inline constexpr unsigned segments=scalp*16+fineFibres*24+(brows+axilla)*4;

inline constexpr unsigned guides=scalp, guidePoints=segments-(brows+axilla)*4+scalp;
inline constexpr unsigned nodes=scalp+(brows+axilla)*5;
inline unsigned revision=0, resetRevision=0, styleIndex=0;
inline float simulationStep=0;
struct Point { float x,y,z,r; };
inline Point contacts[8]{};
inline bool catBand=false;
inline float bodyScale=0;
inline std::mutex mutex;
inline std::atomic_bool active{false};
inline std::vector<Point> packet;
// DXR instance transform, row-major 3x4. Protected by the packet mutex.
inline float headFrame[12]{};
// Shared anatomy transport; field samples are immutable between asset loads.
struct AnatomyRegion {
    Point originSpacing;
    uint32_t size[3],offset;
    float headToBind[12];
};
inline std::vector<AnatomyRegion> anatomyRegions;
inline std::vector<float> anatomyDistances;
inline uint64_t anatomyRevision=0;
}

namespace OASIS::SocialGroom {
inline std::atomic<float> frameMs{-1.f};
inline std::atomic_bool showLab{false};
struct Lab {
    static constexpr int count=16;
    static constexpr const char* labels[count]={"CAST","SELF","LIGHT","REFLECT","TRANSMIT","GLINT","DYE","REBUILD","FIRST HIT","PIXEL STEP","WIDTH PCT","FRICTION","HANDS","WEAVE","SCALP RAYS","RESET ALL"};
    static constexpr unsigned low[count]={0,0,0,0,0,0,0,0,0,1,1};
    static constexpr unsigned high[count]={2,1,1,1,1,1,1,1,1,4,100,1,1,1,1,1};
    unsigned value[count]={1,0,1,0,0,0,1,0,0,1,100,1,1,1,1,0};
    unsigned cursor=0, tested=0, serial=0;
    bool visible=false;
    void edit(int row,int step){
        cursor=(int(cursor)+count+row)%count;
        if(!step)return;
        auto i=cursor;
        if(i==count-1){
            if(step>0){auto next=serial+1;*this=Lab{};visible=true;serial=next;}
            return;
        }
        value[i]=step>0?(value[i]==high[i]?low[i]:value[i]+1):(value[i]==low[i]?high[i]:value[i]-1);
        tested|=1u<<i;++serial;
    }
};
inline Lab lab;
inline std::atomic_bool requestRun{false}, testing{false};
// Written and consumed on the render thread, before recording the next frame.
inline uint64_t measureFrom=0;
inline std::vector<double> measured;

}
