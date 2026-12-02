#pragma once

#include <Arduino.h>
#include <vector>

struct DiskMetric {
    int index = 0;
    String model;
    int tempC = -1;
    bool healthy = true;
};

struct VolumeMetric {
    String letter;
    float usedGB = 0.0f;
    float totalGB = 0.0f;
};

struct ServerMetrics {
    String host = "SERVER";
    float cpuPercent = 0.0f;
    float ramUsedGB = 0.0f;
    float ramTotalGB = 0.0f;
    float netRxKBps = 0.0f;
    float netTxKBps = 0.0f;
    float diskReadKBps = 0.0f;
    float diskWriteKBps = 0.0f;
    int smbSessions = 0;
    uint64_t uptimeSec = 0;
    std::vector<VolumeMetric> volumes;
    std::vector<DiskMetric> disks;
};
