/*
  EGO SINGLE-PIN RMT CELL POLLER -- V8

  Uses V7's working single-pin RMT transport, including the TX routing fix.
  Read topology/capacity/temperatures/flash once, then poll cells 1-14 forever.
  No retries, query skipping, or resumption across battery wakes. A failed
  exchange stops polling; 'r' clears everything for a fresh button handshake.
  Each printed SWEEP contains exactly one complete set of 14 replies.
  dt is first request submission to final reply capture; rate uses consecutive
  sweep completion times. span is first-to-last reply time, NOT simultaneous
  ADC sampling. The battery's own ADC update rate is unknown.

  Target: ESP32-C3; Arduino-ESP32 3.1.x or newer using ESP-IDF 5.x.
  Board for the existing 01Space C3 LCD board: LOLIN C3 PICO.
  USB CDC On Boot: Enabled, if using the board's native USB serial port.
  Serial monitor: 115200 baud. No extra Arduino libraries are required.

  NEW WIRING -- NOT compatible with the previous grounded-source TX circuit:
    Q1 N-channel MOSFET drain: battery DATA.
    Q1 source: GPIO7.
    Q1 gate: ESP 3.3 V (permanent connection).
    10 kohm: GPIO7 to 3.3 V.
    470 ohm: DATA to 5 V, standalone querying only.
    Battery B-: ESP GND and 5 V supply ground.
  Remove the old gate resistors and 47k/100k receive divider. GPIO1 is unused.
  Verify the physical MOSFET pinout. The 2N7000 needs its DATA LOW level checked
  at 3.3 V gate drive; its specified on-resistance uses higher gate voltages.

  Do not run active queries while an OEM charger/tool is attached. For passive
  captures remove the external 470 ohm pull-up and set LISTEN_ONLY_ON_BOOT=true
  (or select 'l' BEFORE attaching the charger). DATA is the logic contact,
  never the pack's positive power terminal.

  Transport:
    RMT TX and RX share GPIO7, open-drain, 1 MHz resolution, no DMA.
    Bit 1 = LOW 200 us + released 600 us; bit 0 = LOW 600 us + released 200 us.
    Each command is a leading zero bit followed by 9 bytes, LSB first.
    RX is paused for our TX and rearmed by the TX-complete ISR, avoiding echo.
    96 hardware symbols per direction fit complete 73-bit command frames.
    This reserves all four C3 RMT memory blocks; don't add an RMT LED driver.
    A GPIO activity ISR ONLY timestamps the last transition for collision
    avoidance. It does not decode bits or measure received pulse widths.
    No delayMicroseconds(), per-bit GPIO writes, or software pulse sampling.

  Behavior:
    Only ADJUST and diagnostic READ commands are transmitted.
    No charger, output-enable, current-setting or flash-write commands exist.
    Commands: p last complete sweep + initial info, r clear/restart,
              s stop, l toggle passive listening, v raw-frame debug, h help.
    Initial temperatures/flash are snapshots; the continuous loop reads cells
    only. 'p' explicitly labels old complete results with their age.
    Results survive only until 'r' or ESP reset. CAP is nominal, not measured.

  Driver reference: https://docs.espressif.com/projects/esp-idf/en/v5.3.2/
                    esp32c3/api-reference/peripherals/rmt.html
*/

#include <Arduino.h>
#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <driver/gpio.h>
#include <driver/rmt_tx.h>
#include <driver/rmt_rx.h>
#include <driver/rmt_encoder.h>
#include <esp_timer.h>
#include <esp_intr_alloc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <stdarg.h>
#include <string.h>

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error "Select an ESP32-C3 board, e.g. LOLIN C3 PICO. This sketch reserves C3 RMT memory."
#endif
#if ESP_IDF_VERSION_MAJOR != 5 || ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 3, 0)
#error "Use Arduino-ESP32 3.1.x or newer with ESP-IDF 5.3-5.x (not Arduino 2.x or IDF 6)."
#endif

static constexpr gpio_num_t DATA_PIN = GPIO_NUM_7;
static constexpr bool LISTEN_ONLY_ON_BOOT = false;
static constexpr uint32_t RMT_RESOLUTION_HZ = 1000000;
static constexpr size_t RMT_MEMORY_SYMBOLS = 96;
static constexpr uint32_t QUERY_TIMEOUT_US = 425000;
static constexpr uint32_t PENDING_TX_TIMEOUT_US = 20000;
static constexpr uint32_t TX_WATCHDOG_US = 200000;

// BEGIN TESTABLE CODEC -- standalone, independent of Arduino/FreeRTOS.
static constexpr uint32_t FRAME_GAP_US = 1500;
static constexpr uint32_t GLITCH_MAX_US = 80;
static constexpr uint32_t BIT_1_MAX_US = 400;
static constexpr uint32_t BIT_0_MAX_US = 900;
static constexpr size_t COMMAND_BITS = 73;
static constexpr size_t CAPTURE_SYMBOLS = 96;

enum class FrameKind : uint8_t { EMPTY, STATUS40, COMMAND, BAD_TIMING, BAD_LENGTH, BAD_START, BAD_CRC, OVERFLOW };

struct DecodedFrame {
  FrameKind kind = FrameKind::EMPTY;
  uint8_t bytes[9] = {};
  uint16_t bits = 0;
  uint16_t shortestLow = 0xFFFF;
  uint16_t longestLow = 0;
  uint16_t glitches = 0;
};

struct EgoCodec {
  static uint8_t crc8(const uint8_t *data, size_t length) {
    uint8_t crc = 0;
    while (length--) {
      uint8_t value = *data++;
      for (uint8_t i = 0; i < 8; ++i) {
        const bool mix = (crc ^ value) & 1U;
        crc >>= 1;
        if (mix) crc ^= 0x8C;
        value >>= 1;
      }
    }
    return crc;
  }

  static void command(const char *wire, uint16_t argument, uint8_t out[9]) {
    out[0] = argument & 0xFF;
    out[1] = argument >> 8;
    memcpy(out + 2, wire, 6);
    out[8] = crc8(out, 8);
  }

  static rmt_symbol_word_t bitSymbol(bool bit) {
    rmt_symbol_word_t s = {};
    s.level0 = 0;
    s.duration0 = bit ? 200 : 600;
    s.level1 = 1;  // Open-drain HIGH means release, never drive HIGH.
    s.duration1 = bit ? 600 : 200;
    return s;
  }

  static void encode(const uint8_t bytes[9], rmt_symbol_word_t out[COMMAND_BITS]) {
    out[0] = bitSymbol(false);
    for (size_t i = 0; i < 72; ++i) out[i + 1] = bitSymbol((bytes[i / 8] >> (i % 8)) & 1U);
  }

  static DecodedFrame decode(const rmt_symbol_word_t *symbols, size_t count, bool overflow) {
    DecodedFrame out;
    if (overflow || count >= CAPTURE_SYMBOLS) {
      out.kind = FrameKind::OVERFLOW;
      return out;
    }
    uint8_t bits[16] = {};
    bool badTiming = false;
    bool ended = false;
    // RMT can start with either polarity. Decode LOW intervals, not symbol
    // indices; ignore trailing zero-duration hardware terminators.
    for (size_t i = 0; i < count; ++i) {
      for (uint8_t half = 0; half < 2; ++half) {
        const uint32_t duration = half ? symbols[i].duration1 : symbols[i].duration0;
        const uint8_t level = half ? symbols[i].level1 : symbols[i].level0;
        if (!duration) continue;
        if (level) {
          if (duration >= FRAME_GAP_US && out.bits) ended = true;
          continue;
        }
        if (duration < GLITCH_MAX_US) { ++out.glitches; continue; }
        if (ended || duration >= BIT_0_MAX_US) { badTiming = true; continue; }
        if (duration < out.shortestLow) out.shortestLow = duration;
        if (duration > out.longestLow) out.longestLow = duration;
        if (out.bits >= sizeof(bits) * 8) {
          out.kind = FrameKind::OVERFLOW;
          return out;
        }
        if (duration < BIT_1_MAX_US) bits[out.bits / 8] |= 1U << (out.bits % 8);
        ++out.bits;
      }
    }
    if (badTiming) { out.kind = FrameKind::BAD_TIMING; return out; }
    if (!out.bits) return out;
    if (out.bits == 40) {
      memcpy(out.bytes, bits, 5);
      out.kind = (out.bytes[0] == 0xAA && crc8(out.bytes, 4) == out.bytes[4])
                   ? FrameKind::STATUS40 : FrameKind::BAD_CRC;
      return out;
    }
    if (out.bits != COMMAND_BITS) { out.kind = FrameKind::BAD_LENGTH; return out; }
    if (bits[0] & 1U) { out.kind = FrameKind::BAD_START; return out; }
    for (size_t i = 0; i < 72; ++i) {
      if (bits[(i + 1) / 8] & (1U << ((i + 1) % 8))) out.bytes[i / 8] |= 1U << (i % 8);
    }
    out.kind = crc8(out.bytes, 8) == out.bytes[8] ? FrameKind::COMMAND : FrameKind::BAD_CRC;
    return out;
  }
};
// END TESTABLE CODEC

enum class QueryKind : uint8_t { CELL, SPC, CAP, TEMP, FLASH };
struct Query { const char *wire; uint16_t argument; QueryKind kind; uint8_t index; };
static const Query QUERY_PLAN[] = {
  {"LOV_DR", 0x0000, QueryKind::CELL, 0}, {"LOV_DR", 0x0100, QueryKind::CELL, 1},
  {"LOV_DR", 0x0200, QueryKind::CELL, 2}, {"LOV_DR", 0x0300, QueryKind::CELL, 3},
  {"LOV_DR", 0x0400, QueryKind::CELL, 4}, {"LOV_DR", 0x0500, QueryKind::CELL, 5},
  {"LOV_DR", 0x0600, QueryKind::CELL, 6}, {"LOV_DR", 0x0700, QueryKind::CELL, 7},
  {"LOV_DR", 0x0800, QueryKind::CELL, 8}, {"LOV_DR", 0x0900, QueryKind::CELL, 9},
  {"LOV_DR", 0x0A00, QueryKind::CELL, 10}, {"LOV_DR", 0x0B00, QueryKind::CELL, 11},
  {"LOV_DR", 0x0C00, QueryKind::CELL, 12}, {"LOV_DR", 0x0D00, QueryKind::CELL, 13},
  {"CPS_DR", 0x0000, QueryKind::SPC, 0}, {"PAC_DR", 0x0000, QueryKind::CAP, 0},
  {"PMT_DR", 0x0000, QueryKind::TEMP, 0}, {"PMT_DR", 0x0100, QueryKind::TEMP, 1},
  {"HSF_DR", 0x3800, QueryKind::FLASH, 0x38}, {"HSF_DR", 0x7800, QueryKind::FLASH, 0x78},
  {"HSF_DR", 0x7900, QueryKind::FLASH, 0x79}, {"HSF_DR", 0x7A00, QueryKind::FLASH, 0x7A},
  {"HSF_DR", 0x7B00, QueryKind::FLASH, 0x7B}
};
static constexpr size_t QUERY_COUNT = sizeof(QUERY_PLAN) / sizeof(QUERY_PLAN[0]);

class EgoRmtScanner {
  enum class State : uint8_t { WAIT_START, WAIT_ADJUST, WAIT_QUERY, STOPPED };
  enum class TxKind : uint8_t { ADJUST, QUERY };
  struct RawCapture {
    uint32_t epoch;
    uint32_t endedUs;
    uint16_t count;
    bool overflow;
    rmt_symbol_word_t symbols[CAPTURE_SYMBOLS];
  };
  struct LogLine { char text[224]; };
  struct PendingTx {
    bool valid = false;
    TxKind kind = TxKind::ADJUST;
    uint32_t scheduledUs = 0;
    uint8_t bytes[9] = {};
  } pending;

  rmt_channel_handle_t rx = nullptr, tx = nullptr;
  rmt_encoder_handle_t encoder = nullptr;
  rmt_receive_config_t receiveConfig = {};
  rmt_symbol_word_t rxBuffer[CAPTURE_SYMBOLS] = {};
  rmt_symbol_word_t txBuffer[COMMAND_BITS] = {}; // Must outlive asynchronous TX.
  QueueHandle_t captures = nullptr, logs = nullptr, commands = nullptr;
  TaskHandle_t worker = nullptr;
  esp_timer_handle_t idleTimer = nullptr;
  volatile bool autoReceive = false, txBusy = false, txCompleted = false;
  volatile uint32_t epoch = 0, lastEdgeUs = 0, txEndUs = 0;
  volatile uint32_t captureDrops = 0, rearmFailures = 0;
  volatile esp_err_t rearmError = ESP_OK;
  uint32_t txStartUs = 0, waitSinceUs = 0, validCommands = 0, badFrames = 0;
  uint32_t logDrops = 0, statusFrames = 0, lastStatusMs = 0;
  bool responseArmed = false, fault = false, ready = false;
  bool listenOnly = LISTEN_ONLY_ON_BOOT, verbose = false;
  bool reportPending = false;
  bool haveSweep = false;
  State state = State::WAIT_START;
  size_t queryIndex = 14; // Initial metadata, then continuous cells 0..13.
  uint16_t cellCv[14] = {}, workingCv[14] = {}, temperatureF[2] = {};
  uint32_t replyUs[14] = {};
  uint32_t sweepCount = 0, sweepStartedUs = 0, lastSweepEndedUs = 0;
  uint32_t lastSweepUs = 0, lastPeriodUs = 0, lastSpanUs = 0;
  bool haveTemp[2] = {};
  uint8_t flashValue[256] = {};
  bool haveFlash[256] = {};
  uint8_t series = 0, parallel = 0;
  uint16_t capacity = 0, adjustReply = 0;
  bool haveSpc = false, haveCapacity = false, haveAdjust = false;
  uint8_t firstStatus[5] = {}, lastStatus[5] = {};
  bool haveStatus = false;

  static uint32_t nowUs() { return static_cast<uint32_t>(esp_timer_get_time()); }

  void logf(const char *format, ...) {
    LogLine line = {};
    va_list args;
    va_start(args, format);
    vsnprintf(line.text, sizeof(line.text), format, args);
    va_end(args);
    if (xQueueSend(logs, &line, 0) != pdTRUE) ++logDrops;
  }

  static void hex(const uint8_t *bytes, size_t count, char *out, size_t capacity) {
    size_t pos = 0;
    for (size_t i = 0; i < count && pos + 4 <= capacity; ++i) {
      const int n = snprintf(out + pos, capacity - pos, i ? " %02X" : "%02X", bytes[i]);
      if (n <= 0) break;
      pos += static_cast<size_t>(n);
    }
  }

  static void queryName(size_t index, char *out, size_t capacity) {
    if (index >= QUERY_COUNT) { snprintf(out, capacity, "done"); return; }
    const Query &q = QUERY_PLAN[index];
    switch (q.kind) {
      case QueryKind::CELL: snprintf(out, capacity, "CELL[%u]", q.index + 1); break;
      case QueryKind::SPC: snprintf(out, capacity, "RD_SPC"); break;
      case QueryKind::CAP: snprintf(out, capacity, "RD_CAP"); break;
      case QueryKind::TEMP: snprintf(out, capacity, "RD_TMP[%u]", q.index); break;
      case QueryKind::FLASH: snprintf(out, capacity, "RD_FSH[0x%02X]", q.index); break;
    }
  }

  const char *stateName() const {
    if (fault) return "RMT_FAULT";
    if (listenOnly) return "PASSIVE";
    if (txBusy) return "TRANSMITTING";
    if (pending.valid) return "WAIT_IDLE";
    switch (state) {
      case State::WAIT_START: return "WAIT_START";
      case State::WAIT_ADJUST: return "WAIT_ADJUST";
      case State::WAIT_QUERY: return queryIndex < 14 ? "CELL_SWEEP" : "INITIAL_INFO";
      case State::STOPPED: return "STOPPED";
    }
    return "?";
  }

  // Activity only: pulse-width decoding belongs entirely to RMT + EgoCodec.
  static void IRAM_ATTR onActivity(void *arg) {
    auto *self = static_cast<EgoRmtScanner *>(arg);
    self->lastEdgeUs = static_cast<uint32_t>(esp_timer_get_time());
  }

  static bool IRAM_ATTR onReceive(rmt_channel_handle_t channel,
                                  const rmt_rx_done_event_data_t *data, void *arg) {
    auto *self = static_cast<EgoRmtScanner *>(arg);
    BaseType_t wake = pdFALSE;
    if (self->autoReceive) {
      RawCapture frame = {};
      frame.epoch = self->epoch;
      frame.endedUs = static_cast<uint32_t>(esp_timer_get_time());
      frame.overflow = data->num_symbols >= CAPTURE_SYMBOLS;
      frame.count = data->num_symbols < CAPTURE_SYMBOLS ? data->num_symbols : CAPTURE_SYMBOLS;
      bool anyLow = false;
      for (uint16_t i = 0; i < frame.count; ++i) {
        frame.symbols[i] = data->received_symbols[i];
        if ((!frame.symbols[i].level0 && frame.symbols[i].duration0) ||
            (!frame.symbols[i].level1 && frame.symbols[i].duration1)) anyLow = true;
      }
      // Copy before reusing rxBuffer; no dangling driver-owned pointers.
      if (anyLow || frame.overflow) {
        if (xQueueSendFromISR(self->captures, &frame, &wake) != pdTRUE) ++self->captureDrops;
        vTaskNotifyGiveFromISR(self->worker, &wake);
      }
      const esp_err_t err = rmt_receive(channel, self->rxBuffer, sizeof(self->rxBuffer), &self->receiveConfig);
      if (err != ESP_OK) {
        self->rearmError = err;
        ++self->rearmFailures;
        vTaskNotifyGiveFromISR(self->worker, &wake);
      }
    }
    return wake == pdTRUE;
  }

  static bool IRAM_ATTR onTransmit(rmt_channel_handle_t,
                                   const rmt_tx_done_event_data_t *, void *arg) {
    auto *self = static_cast<EgoRmtScanner *>(arg);
    BaseType_t wake = pdFALSE;
    self->txEndUs = static_cast<uint32_t>(esp_timer_get_time());
    // RX was enabled but not armed during our waveform. Arm it here, before
    // waking the task or printing anything, to catch a prompt battery reply.
    self->autoReceive = true;
    const esp_err_t err = rmt_receive(self->rx, self->rxBuffer, sizeof(self->rxBuffer), &self->receiveConfig);
    if (err != ESP_OK) { self->rearmError = err; ++self->rearmFailures; }
    self->txBusy = false;
    self->txCompleted = true;
    vTaskNotifyGiveFromISR(self->worker, &wake);
    return wake == pdTRUE;
  }

  static void onIdleTimer(void *arg) {
    auto *self = static_cast<EgoRmtScanner *>(arg);
    if (self->worker) xTaskNotifyGive(self->worker);
  }

  void failTransport(const char *where, esp_err_t err) {
    if (fault) return;
    fault = true;
    autoReceive = false;
    pending.valid = false;
    responseArmed = false;
    if (tx) rmt_disable(tx);
    if (rx) rmt_disable(rx);
    txBusy = false;
    // Physically release the GPIO even if peripheral setup failed halfway.
    gpio_set_direction(DATA_PIN, GPIO_MODE_INPUT);
    logf("RMT FAULT at %s: %s (0x%X). GPIO released; restart ESP after correcting setup.",
         where, esp_err_to_name(err), static_cast<unsigned>(err));
  }

  bool restartCapture(bool arm) {
    autoReceive = false;
    ++epoch; // Reject any frame queued before this transport boundary.
    esp_err_t err = rmt_disable(rx);
    if (err == ESP_OK) err = rmt_enable(rx);
    if (err != ESP_OK) { failTransport("RX restart", err); return false; }
    xQueueReset(captures);
    if (arm) {
      autoReceive = true;
      err = rmt_receive(rx, rxBuffer, sizeof(rxBuffer), &receiveConfig);
      if (err != ESP_OK) { failTransport("RX arm", err); return false; }
    }
    return true;
  }

  bool busIdle(uint32_t &idleUs) const {
    const uint32_t first = lastEdgeUs;
    const int level = gpio_get_level(DATA_PIN);
    const uint32_t now = nowUs();
    const uint32_t second = lastEdgeUs;
    idleUs = now - second;
    return level == 1 && first == second && idleUs >= FRAME_GAP_US;
  }

  void schedule(TxKind kind) {
    if (fault || listenOnly || queryIndex >= QUERY_COUNT) return;
    pending.kind = kind;
    pending.scheduledUs = nowUs();
    if (kind == TxKind::ADJUST) EgoCodec::command("TSUJDA", 0, pending.bytes);
    else EgoCodec::command(QUERY_PLAN[queryIndex].wire, QUERY_PLAN[queryIndex].argument, pending.bytes);
    pending.valid = true;
    responseArmed = false;
    state = kind == TxKind::ADJUST ? State::WAIT_ADJUST : State::WAIT_QUERY;
  }

  void sendPending() {
    if (!pending.valid || txBusy || fault || listenOnly) return;
    const uint32_t age = nowUs() - pending.scheduledUs;
    if (age > PENDING_TX_TIMEOUT_US) {
      pending.valid = false;
      responseArmed = false;
      stopRun("bus stayed busy; command not sent");
      return;
    }
    uint32_t idleUs;
    if (!busIdle(idleUs)) {
      // Wake once the remaining quiet interval expires. No spin loop, no
      // per-bit delays. New activity is checked again at the next wake.
      if (!esp_timer_is_active(idleTimer)) {
        const uint32_t remaining = idleUs < FRAME_GAP_US ? FRAME_GAP_US - idleUs : FRAME_GAP_US;
        esp_timer_start_once(idleTimer, remaining < 20 ? 20 : remaining);
      }
      return;
    }
    if (esp_timer_is_active(idleTimer)) esp_timer_stop(idleTimer);
    EgoCodec::encode(pending.bytes, txBuffer);
    if (!restartCapture(false)) return;
    // Creating/stopping a channel takes time: recheck activity before TX.
    if (!busIdle(idleUs)) {
      autoReceive = true;
      const esp_err_t err = rmt_receive(rx, rxBuffer, sizeof(rxBuffer), &receiveConfig);
      if (err != ESP_OK) failTransport("RX resume after busy bus", err);
      return;
    }
    rmt_transmit_config_t config = {};
    config.flags.eot_level = 1;
    config.flags.queue_nonblocking = 1;
    config.loop_count = 0;
    txCompleted = false;
    txBusy = true;
    txStartUs = nowUs();
    if (pending.kind == TxKind::QUERY && queryIndex == 0) sweepStartedUs = txStartUs;
    const esp_err_t err = rmt_transmit(tx, encoder, txBuffer, sizeof(txBuffer), &config);
    if (err != ESP_OK) { failTransport("TX submit", err); return; }
    pending.valid = false;
    char bytes[32] = {};
    hex(pending.bytes, 9, bytes, sizeof(bytes));
    if (verbose) logf("TX %s  idle=%lu us", bytes, static_cast<unsigned long>(idleUs));
  }

  void stopRun(const char *reason) {
    pending.valid = responseArmed = false;
    state = State::STOPPED;
    memset(workingCv, 0, sizeof(workingCv));
    logf("STOPPED: %s. No retry. Use r, then wake the battery.", reason);
  }

  void publishSweep(uint32_t endedUs) {
    memcpy(cellCv, workingCv, sizeof(cellCv));
    lastSweepUs = endedUs - sweepStartedUs;
    lastPeriodUs = haveSweep ? endedUs - lastSweepEndedUs : lastSweepUs;
    lastSpanUs = replyUs[13] - replyUs[0];
    lastSweepEndedUs = endedUs;
    haveSweep = true;
    ++sweepCount;
    uint32_t sum = 0; uint16_t lo = 0xFFFF, hi = 0;
    char cells[112] = {}; size_t used = 0;
    for (unsigned i = 0; i < 14; ++i) {
      const uint16_t v = cellCv[i];
      sum += v; if (v < lo) lo = v; if (v > hi) hi = v;
      used += snprintf(cells + used, sizeof(cells) - used, "%s%u.%02u",
                       i ? " " : "", v / 100, v % 100);
    }
    logf("SWEEP %lu dt=%.1f ms rate=%.3f Hz span=%.1f ms sum=%.2f V spread=%u mV | %s",
         static_cast<unsigned long>(sweepCount), lastSweepUs / 1000.0,
         lastPeriodUs ? 1000000.0 / lastPeriodUs : 0.0, lastSpanUs / 1000.0,
         sum / 100.0, (hi - lo) * 10U, cells);
  }

  void recordResponse(const uint8_t *bytes, uint32_t endedUs) {
    const Query &q = QUERY_PLAN[queryIndex];
    if (memcmp(bytes + 2, q.wire, 6)) return;
    const uint16_t data = bytes[0] | (uint16_t(bytes[1]) << 8);
    // RD_VOL replies carry voltage, not the requested cell index. Keep only
    // one request outstanding; never skip/retry and misassign a late reply.
    switch (q.kind) {
      case QueryKind::CELL:
        workingCv[q.index] = data;
        replyUs[q.index] = endedUs;
        if (q.index == 13) publishSweep(endedUs);
        break;
      case QueryKind::SPC:
        series = bytes[1]; parallel = bytes[0] + 1; haveSpc = true;
        logf("RX RD_SPC = %uS %uP", series, parallel);
        if (series != 14) { stopRun("this cell poller requires a 14S pack"); return; }
        break;
      case QueryKind::CAP:
        capacity = data; haveCapacity = true;
        logf("RX RD_CAP = %.2f Ah/cell (nominal field)", data / 100.0);
        break;
      case QueryKind::TEMP:
        temperatureF[q.index] = data; haveTemp[q.index] = true;
        logf("RX RD_TMP[%u] = %u F / %.1f C (initial snapshot)", q.index, data, (data - 32.0) * 5.0 / 9.0);
        break;
      case QueryKind::FLASH:
        flashValue[q.index] = bytes[0]; haveFlash[q.index] = true;
        logf("RX RD_FSH[0x%02X] = 0x%02X", q.index, bytes[0]);
        break;
    }
    responseArmed = false;
    // Metadata is queried only on entry. After cell 14, immediately wrap to 1.
    if (++queryIndex == QUERY_COUNT || queryIndex == 14) queryIndex = 0;
    schedule(TxKind::QUERY);
  }

  void handleFrame(const RawCapture &raw) {
    if (raw.epoch != epoch) return;
    const DecodedFrame frame = EgoCodec::decode(raw.symbols, raw.count, raw.overflow);
    if (frame.kind == FrameKind::EMPTY) return;
    if (verbose) logf("RMT RX symbols=%u bits=%u low=%u..%u us glitches=%u kind=%u lag=%lu us",
                      raw.count, frame.bits, frame.shortestLow, frame.longestLow, frame.glitches,
                      static_cast<unsigned>(frame.kind), static_cast<unsigned long>(nowUs() - raw.endedUs));
    if (frame.kind == FrameKind::STATUS40) {
      ++statusFrames;
      const bool changed = !haveStatus || memcmp(lastStatus, frame.bytes, 5);
      if (!haveStatus) memcpy(firstStatus, frame.bytes, 5);
      memcpy(lastStatus, frame.bytes, 5);
      haveStatus = true;
      if (changed || verbose) {
        char text[24] = {}; hex(frame.bytes, 5, text, sizeof(text));
        logf("AA40/status %s  state=%s", text, stateName());
      }
      if (!listenOnly && (state == State::WAIT_QUERY || state == State::WAIT_ADJUST))
        stopRun("battery returned to status traffic");
      return;
    }
    if (frame.kind != FrameKind::COMMAND) { ++badFrames; return; }
    ++validCommands;
    const uint8_t *bytes = frame.bytes;
    const uint16_t data = bytes[0] | (uint16_t(bytes[1]) << 8);
    if (verbose || listenOnly) {
      char text[32] = {}; hex(bytes, 9, text, sizeof(text));
      logf("RX CMD %s", text);
    }
    if (listenOnly || fault || state == State::STOPPED) return;
    if (memcmp(bytes + 2, "_TRATS", 6) == 0) {
      if (state == State::WAIT_START) {
        schedule(TxKind::ADJUST);
        logf("RX START_ -> ADJUST");
      } else stopRun("battery restarted the handshake");
      return;
    }
    // Unsolicited, delayed, or own frames must never be assigned to a query.
    if (!responseArmed || txBusy || pending.valid ||
        static_cast<int32_t>(raw.endedUs - waitSinceUs) < 0) return;
    if (state == State::WAIT_ADJUST && memcmp(bytes + 2, "TSUJDA", 6) == 0) {
      adjustReply = data; haveAdjust = true;
      responseArmed = false;
      logf("RX ADJUST 0x%04X -> initial info, then continuous 14-cell sweeps", data);
      schedule(TxKind::QUERY);
    } else if (state == State::WAIT_QUERY) recordResponse(bytes, raw.endedUs);
  }

  void clearResults() {
    queryIndex = 14;
    memset(cellCv, 0, sizeof(cellCv)); memset(workingCv, 0, sizeof(workingCv));
    memset(replyUs, 0, sizeof(replyUs));
    memset(haveTemp, 0, sizeof(haveTemp)); memset(temperatureF, 0, sizeof(temperatureF));
    memset(haveFlash, 0, sizeof(haveFlash)); memset(flashValue, 0, sizeof(flashValue));
    series = parallel = 0; capacity = adjustReply = 0;
    haveSpc = haveCapacity = haveAdjust = haveStatus = haveSweep = false;
    sweepCount = sweepStartedUs = lastSweepEndedUs = lastSweepUs = lastPeriodUs = lastSpanUs = 0;
    statusFrames = validCommands = badFrames = 0;
    pending.valid = responseArmed = reportPending = false;
    state = State::WAIT_START;
  }

  void help() {
    logf("Commands: p=last report, r=clear/restart, s=stop, l=toggle passive, v=raw debug, h=help");
    logf("Mode: %s. GPIO7 only; Q1 gate=3.3V, source=GPIO7, drain=DATA.", listenOnly ? "PASSIVE (no TX)" : "ACTIVE (standalone pack only)");
    logf("Initial info once, then cells 1..14 continuously. No retries. SWEEP voltages are in cell order.");
  }

  void report() {
    logf("========== EGO CELL POLLER REPORT ==========");
    logf("State: %s; complete sweeps=%lu", stateName(), static_cast<unsigned long>(sweepCount));
    if (haveAdjust) logf("ADJUST: 0x%04X", adjustReply);
    if (haveSpc) logf("Topology: %uS %uP", series, parallel);
    if (haveCapacity && haveSpc) logf("Nominal capacity: %.2f Ah/cell; %.2f Ah pack", capacity / 100.0, capacity * parallel / 100.0);
    for (uint8_t i = 0; i < 2; ++i)
      if (haveTemp[i]) logf("Initial temperature %u: %u F / %.1f C", i, temperatureF[i], (temperatureF[i] - 32.0) * 5.0 / 9.0);
    if (haveSweep) {
      logf("Last COMPLETE sweep: age=%.3f s; duration=%.1f ms; rate=%.3f Hz; first-to-last reply span=%.1f ms",
           (nowUs() - lastSweepEndedUs) / 1000000.0, lastSweepUs / 1000.0,
           lastPeriodUs ? 1000000.0 / lastPeriodUs : 0.0, lastSpanUs / 1000.0);
      for (uint8_t i = 0; i < 14; ++i) logf("Cell %02u: %.2f V", i + 1, cellCv[i] / 100.0);
    } else logf("No complete cell sweep yet.");
    const uint8_t addresses[] = {0x38, 0x78, 0x79, 0x7A, 0x7B};
    for (uint8_t a : addresses)
      if (haveFlash[a]) logf("Initial flash/status [%02X]: %02X", a, flashValue[a]);
    logf("Frames: commands=%lu status=%lu bad=%lu; captureDrops=%lu rearmErrors=%lu logDrops=%lu",
         static_cast<unsigned long>(validCommands), static_cast<unsigned long>(statusFrames),
         static_cast<unsigned long>(badFrames), static_cast<unsigned long>(captureDrops),
         static_cast<unsigned long>(rearmFailures), static_cast<unsigned long>(logDrops));
  }

  void serviceConsoleCommand(char c) {
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (c == 'h' || c == '?') help();
    else if (c == 'p') reportPending = true;
    else if (c == 'v') { verbose = !verbose; logf("Raw-frame debug %s", verbose ? "ON" : "OFF"); }
    else if (c == 's') stopRun("user request");
    else if (c == 'l' || c == 'r') {
      if (c == 'l') listenOnly = !listenOnly;
      clearResults();
      if (!fault) restartCapture(true);
      logf("Results cleared. %s", listenOnly ? "PASSIVE: no commands sent." : "ACTIVE: detach charger/tool; wake battery button.");
    }
  }

  void poll() {
      if (rearmError != ESP_OK) failTransport("RX rearm callback", rearmError);
      if (txCompleted) {
        txCompleted = false;
        waitSinceUs = txEndUs;
        responseArmed = !fault && !listenOnly && !pending.valid &&
                        (state == State::WAIT_ADJUST || state == State::WAIT_QUERY);
      }
      if (txBusy && nowUs() - txStartUs > TX_WATCHDOG_US) failTransport("TX watchdog", ESP_ERR_TIMEOUT);
      // Process controls before replies, but never reset a buffer while TX
      // owns it. Commands entered during the 58 ms TX remain queued.
      if (!txBusy) {
        char c;
        while (xQueueReceive(commands, &c, 0) == pdTRUE) serviceConsoleCommand(c);
      }
      RawCapture raw;
      while (xQueueReceive(captures, &raw, 0) == pdTRUE) handleFrame(raw);
      if (responseArmed && !fault && nowUs() - waitSinceUs > QUERY_TIMEOUT_US)
        stopRun(state == State::WAIT_ADJUST ? "ADJUST handshake timed out" : "read response timed out");
      sendPending(); // Submit before formatting a report or periodic logs.
      if (reportPending) { reportPending = false; report(); }
      if (millis() - lastStatusMs >= 3000) {
        lastStatusMs = millis();
        char name[32]; queryName(queryIndex, name, sizeof(name));
        logf("STATUS %s next=%s sweeps=%lu line=%s drops=%lu bad=%lu", stateName(), name,
             static_cast<unsigned long>(sweepCount), gpio_get_level(DATA_PIN) ? "HIGH" : "LOW",
             static_cast<unsigned long>(captureDrops), static_cast<unsigned long>(badFrames));
      }
  }

  void run() {
    autoReceive = true;
    const esp_err_t initial = rmt_receive(rx, rxBuffer, sizeof(rxBuffer), &receiveConfig);
    if (initial != ESP_OK) failTransport("initial RX", initial);
    logf("*** EGO SINGLE-PIN RMT V8 -- CONTINUOUS CELLS -- GPIO7 ***");
    help();
    logf("Wake battery button. One timeout stops polling; r starts a fresh run.");
    for (;;) {
      poll();
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1));
    }
  }

  static void taskEntry(void *arg) { static_cast<EgoRmtScanner *>(arg)->run(); }

  esp_err_t initRmt() {
    esp_err_t err;
    // RX setup also configures GPIO mode. Allocate RX first, then TX, so the
    // final output configuration is open-drain (not RX's default push-pull).
    gpio_set_level(DATA_PIN, 1);
    gpio_set_direction(DATA_PIN, GPIO_MODE_INPUT);
    rmt_rx_channel_config_t rc = {};
    rc.gpio_num = DATA_PIN;
    rc.clk_src = RMT_CLK_SRC_DEFAULT;
    rc.resolution_hz = RMT_RESOLUTION_HZ;
    rc.mem_block_symbols = RMT_MEMORY_SYMBOLS;
    rc.intr_priority = 3;
    rc.flags.io_loop_back = true;
    if ((err = rmt_new_rx_channel(&rc, &rx)) != ESP_OK) return err;
    rmt_tx_channel_config_t tc = {};
    tc.gpio_num = DATA_PIN;
    tc.clk_src = RMT_CLK_SRC_DEFAULT;
    tc.resolution_hz = RMT_RESOLUTION_HZ;
    tc.mem_block_symbols = RMT_MEMORY_SYMBOLS;
    tc.trans_queue_depth = 1;
    tc.intr_priority = 3;
    tc.flags.io_loop_back = true;
    tc.flags.io_od_mode = true;
    if ((err = rmt_new_tx_channel(&tc, &tx)) != ESP_OK) return err;
    // Do NOT call gpio_set_direction()/pinMode()/gpio_config() here.
    // IDF's gpio_output_enable() reconnects SIG_GPIO_OUT_IDX, disconnecting
    // RMT TX even though rmt_transmit() still reports success. The two flags
    // above already provide GPIO input + open-drain output. Pull mode below
    // changes only the bias resistors and preserves the peripheral routing.
    if ((err = gpio_set_pull_mode(DATA_PIN, GPIO_FLOATING)) != ESP_OK) return err;
    rmt_copy_encoder_config_t ec = {};
    if ((err = rmt_new_copy_encoder(&ec, &encoder)) != ESP_OK) return err;
    if ((err = rmt_enable(rx)) != ESP_OK) return err;
    if ((err = rmt_enable(tx)) != ESP_OK) return err;
    // IDF 5 initially sets the RMT idle output LOW. Prime its idle latch HIGH
    // before arming reception or installing the normal TX callback.
    rmt_symbol_word_t released = {};
    released.level0 = released.level1 = 1;
    released.duration0 = released.duration1 = 2;
    rmt_transmit_config_t prime = {};
    prime.flags.eot_level = 1;
    if ((err = rmt_transmit(tx, encoder, &released, sizeof(released), &prime)) != ESP_OK) return err;
    if ((err = rmt_tx_wait_all_done(tx, 100)) != ESP_OK) return err;
    receiveConfig.signal_range_min_ns = 1000;
    // Hardware glitch filtering is clock-limited: do NOT put the 80 us
    // software threshold here. EgoCodec applies that threshold afterwards.
    receiveConfig.signal_range_max_ns = FRAME_GAP_US * 1000;
    rmt_rx_event_callbacks_t rcb = {};
    rcb.on_recv_done = onReceive;
    if ((err = rmt_rx_register_event_callbacks(rx, &rcb, this)) != ESP_OK) return err;
    rmt_tx_event_callbacks_t tcb = {};
    tcb.on_trans_done = onTransmit;
    if ((err = rmt_tx_register_event_callbacks(tx, &tcb, this)) != ESP_OK) return err;
    esp_timer_create_args_t timerArgs = {};
    timerArgs.callback = onIdleTimer;
    timerArgs.arg = this;
    timerArgs.name = "ego_idle";
    if ((err = esp_timer_create(&timerArgs, &idleTimer)) != ESP_OK) return err;
    err = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    if ((err = gpio_set_intr_type(DATA_PIN, GPIO_INTR_ANYEDGE)) != ESP_OK) return err;
    if ((err = gpio_isr_handler_add(DATA_PIN, onActivity, this)) != ESP_OK) return err;
    lastEdgeUs = nowUs();
    return ESP_OK;
  }

public:
  void begin() {
    Serial.begin(115200);
    delay(1000);
    logs = xQueueCreate(48, sizeof(LogLine));
    captures = xQueueCreate(6, sizeof(RawCapture));
    commands = xQueueCreate(16, sizeof(char));
    if (!logs || !captures || !commands) {
      gpio_set_direction(DATA_PIN, GPIO_MODE_INPUT);
      Serial.println("Allocation failed; GPIO released. Restart ESP.");
      return;
    }
    const esp_err_t err = initRmt();
    if (err != ESP_OK) {
      failTransport("initialization", err);
      return;
    }
    // Higher priority than serial output; ISR callbacks rearm RX independently.
    if (xTaskCreate(taskEntry, "ego_protocol", 8192, this, 12, &worker) != pdPASS) {
      failTransport("protocol task allocation", ESP_ERR_NO_MEM);
      return;
    }
    ready = true;
  }

  void console() {
    // Serial/USB may stall or be unplugged; never block the protocol task.
    if (ready) {
      for (unsigned i = 0; i < 16 && Serial.available(); ++i) {
        const char c = Serial.read();
        if (c == '\r' || c == '\n' || c == ' ') continue;
        if (xQueueSend(commands, &c, 0) == pdTRUE) xTaskNotifyGive(worker);
      }
    }
    static LogLine line = {};
    static size_t offset = 0, length = 0;
    if (logs && !length && xQueueReceive(logs, &line, 0) == pdTRUE) {
      length = strlen(line.text);
      line.text[length++] = '\n'; // vsnprintf left room for this terminator.
      offset = 0;
    }
    if (length && Serial) {
      const int room = Serial.availableForWrite();
      if (room > 0) {
        const size_t remaining = length - offset;
        const size_t count = remaining < static_cast<size_t>(room) ? remaining : static_cast<size_t>(room);
        offset += Serial.write(reinterpret_cast<const uint8_t *>(line.text + offset), count);
        if (offset >= length) length = offset = 0;
      }
    }
    delay(1); // Scheduler yield only; never used for bus timing.
  }
};

static EgoRmtScanner scanner;
void setup() { scanner.begin(); }
void loop() { scanner.console(); }
