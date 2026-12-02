#pragma once

#include "MetricsTypes.h"
#include <vector>

namespace cyd {

class DiskSmartReader {
public:
    // Enumerates physical drives (0..maxDrives-1), skips virtual/pool drives,
    // and reads SMART temperature using ATA/SMART/SAT/StorageQuery fallbacks.
    static std::vector<DiskInfo> QueryAllDisks(int maxDrives = 16);
};

} // namespace cyd
