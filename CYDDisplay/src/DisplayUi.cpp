#include "DisplayUi.h"

namespace {
constexpr uint16_t COL_BG      = 0x0841;
constexpr uint16_t COL_CARD    = 0x10A3;
constexpr uint16_t COL_HEADER  = 0x18E5;
constexpr uint16_t COL_BORDER  = 0x2968;
constexpr uint16_t COL_TEXT    = 0xFFFF;
constexpr uint16_t COL_MUTED   = 0x9CD3;
constexpr uint16_t COL_GREEN   = 0x2EE9;
constexpr uint16_t COL_CYAN    = 0x3DFD;
constexpr uint16_t COL_AMBER   = 0xFD60;
constexpr uint16_t COL_RED     = 0xF9A6;
} // namespace

void DisplayUi::begin() {
    tft_.init();
    tft_.setRotation(1);
    tft_.fillScreen(COL_BG);
    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, HIGH);
}

void DisplayUi::showStatus(const String& title, const String& detail, uint16_t accentColor) {
    drawnPage_ = -1;
    tft_.fillScreen(COL_BG);
    tft_.drawRoundRect(16, 60, 288, 120, 8, accentColor);
    tft_.fillRoundRect(17, 61, 286, 118, 7, COL_CARD);

    tft_.setTextDatum(MC_DATUM);
    tft_.setTextColor(accentColor, COL_CARD);
    tft_.drawString(title, 160, 98, 4);

    tft_.setTextColor(COL_TEXT, COL_CARD);
    tft_.drawString(detail, 160, 142, 2);
}

String DisplayUi::formatUptime(uint64_t sec) {
    uint64_t d = sec / 86400;
    uint64_t h = (sec % 86400) / 3600;
    uint64_t m = (sec % 3600) / 60;
    char buf[32];
    if (d > 0) {
        snprintf(buf, sizeof(buf), "%llud %02lluh %02llum", d, h, m);
    } else {
        snprintf(buf, sizeof(buf), "%02lluh %02llum %02llus", h, m, sec % 60);
    }
    return String(buf);
}

String DisplayUi::formatRate(float kbps) {
    char buf[24];
    if (kbps >= 1024.0f) {
        snprintf(buf, sizeof(buf), "%.1fM", kbps / 1024.0f);
    } else {
        snprintf(buf, sizeof(buf), "%.0fK", kbps);
    }
    return String(buf);
}

String DisplayUi::formatCapacity(float gb) {
    char buf[24];
    if (gb >= 1024.0f) {
        snprintf(buf, sizeof(buf), "%.1fT", gb / 1024.0f);
    } else {
        snprintf(buf, sizeof(buf), "%.0fG", gb);
    }
    return String(buf);
}

uint16_t DisplayUi::tempColor(int tempC) {
    if (tempC < 0) return COL_MUTED;
    if (tempC >= 60) return COL_RED;     // Critical (>= 60C)
    if (tempC >= 52) return COL_AMBER;   // Warning  (52-59C)
    if (tempC >= 45) return TFT_YELLOW;  // Warm     (45-51C, normal 7200RPM NAS load)
    return COL_GREEN;                    // Cool     (< 45C)
}

void DisplayUi::drawProgressBar(int x, int y, int w, int h, float pct, uint16_t fillColor) {
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 100.0f) pct = 100.0f;
    tft_.fillRoundRect(x, y, w, h, 3, COL_BG);
    int fillW = static_cast<int>((w * pct) / 100.0f);
    if (fillW > 2) {
        tft_.fillRoundRect(x, y, fillW, h, 3, fillColor);
    }
}

void DisplayUi::drawHeader(const ServerMetrics& m, bool streamConnected, int page) {
    tft_.fillRect(6, 2, 240, 20, COL_HEADER);
    tft_.setTextDatum(TL_DATUM);
    tft_.setTextColor(TFT_YELLOW, COL_HEADER);
    tft_.drawString(m.host, 8, 4, 2);

    tft_.setTextColor(COL_MUTED, COL_HEADER);
    tft_.drawString(formatUptime(m.uptimeSec), 118, 4, 2);

    tft_.fillRect(246, 2, 70, 20, COL_HEADER);
    uint16_t statusCol = streamConnected ? COL_GREEN : COL_RED;
    tft_.fillCircle(256, 12, 4, statusCol);
    tft_.setTextColor(statusCol, COL_HEADER);
    tft_.drawString(streamConnected ? "LIVE" : "ERR", 266, 4, 2);

    tft_.setTextColor(COL_CYAN, COL_HEADER);
    tft_.drawString(page == 0 ? "1/2" : "2/2", 296, 4, 2);
}

void DisplayUi::renderOverviewPage(const ServerMetrics& m) {
    if (drawnPage_ != 0) {
        tft_.fillScreen(COL_BG);
        tft_.fillRect(0, 0, 320, 24, COL_HEADER);

        // 2x2 compact top cards (y: 26..66 and 70..110)
        tft_.fillRoundRect(6, 26, 151, 40, 5, COL_CARD);
        tft_.drawRoundRect(6, 26, 151, 40, 5, COL_BORDER);

        tft_.fillRoundRect(163, 26, 151, 40, 5, COL_CARD);
        tft_.drawRoundRect(163, 26, 151, 40, 5, COL_BORDER);

        tft_.fillRoundRect(6, 70, 151, 40, 5, COL_CARD);
        tft_.drawRoundRect(6, 70, 151, 40, 5, COL_BORDER);

        tft_.fillRoundRect(163, 70, 151, 40, 5, COL_CARD);
        tft_.drawRoundRect(163, 70, 151, 40, 5, COL_BORDER);

        tft_.setTextDatum(TL_DATUM);
        tft_.setTextColor(COL_MUTED, COL_CARD);
        tft_.drawString("CPU", 13, 29, 2);
        tft_.drawString("RAM", 170, 29, 2);
        tft_.drawString("NET", 13, 73, 2);
        tft_.drawString("DISK I/O", 170, 73, 2);

        // Storage Health & Temps panel (y: 114..236)
        tft_.fillRoundRect(6, 114, 308, 122, 5, COL_CARD);
        tft_.drawRoundRect(6, 114, 308, 122, 5, COL_BORDER);
        tft_.setTextColor(COL_MUTED, COL_CARD);
        tft_.drawString("STORAGE TEMPS", 13, 117, 2);

        drawnPage_ = 0;
    }

    char buf[32];

    // CPU
    tft_.fillRect(50, 28, 100, 17, COL_CARD);
    snprintf(buf, sizeof(buf), "%.1f%%", m.cpuPercent);
    tft_.setTextDatum(TR_DATUM);
    tft_.setTextColor(COL_TEXT, COL_CARD);
    tft_.drawString(buf, 150, 29, 2);
    uint16_t cpuCol = (m.cpuPercent > 85.0f) ? COL_RED : (m.cpuPercent > 60.0f ? COL_AMBER : COL_GREEN);
    drawProgressBar(13, 50, 137, 9, m.cpuPercent, cpuCol);

    // RAM
    tft_.fillRect(205, 28, 103, 17, COL_CARD);
    snprintf(buf, sizeof(buf), "%.1f/%.1fG", m.ramUsedGB, m.ramTotalGB);
    tft_.setTextColor(COL_TEXT, COL_CARD);
    tft_.drawString(buf, 307, 29, 2);
    float ramPct = (m.ramTotalGB > 0.0f) ? (m.ramUsedGB * 100.0f / m.ramTotalGB) : 0.0f;
    drawProgressBar(170, 50, 137, 9, ramPct, COL_CYAN);

    // NET
    tft_.fillRect(12, 90, 140, 17, COL_CARD);
    tft_.setTextDatum(TL_DATUM);
    tft_.setTextColor(COL_GREEN, COL_CARD);
    tft_.drawString("R:" + formatRate(m.netRxKBps), 13, 91, 2);
    tft_.setTextColor(COL_CYAN, COL_CARD);
    tft_.drawString("T:" + formatRate(m.netTxKBps), 84, 91, 2);

    // DISK I/O + SMB
    tft_.fillRect(169, 90, 140, 17, COL_CARD);
    tft_.setTextColor(COL_AMBER, COL_CARD);
    tft_.drawString("R:" + formatRate(m.diskReadKBps), 170, 91, 2);
    tft_.setTextColor(COL_TEXT, COL_CARD);
    tft_.drawString("W:" + formatRate(m.diskWriteKBps), 238, 91, 2);

    tft_.fillRect(262, 72, 46, 17, COL_CARD);
    tft_.setTextDatum(TR_DATUM);
    tft_.setTextColor(m.smbSessions > 0 ? COL_GREEN : COL_MUTED, COL_CARD);
    tft_.drawString("SMB:" + String(m.smbSessions), 307, 73, 2);

    // Storage Temps (up to 6 drives, 16px per row inside y: 135..233)
    const int startY = 135;
    const int rowH = 16;
    const size_t maxRows = 6;
    tft_.fillRect(10, startY, 300, static_cast<int>(maxRows) * rowH + 2, COL_CARD);

    for (size_t i = 0; i < m.disks.size() && i < maxRows; ++i) {
        const auto& d = m.disks[i];
        int y = startY + static_cast<int>(i) * rowH;

        uint16_t hCol = d.healthy ? COL_GREEN : COL_RED;
        tft_.fillCircle(17, y + 7, 3, hCol);

        String label = "#" + String(d.index) + " " + d.model;
        if (label.length() > 26) {
            label = label.substring(0, 25) + "~";
        }

        tft_.setTextDatum(TL_DATUM);
        tft_.setTextColor(d.healthy ? COL_TEXT : COL_RED, COL_CARD);
        tft_.drawString(label, 26, y, 2);

        String tStr = (d.tempC >= 0) ? (String(d.tempC) + " C") : "N/A";
        uint16_t tc = tempColor(d.tempC);
        uint16_t pillBg = (d.tempC >= 60) ? 0x6000 : (d.tempC >= 52 ? 0x5200 : COL_BG);
        uint16_t pillFg = (d.tempC >= 52) ? COL_TEXT : tc;
        tft_.fillRoundRect(256, y, 50, 15, 3, pillBg);
        if (d.tempC >= 52) {
            tft_.drawRoundRect(256, y, 50, 15, 3, tc);
        }
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(pillFg, pillBg);
        tft_.drawString(tStr, 281, y + 7, 2);
    }

    if (m.disks.empty()) {
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(COL_MUTED, COL_CARD);
        tft_.drawString("No drives reported", 160, 180, 2);
    }
}

void DisplayUi::renderDrivesPage(const ServerMetrics& m) {
    if (drawnPage_ != 1) {
        tft_.fillScreen(COL_BG);
        tft_.fillRect(0, 0, 320, 24, COL_HEADER);

        tft_.fillRoundRect(6, 28, 308, 206, 5, COL_CARD);
        tft_.drawRoundRect(6, 28, 308, 206, 5, COL_BORDER);
        tft_.setTextDatum(TL_DATUM);
        tft_.setTextColor(COL_MUTED, COL_CARD);
        tft_.drawString("VOLUMES & CAPACITY", 13, 33, 2);

        drawnPage_ = 1;
    }

    const int startY = 56;
    const int rowH = 22;
    const size_t maxVols = 8;
    tft_.fillRect(10, startY, 300, static_cast<int>(maxVols) * rowH, COL_CARD);

    for (size_t i = 0; i < m.volumes.size() && i < maxVols; ++i) {
        const auto& v = m.volumes[i];
        int y = startY + static_cast<int>(i) * rowH;

        tft_.setTextDatum(TL_DATUM);
        tft_.setTextColor(TFT_YELLOW, COL_CARD);
        tft_.drawString(v.letter, 14, y + 2, 2);

        float pct = (v.totalGB > 0.0f) ? (v.usedGB * 100.0f / v.totalGB) : 0.0f;
        uint16_t barCol = (pct > 90.0f) ? COL_RED : (pct > 75.0f ? COL_AMBER : COL_CYAN);
        drawProgressBar(42, y + 5, 148, 11, pct, barCol);

        String cap = formatCapacity(v.usedGB) + " / " + formatCapacity(v.totalGB);
        tft_.setTextDatum(TR_DATUM);
        tft_.setTextColor(COL_TEXT, COL_CARD);
        tft_.drawString(cap, 304, y + 2, 2);
    }

    if (m.volumes.empty()) {
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(COL_MUTED, COL_CARD);
        tft_.drawString("No volumes reported", 160, 140, 2);
    }
}

void DisplayUi::renderMetrics(const ServerMetrics& m, bool streamConnected, int page) {
    if (page == 0) {
        renderOverviewPage(m);
    } else {
        renderDrivesPage(m);
    }
    drawHeader(m, streamConnected, page);
}
