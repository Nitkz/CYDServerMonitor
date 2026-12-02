#pragma once

#include "MetricsTypes.h"
#include <vector>

namespace cyd {

class DiskSmartReader {
public:
    static std::vector<DiskInfo> QueryAllDisks(int maxDrives = 16);
};

} // namespace cyd
