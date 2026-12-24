#pragma once
#include <vector>
#include <mutex>
#include <atomic>
#include <cstdint>
namespace OASIS::SocialGroom {
inline constexpr unsigned scalp=150000,brows=300,axilla=236;
inline constexpr unsigned fineFibres=scalp/5;
inline constexpr unsigned segments=scalp*16+fineFibres*24+(brows+axilla)*4;
static_assert(segments==3122144);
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
}
