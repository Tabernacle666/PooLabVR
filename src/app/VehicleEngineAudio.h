#pragma once
#include "VehicleEngineDsp.h"
#include "VehicleSoundField.h"

#include <memory>

namespace OASIS::VehicleLab {

class VehicleEngineAudio {
public:
    enum class Status { Starting, Playing, Unavailable };

    explicit VehicleEngineAudio(EngineModel model);
    ~VehicleEngineAudio();
    void Update(EngineTelemetry telemetry,StereoGain spatial={}) noexcept;
    void UpdateBlower(EngineTelemetry telemetry,StereoGain spatial={}) noexcept;
    Status CurrentStatus() const noexcept;

private:
    struct Stream;
    std::unique_ptr<Stream> stream_;
};

} // namespace OASIS::VehicleLab
