#pragma once

#include "MetricsTypes.h"
#include <string>

namespace cyd {

std::string BuildMetricsJson(const SystemMetrics& metrics, bool pretty = true);

} // namespace cyd
