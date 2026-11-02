#pragma once
#include <stdint.h>

namespace cfg {
constexpr int LOAD_TEMP_PIN = 2; // DQ with 4.7k pull-up to 3.3V.
constexpr uint64_t LOAD_TEMP_FRESH_US = 2000000, PACK_GRACE_US = 60000000;
constexpr uint64_t COOL_MIN_US = 60000000;
constexpr uint64_t PULSE_FIRST_US = 120000000, PULSE_PERIOD_US = 600000000;
constexpr uint64_t PULSE_REST_US = 2000000, PULSE_ON_US = 5000000, PULSE_OFF_US = 10000000;
constexpr uint64_t PULSE_SCAN_RESUME_US = 4000000;
constexpr uint64_t PULSE_EDGE_GUARD_US = 500000;
constexpr uint64_t QUERY_RETRY_DELAY_US = 50000, LINK_HANDSHAKE_TIMEOUT_US = 2000000;
constexpr unsigned QUERY_RETRY_LIMIT = 2;
constexpr unsigned PULSE_BATCHES = 4;
constexpr float LOAD_PAUSE_C = 80, LOAD_RESUME_C = 65, PACK_CUTOFF_V = 42;
constexpr int LEN = 11, EGO = 10, MAKITA_DATA = 12, MAKITA_EN = 13;
constexpr int SDA = 18, SCL = 17, POWER = 15, BACKLIGHT = 38;
constexpr int PAGE_BUTTON = 0, RUN_BUTTON = 14;
constexpr int LCD_RST = 5, LCD_CS = 6, LCD_DC = 7, LCD_WR = 8, LCD_RD = 9;
constexpr int LCD_DATA[8] = {39, 40, 41, 42, 45, 46, 47, 48};
constexpr uint32_t I2C_HZ = 100000; // Standard-mode fallback for the wired adapter.
constexpr uint16_t I2C_TIMEOUT_MS = 20;
constexpr uint64_t INA_READ_BUDGET_US = 20000; // Whole read sequence, unchanged limit.
constexpr unsigned INA_TASK_CORE = 1, INA_TASK_PRIORITY = 10; // Below EGO (20) and control (23).
constexpr uint8_t INA_ADDRESS = 0x40;
// INA238: 819.2e6 * (16/32768) * 0.010 = 4000.
constexpr uint16_t INA_CONFIG = 0x0000, INA_ADC = 0xFB6A, INA_CAL = 4000;
// ALATCH ensures conversion-ready remains set until DIAG_ALRT is read.
// ALERT is NOT connected and provides NO hardware cutoff.
constexpr uint16_t INA_DIAG = 0x8000;
constexpr double SHUNT_OHMS = 0.010, CURRENT_LSB = 16.0 / 32768.0;
constexpr uint64_t INA_PERIOD_US = 100000, CONVERSION_US = 50496;
constexpr uint64_t INA_MISMATCH_SETTLE_US = 2 * CONVERSION_US;
constexpr uint64_t INA_FRESH_US = 500000, CELL_FRESH_US = 3000000;
constexpr uint64_t TEMP_FRESH_US = 10000000, START_INA_FRESH_US = 150000;
constexpr uint64_t MAX_INTEGRATE_GAP_US = 250000, CURRENT_MATCH_US = 150000;
constexpr uint64_t LOAD_SETTLE_US = 1000000, OFF_SETTLE_US = 250000;
constexpr float OFF_CURRENT_A = 0.10f, MIN_LOAD_A = 0.10f, REVERSE_A = -0.10f;
constexpr float MIN_RESISTANCE_A = 0.30f, CURRENT_CHANGE_A = 0.15f;
constexpr uint64_t DEBOUNCE_US = 30000, HOLD_US = 1000000;
constexpr uint64_t PROFILE_HOLD_US = 3000000;
constexpr uint64_t BENCH_RUN_US = 10000000, BENCH_OBSERVE_US = 900000;
constexpr unsigned BENCH_SAMPLES = 10;
constexpr float BENCH_MIN_V = 6.0f;
constexpr float BENCH_DEFAULT_MAX_V = 15.0f; // 12V bench supply, with headroom.
constexpr uint32_t RMT_HZ = 1000000, QUERY_TIMEOUT_US = 425000;
constexpr uint32_t PENDING_TX_TIMEOUT_US = 20000, TX_WATCHDOG_US = 200000;
constexpr unsigned RMT_MEMORY_SYMBOLS = 96;
constexpr uint64_t EGO_DIAGNOSTIC_PERIOD_US = 250000;
constexpr unsigned CRITICAL_QUEUE_SIZE = 32, LOG_QUEUE_SIZE = 48;
constexpr unsigned HISTORY_SIZE = 64;
constexpr uint32_t WATCHDOG_MS = 2000;
// Unmeasured overhead model, never used for load protection or INA correction.
// Rough starting assumptions: 200mA at 5V incl. LCD/WiFi/LDO/PCB logic;
// overall buck efficiency includes its losses. Replace with measured values.
// Assumes power comes from the pack/supply under test, not a separate USB source.
constexpr bool ESTIMATE_OVERHEAD = true;
constexpr double EST_BOARD_5V_W = 1.0, EST_BUCK_EFFICIENCY = 0.80;
static_assert(EST_BOARD_5V_W>=0 && EST_BUCK_EFFICIENCY>0 && EST_BUCK_EFFICIENCY<=1);
// Re-arm monitoring promptly once OFF has settled. Consecutive failed fresh
// handshakes back off to 500ms/1s; never retry an ambiguous outstanding query.
constexpr uint64_t LINK_RETRY_DELAY_US = 250000;
static_assert(LINK_RETRY_DELAY_US >= OFF_SETTLE_US,
              "Link recovery must allow load-OFF settling before checking current");
constexpr unsigned LINK_MAX_RETRIES = 3;
// WiFi credentials live in WifiCredentials.h; no runtime flash/NVS writes.
constexpr bool WIFI_ENABLED = true;
constexpr char VERSION[] = "1.27";
constexpr uint64_t WEB_COMMAND_MAX_AGE_US = 1000000;
constexpr unsigned WEB_HISTORY_SIZE = 14400; // Four hours, one point/second; PSRAM only.
constexpr unsigned WEB_HISTORY_BATCH = 600;
struct Policy {
  float cutoffV = 3.00f, maxPackC = 50.0f, maxCurrentA = 3.5f;
  float benchMaxV = BENCH_DEFAULT_MAX_V;
  uint64_t maxRunUs = 4ULL * 60 * 60 * 1000000;
};
}
