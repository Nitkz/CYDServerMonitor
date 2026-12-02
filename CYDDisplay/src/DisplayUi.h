#pragma once

#include "MetricsModel.h"
#include <TFT_eSPI.h>

class DisplayUi {
public:
    void begin();
    void showStatus(const String& title, const String& detail, uint16_t accentColor = TFT_YELLOW);
    void renderMetrics(const ServerMetrics& m, bool streamConnected, int page);

private:
    void drawHeader(const ServerMetrics& m, bool streamConnected, int page);
    void renderOverviewPage(const ServerMetrics& m);
    void renderDrivesPage(const ServerMetrics& m);
    void drawProgressBar(int x, int y, int w, int h, float pct, uint16_t fillColor);

    static String formatUptime(uint64_t sec);
    static String formatRate(float kbps);
    static String formatCapacity(float gb);
    static uint16_t tempColor(int tempC);

    TFT_eSPI tft_;
    int drawnPage_ = -1;
};
