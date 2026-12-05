#pragma once
#include "XR.h"
#include "ScenePresence.h"
#include <array>
#include <vector>

namespace OASIS {
struct RenderMeasurement {
    float recordMs{},gpuMs{-1.f},selectMs{-1.f};uint32_t selected{},residentGroups{},loadedGroups{},unloadedGroups{};
    uint32_t oasisTriangles{},groundTriangles{};
    bool curveChanged{};
    uint64_t residentPayloadBytes{},uploadedGroupBytes{};
    uint32_t residentClas{},builtClas{},residentBlas{},builtBlas{},residentMerged{},builtMerged{};uint64_t clasAllocationBytes{},clasUsedBytes{},clasVirtualBytes{},blasAllocationBytes{},deviceAllocationBytes{},tlasAllocationBytes{};
        uint32_t tlasInstances{},tlasBuilds{},ptlasUpdates{},partitions{},activePartitions{},activeInstances{},hitGroups{},hitEligibleGroups{};
};
class ForestTelemetry {
    struct Window {
        double elapsed{},duration{},cpuSum{},gpuSum{},selectSum{};
        uint32_t frames{},requested{},submitted{},timed{},clusters{},clusterPeak{},residentGroups{},loadedGroups{},unloadedGroups{};
        uint32_t oasisTriangles{},groundTriangles{};
        ScenePresence presence;
        uint64_t residentPayloadBytes{},uploadedGroupBytes{};
        uint32_t residentClas{},builtClas{},residentBlas{},builtBlas{},residentMerged{},builtMerged{};uint64_t clasAllocationBytes{},clasUsedBytes{},clasVirtualBytes{},blasAllocationBytes{},deviceAllocationBytes{},tlasAllocationBytes{};
        uint32_t tlasInstances{},tlasBuilds{},ptlasUpdates{},partitions{},activePartitions{},activeInstances{},hitGroups{},hitEligibleGroups{};
        float cpuPeak{},gpuPeak{},selectPeak{},xrHz{};
        XMFLOAT3 position{},timedPosition{},timedForward{};
        float lastGpu{-1.f},lastSelect{-1.f},switchGpu{-1.f};
    };
    uint32_t population_{},assetClusters_{},groups_{};
    uint64_t residentBytes_{};
    double start_{},windowStart_{},last_{};
    Window current_{},display_{};
    std::vector<Window> records_;
    bool saved_{};
    void CloseWindow(double);
public:
    using Text=std::array<std::array<char,32>,8>;
    void Configure(uint32_t population,uint32_t assetClusters,uint32_t groups,uint64_t residentBytes);
    bool Observe(const XRFrame&,const RenderMeasurement&,const ScenePresence&);
    Text Lines()const;
    Text CurvatureLines()const;
    void Save();
};
}
