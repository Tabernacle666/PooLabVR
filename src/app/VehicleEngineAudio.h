#pragma once
#include "VehicleEngineDsp.h"
#include "CbTarget.h"

#include <memory>

namespace OASIS::VehicleLab {

class VehicleEngineAudio {
public:
    enum class Status { Starting, Playing, Unavailable };

    explicit VehicleEngineAudio(EngineModel model);
    ~VehicleEngineAudio();
    void Update(EngineTelemetry telemetry,CbTarget cb={}) noexcept;
    void UpdateBlower(EngineTelemetry telemetry) noexcept;
    Status CurrentStatus() const noexcept;

private:
    struct Stream;
    std::unique_ptr<Stream> stream_;
};

} // namespace OASIS::VehicleLab
