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
// Set by the scalp partition at import, independent of RTX LSS primitive count.
inline unsigned guides=0,longGuides=0,guidePoints=0,nodes=0;
struct Point { float x,y,z,r; };
inline std::mutex mutex;
inline std::atomic_bool active{false};
inline std::vector<Point> packet;
// DXR instance transform, row-major 3x4. Protected by the packet mutex.
inline float headFrame[12]{};
}
