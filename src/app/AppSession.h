#pragma once
#include "Core.h"
namespace OASIS {
void DiagnosticLine(const char*) noexcept;
bool RtxVerboseEnabled() noexcept;
bool RtxTimelineEnabled() noexcept;
void RtxTimelineRecord(const char*) noexcept;
void MarkDiagnosticStartupProgress() noexcept;
int Run();
}
