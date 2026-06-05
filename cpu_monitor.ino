/*
 * cpu_monitor.ino — CPU Load Monitor for Arduino UNO R4 WiFi
 * ────────────────────────────────────────────────────────────────────────────
 * Polls up to 8 LAN machines for their CPU load via a tiny HTTP agent and
 * displays each machine's load as a row of LEDs on the built-in 12 × 8
 * LED matrix.
 *
 * LED row behaviour
 * ─────────────────
 *   Unused row    │  all 12 LEDs off  (no machine configured for that row)
 *   Querying …    │  all 12 LEDs flash slowly (~1.25 Hz)
 *   Error/timeout │  LED at col 0 flashes slowly (host unreachable / bad reply)
 *   Load 0–100 %  │  0–12 LEDs lit, left-justified, linearly proportional
 *
 * Dependencies (all included with the Arduino UNO R4 board package)
 * ──────────────────────────────────────────────────────────────────
 *   WiFiS3.h              WiFi driver for the UNO R4 WiFi
 *   Arduino_LED_Matrix.h  12 × 8 LED matrix driver
 *
 * Configuration
 * ─────────────
 *   Edit config.h — WiFi credentials, machine IPs/ports, timing constants.
 *   Place a cpu_agent.py instance on every monitored machine (see agents/).
 */

#include <WiFiS3.h>
#include "Arduino_LED_Matrix.h"
#include "config.h"

// ── Matrix geometry ───────────────────────────────────────────────────────────
static constexpr int ROWS = 8;
static constexpr int COLS = 12;

// ── Row-state sentinels (values below 0 are not valid load percentages) ───────
static constexpr int STATE_UNUSED  = -3;   // row not configured → all LEDs off
static constexpr int STATE_ERROR   = -2;   // request failed     → 1 LED flashing
static constexpr int STATE_PENDING = -1;   // query in flight    → full row flashing

// ── Global state ─────────────────────────────────────────────────────────────
static ArduinoLEDMatrix matrix;
static uint8_t          frame[ROWS][COLS];

// rowState[r]: STATE_* sentinel, or 0–100 (load %)
static int           rowState[ROWS];

static bool          flashOn       = false;
static unsigned long lastFlipMs    = 0;
static unsigned long lastRefreshMs = 0;

// ── renderFrame ───────────────────────────────────────────────────────────────
// Rebuilds `frame` from `rowState` + `flashOn` and pushes it to the matrix.
static void renderFrame() {
    for (int r = 0; r < ROWS; r++) {
        switch (rowState[r]) {

            case STATE_UNUSED:
                for (int c = 0; c < COLS; c++) frame[r][c] = 0;
                break;

            case STATE_PENDING:
                // All 12 LEDs on or off depending on flash phase
                for (int c = 0; c < COLS; c++) frame[r][c] = flashOn ? 1 : 0;
                break;

            case STATE_ERROR:
                // Only col 0, blinking — visually distinct from any valid load bar
                frame[r][0] = flashOn ? 1 : 0;
                for (int c = 1; c < COLS; c++) frame[r][c] = 0;
                break;

            default: {
                // Load 0–100 % → 0–12 LEDs, rounded to nearest LED
                int lit = (rowState[r] * COLS + 50) / 100;
                lit = constrain(lit, 0, COLS);
                for (int c = 0; c < COLS; c++) frame[r][c] = (c < lit) ? 1 : 0;
                break;
            }
        }
    }
    matrix.renderBitmap(frame, ROWS, COLS);
}

// ── tickFlash ─────────────────────────────────────────────────────────────────
// Call as often as possible (including inside blocking loops) to keep the
// blink animation smooth.
static void tickFlash() {
    unsigned long now = millis();
    if (now - lastFlipMs >= FLASH_HALF_PERIOD_MS) {
        lastFlipMs = now;
        flashOn = !flashOn;
        renderFrame();
    }
}

// ── connectWiFi ───────────────────────────────────────────────────────────────
static void connectWiFi() {
    Serial.print(F("Connecting to \""));
    Serial.print(WIFI_SSID);
    Serial.print(F("\" "));

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    // Up to 20 s of retries; keep the flash animation alive while waiting.
    for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) {
        tickFlash();
        delay(500);
        Serial.print('.');
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        Serial.print(F("Connected — IP: "));
        Serial.println(WiFi.localIP());
    } else {
        Serial.println(F("WARNING: WiFi not connected. Will retry on next cycle."));
    }
}

// ── queryMachine ──────────────────────────────────────────────────────────────
// Sends a minimal HTTP/1.0 GET request to machine `row`, parses the integer
// body, and updates rowState[row].  Calls tickFlash() while waiting so the
// pending-row animation keeps running.
static void queryMachine(int row) {
    rowState[row] = STATE_PENDING;
    renderFrame();

    const char*    ip   = MACHINES[row].ip;
    const uint16_t port = MACHINES[row].port;

    Serial.print(F("  Querying "));
    Serial.print(ip);
    Serial.print(':');
    Serial.print(port);
    Serial.print(F(" … "));

    WiFiClient client;
    if (!client.connect(ip, port)) {
        Serial.println(F("connection refused"));
        rowState[row] = STATE_ERROR;
        renderFrame();
        return;
    }

    // HTTP/1.0: the server closes the connection after the body, so we know
    // when to stop reading without needing Content-Length parsing.
    client.print(F("GET / HTTP/1.0\r\nHost: "));
    client.print(ip);
    client.print(F("\r\nConnection: close\r\n\r\n"));

    unsigned long t0        = millis();
    String        body      = "";
    bool          inBody    = false;
    String        hdrBuf    = "";   // accumulates one header line at a time

    while (client.connected() || client.available()) {

        // Enforce per-machine timeout
        if (millis() - t0 > HTTP_TIMEOUT_MS) {
            Serial.println(F("timeout"));
            rowState[row] = STATE_ERROR;
            client.stop();
            renderFrame();
            return;
        }

        tickFlash();   // keep the blink animation alive while we wait for data

        while (client.available()) {
            char ch = (char)client.read();

            if (!inBody) {
                // Collect characters until we see a blank line (end of headers)
                if (ch == '\n') {
                    hdrBuf.trim();
                    if (hdrBuf.length() == 0) inBody = true;  // blank line found
                    hdrBuf = "";
                } else if (ch != '\r') {
                    hdrBuf += ch;
                }
            } else {
                // Body: collect only digit characters (ignore whitespace / newlines)
                if (isDigit(ch)) body += ch;
            }
        }
    }
    client.stop();

    if (body.length() == 0) {
        Serial.println(F("empty body"));
        rowState[row] = STATE_ERROR;
    } else {
        int load = constrain(body.toInt(), 0, 100);
        Serial.print(load);
        Serial.println(F("%"));
        rowState[row] = load;
    }
    renderFrame();
}

// ── queryAllMachines ──────────────────────────────────────────────────────────
// Iterates over all configured machines sequentially.  Previous load values
// stay visible on their rows until that row's turn comes.
static void queryAllMachines() {
    Serial.println(F("────────────────────────────── polling ──────────────────────────────"));

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println(F("WiFi lost — reconnecting …"));
        connectWiFi();
    }

    int n = min(NUM_MACHINES, ROWS);
    for (int i = 0; i < n; i++) {
        queryMachine(i);
    }

    Serial.println(F("────────────────────────────── done ────────────────────────────────"));
}

// ── setup ─────────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    // Brief non-blocking wait so the Serial Monitor can attach
    { unsigned long t = millis(); while (!Serial && millis() - t < 3000) {} }

    Serial.println(F("\nCPU Load Monitor — starting up"));

    matrix.begin();

    // Mark configured rows as pending, unused rows as off
    for (int r = 0; r < ROWS; r++) {
        rowState[r] = (r < min(NUM_MACHINES, ROWS)) ? STATE_PENDING : STATE_UNUSED;
    }
    renderFrame();

    connectWiFi();
    queryAllMachines();

    lastRefreshMs = millis();
}

// ── loop ──────────────────────────────────────────────────────────────────────
void loop() {
    tickFlash();

    if (millis() - lastRefreshMs >= REFRESH_INTERVAL_MS) {
        lastRefreshMs = millis();
        queryAllMachines();
    }
}
