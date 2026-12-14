#pragma once
#include "VehicleEngineDsp.h"
#include "VehicleTireDsp.h"
#include "VehicleAcousticDsp.h"

#include <memory>

namespace OASIS::VehicleLab {

class VehicleEngineAudio {
public:
    enum class Status { Starting, Playing, Unavailable };

    explicit VehicleEngineAudio(EngineModel model);
    ~VehicleEngineAudio();
    void Update(EngineTelemetry telemetry, TireTelemetry tires = {}, VehicleAcousticFrame acoustics = {}) noexcept;
    Status CurrentStatus() const noexcept;

private:
    struct Stream;
    std::unique_ptr<Stream> stream_;
};

} // namespace OASIS::VehicleLab
