#pragma once

// ═══════════════════════════════════════════════════════════════════════════════
//  config.h  —  CPU Load Monitor  |  edit this file, then re-upload the sketch
// ═══════════════════════════════════════════════════════════════════════════════

// ── WiFi ─────────────────────────────────────────────────────────────────────
#define WIFI_SSID      "your_ssid"
#define WIFI_PASSWORD  "your_password"

// ── Timing ───────────────────────────────────────────────────────────────────
// Full re-poll period
#define REFRESH_INTERVAL_MS   (10UL * 60UL * 1000UL)   // 10 minutes

// Per-machine HTTP request timeout
#define HTTP_TIMEOUT_MS       5000UL                    // 5 seconds

// Half-period of the "pending" row flash:
// 400 ms → full blink cycle of 800 ms (~1.25 Hz), clearly visible
#define FLASH_HALF_PERIOD_MS  400UL

// ── Machine list ─────────────────────────────────────────────────────────────
// One entry per row on the LED matrix (top = row 0, bottom = row 7).
// Add up to 8 entries.  Rows beyond the list length remain dark.
//
// Each machine must run the companion HTTP agent (see agents/cpu_agent.py).
// The agent responds to any GET / with the CPU load as a plain integer 0–100.

struct MachineConfig {
    const char* ip;
    uint16_t    port;
};

static const MachineConfig MACHINES[] = {
    { "192.168.1.11", 9876 },   // row 0
    { "192.168.1.11", 9876 },   // row 1
    { "192.168.1.12", 9876 },   // row 2
    // ── add or remove lines here; maximum 8 entries ──────────────────────────
};

// ── Derived constant — do not edit ───────────────────────────────────────────
static constexpr int NUM_MACHINES = (int)(sizeof(MACHINES) / sizeof(MACHINES[0]));

static_assert(NUM_MACHINES <= 8,
    "Too many machines: maximum is 8 (one per LED matrix row). "
    "Remove entries from MACHINES[].");
