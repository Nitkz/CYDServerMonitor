#include <Arduino.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <WiFi.h>
#include <XPT2046_Touchscreen.h>

#include "DisplayUi.h"
#include "MetricsModel.h"
#include "secrets.h"

namespace {

constexpr int PIN_BOOT_BTN = 0;
constexpr int XPT2046_IRQ = 36;
constexpr int XPT2046_MOSI = 32;
constexpr int XPT2046_MISO = 39;
constexpr int XPT2046_CLK = 25;
constexpr int XPT2046_CS = 33;
constexpr unsigned long TOUCH_DEBOUNCE_MS = 350;

SPIClass g_touchSpi(HSPI);
XPT2046_Touchscreen g_touch(XPT2046_CS, XPT2046_IRQ);

DisplayUi g_ui;
WiFiClient g_client;
ServerMetrics g_latestMetrics;
bool g_hasMetrics = false;
int g_currentPage = 0;
unsigned long g_lastConnectAttemptMs = 0;
unsigned long g_lastPacketMs = 0;
unsigned long g_lastTouchMs = 0;
bool g_prevBtnPressed = false;

void connectWifi() {
    if (WiFi.status() == WL_CONNECTED) {
        return;
    }

    g_ui.showStatus("Wi-Fi", String("Connecting to ") + WIFI_SSID, TFT_YELLOW);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false); // Keep Wi-Fi responsive on USB power
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < 15000) {
        delay(250);
    }

    if (WiFi.status() == WL_CONNECTED) {
        g_ui.showStatus("Wi-Fi OK", WiFi.localIP().toString(), TFT_GREEN);
        delay(600);
    } else {
        g_ui.showStatus("Wi-Fi Failed", "Retrying...", TFT_RED);
        delay(1000);
    }
}

bool parseMetricsLine(const String& line, ServerMetrics& out) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, line);
    if (err) {
        return false;
    }

    out.host = doc["host"] | "SERVER";
    out.cpuPercent = doc["cpu"] | 0.0f;
    out.ramUsedGB = doc["ramUsed"] | 0.0f;
    out.ramTotalGB = doc["ramTotal"] | 0.0f;
    out.netRxKBps = doc["netRx"] | 0.0f;
    out.netTxKBps = doc["netTx"] | 0.0f;
    out.diskReadKBps = doc["diskR"] | 0.0f;
    out.diskWriteKBps = doc["diskW"] | 0.0f;
    out.smbSessions = doc["smb"] | 0;
    out.uptimeSec = doc["uptime"] | 0ULL;

    out.volumes.clear();
    JsonArray vols = doc["vols"].as<JsonArray>();
    for (JsonObject v : vols) {
        VolumeMetric vm;
        vm.letter = v["l"] | "";
        vm.usedGB = v["u"] | 0.0f;
        vm.totalGB = v["t"] | 0.0f;
        out.volumes.push_back(vm);
    }

    out.disks.clear();
    JsonArray disks = doc["disks"].as<JsonArray>();
    for (JsonObject d : disks) {
        DiskMetric dm;
        dm.index = d["i"] | 0;
        dm.model = d["m"] | "Drive";
        dm.tempC = d["t"] | -1;
        dm.healthy = (d["h"] | 1) != 0;
        out.disks.push_back(dm);
    }
    return true;
}

void ensureTcpConnected() {
    if (g_client.connected()) {
        return;
    }
    unsigned long now = millis();
    if (now - g_lastConnectAttemptMs < 2000) {
        return;
    }
    g_lastConnectAttemptMs = now;

    if (!g_hasMetrics) {
        String detail = "MyIP " + WiFi.localIP().toString() + " -> " + String(SERVER_HOST) + ":" + String(SERVER_PORT);
        g_ui.showStatus("Connecting...", detail, TFT_CYAN);
    } else {
        g_ui.renderMetrics(g_latestMetrics, false, g_currentPage);
    }

    g_client.stop();
    if (g_client.connect(SERVER_HOST, SERVER_PORT, 3000)) {
        g_client.setNoDelay(true);
        g_lastPacketMs = millis();
    }
}

void handlePageSwitch() {
    bool btnPressed = (digitalRead(PIN_BOOT_BTN) == LOW);
    bool btnToggled = (btnPressed && !g_prevBtnPressed);
    g_prevBtnPressed = btnPressed;

    bool touchToggled = false;
    unsigned long now = millis();
    if (g_touch.tirqTouched() && g_touch.touched()) {
        if (now - g_lastTouchMs >= TOUCH_DEBOUNCE_MS) {
            g_lastTouchMs = now;
            touchToggled = true;
        }
    }

    if (btnToggled || touchToggled) {
        g_currentPage = (g_currentPage + 1) % 2;
        if (g_hasMetrics) {
            g_ui.renderMetrics(g_latestMetrics, g_client.connected(), g_currentPage);
        }
    }
}

} // namespace

void setup() {
    Serial.begin(115200);
    pinMode(PIN_BOOT_BTN, INPUT_PULLUP);
    g_touchSpi.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
    g_touch.begin(g_touchSpi);
    g_touch.setRotation(1);
    g_ui.begin();
    connectWifi();
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) {
        g_client.stop();
        connectWifi();
        return;
    }

    ensureTcpConnected();
    handlePageSwitch();

    while (g_client.connected() && g_client.available()) {
        String line = g_client.readStringUntil('\n');
        line.trim();
        if (line.isEmpty()) {
            continue;
        }
        if (parseMetricsLine(line, g_latestMetrics)) {
            g_hasMetrics = true;
            g_lastPacketMs = millis();
            g_ui.renderMetrics(g_latestMetrics, true, g_currentPage);
        }
    }

    if (g_client.connected() && (millis() - g_lastPacketMs > 8000)) {
        g_client.stop();
        if (g_hasMetrics) {
            g_ui.renderMetrics(g_latestMetrics, false, g_currentPage);
        }
    }

    delay(20);
}
