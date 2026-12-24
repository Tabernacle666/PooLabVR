#pragma once
#include <vector>
#include <mutex>
#include <atomic>
#include <cstdint>
namespace OASIS::SocialGroom {
inline constexpr unsigned guides=3000, longGuides=600, followers=50;
inline constexpr unsigned scalp=guides*followers, brows=300, axilla=236;
inline constexpr unsigned guidePoints=guides*17+longGuides*24;
inline constexpr unsigned nodes=guidePoints+(brows+axilla)*5;
inline constexpr unsigned segments=scalp*16+longGuides*followers*24+(brows+axilla)*4;
static_assert(segments==3122144 && nodes==68080);
struct Point { float x,y,z,r; };
inline std::mutex mutex;
inline std::atomic_bool active{false};
inline std::vector<Point> packet;
// DXR instance transform, row-major 3x4. Protected by the packet mutex.
inline float headFrame[12]{};
}
