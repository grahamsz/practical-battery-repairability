#include "Runtime.h"
#include <driver/gpio.h>
#include <driver/rmt_tx.h>
#include <driver/rmt_rx.h>
#include <driver/rmt_encoder.h>
#include <esp_intr_alloc.h>
#include <hal/gpio_ll.h>
#include <hal/rmt_ll.h>
#include <soc/rmt_periph.h>
#include "EgoCodec.h"
#include "EgoDiagnostics.h"

// Adapted directly from reference/EgoRmtSinglePin_V8_reference.ino.
// Codec, callbacks, RX-before-TX routing, idle priming and send path retained.
static constexpr gpio_num_t DATA_PIN = gpio_num_t(cfg::EGO);
static constexpr uint32_t RMT_RESOLUTION_HZ = cfg::RMT_HZ;
static constexpr size_t RMT_MEMORY_SYMBOLS = cfg::RMT_MEMORY_SYMBOLS;
static constexpr uint32_t QUERY_TIMEOUT_US = cfg::QUERY_TIMEOUT_US;
static constexpr uint32_t PENDING_TX_TIMEOUT_US = cfg::PENDING_TX_TIMEOUT_US;
static constexpr uint32_t TX_WATCHDOG_US = cfg::TX_WATCHDOG_US;

enum class QueryKind : uint8_t { CELL, SPC, CAP, TEMP };
struct Query { const char *wire; uint16_t argument; QueryKind kind; uint8_t index; };
static const Query QUERY_PLAN[] = {
  {"LOV_DR", 0x0000, QueryKind::CELL, 0},
  {"LOV_DR", 0x0100, QueryKind::CELL, 1},
  {"LOV_DR", 0x0200, QueryKind::CELL, 2},
  {"LOV_DR", 0x0300, QueryKind::CELL, 3},
  {"LOV_DR", 0x0400, QueryKind::CELL, 4},
  {"LOV_DR", 0x0500, QueryKind::CELL, 5},
  {"LOV_DR", 0x0600, QueryKind::CELL, 6},
  {"LOV_DR", 0x0700, QueryKind::CELL, 7},
  {"LOV_DR", 0x0800, QueryKind::CELL, 8},
  {"LOV_DR", 0x0900, QueryKind::CELL, 9},
  {"LOV_DR", 0x0A00, QueryKind::CELL, 10},
  {"LOV_DR", 0x0B00, QueryKind::CELL, 11},
  {"LOV_DR", 0x0C00, QueryKind::CELL, 12},
  {"LOV_DR", 0x0D00, QueryKind::CELL, 13},
  {"CPS_DR", 0, QueryKind::SPC, 0}, {"PAC_DR", 0, QueryKind::CAP, 0},
  {"PMT_DR", 0, QueryKind::TEMP, 0}, {"PMT_DR", 0x0100, QueryKind::TEMP, 1}
};
static constexpr size_t QUERY_COUNT = sizeof(QUERY_PLAN)/sizeof(QUERY_PLAN[0]);

class EgoTransport {
  enum class State : uint8_t { WAIT_START, WAIT_ADJUST, WAIT_QUERY, STOPPED };
  enum class TxKind : uint8_t { ADJUST, QUERY };
  struct RawCapture {
    uint32_t epoch, endedUs;
    uint64_t ended64Us;
    uint16_t count;
    bool overflow;
    rmt_symbol_word_t symbols[CAPTURE_SYMBOLS];
  };
  struct PendingTx {
    bool valid = false;
    TxKind kind = TxKind::ADJUST;
    uint32_t scheduledUs = 0;
    uint8_t bytes[9] = {};
  } pending;
  rmt_channel_handle_t rx = nullptr, tx = nullptr;
  rmt_encoder_handle_t encoder = nullptr;
  rmt_receive_config_t receiveConfig = {};
  rmt_symbol_word_t rxBuffer[CAPTURE_SYMBOLS] = {}, txBuffer[COMMAND_BITS] = {};
  QueueHandle_t captures = nullptr;
  StaticQueue_t captureControl;
  alignas(8) uint8_t captureStorage[6*sizeof(RawCapture)];
  TaskHandle_t worker = nullptr;
  esp_timer_handle_t idleTimer = nullptr;
  volatile bool autoReceive = false, txBusy = false, txCompleted = false;
  volatile uint32_t epoch = 0, lastEdgeUs = 0, txEndUs = 0;
  volatile uint32_t activityStampUs = 0; // Actual GPIO edges only, never idle priming.
  volatile uint32_t activityEdges = 0, txStartEdges = 0, txObservedEdges = 0;
  volatile uint32_t captureDrops = 0, rearmFailures = 0;
  volatile esp_err_t rearmError = ESP_OK;
  uint32_t txStartUs = 0, waitSinceUs = 0, generation = 1, seenDrops = 0;
  uint8_t queryRetries = 0;
  bool retryAfterPulse = false;
  uint32_t sweeps = 0;
  uint64_t sweepRequestedAt = 0;
  bool benchPaused = false;
  uint32_t pauseAckGeneration = 0;
  bool responseArmed = false, fault = false, initialInfo = true;
  bool recoveryProbe = false;
  bool recoveryContinuation = false;
  uint8_t recoveryResumeIndex = 0;
  State state = State::WAIT_START;
  size_t queryIndex = 14;
  uint16_t topology = 0;
  EgoDiagnostics diagnostics;
  uint32_t seenActivityStamp = 0;
  uint64_t diagnosticsPublishedAt = 0;
  struct CallbackStats {
    uint32_t callbacks = 0, idle = 0, low = 0, queued = 0, at = 0;
    uint32_t first = 0;
    uint16_t symbols = 0;
  } callbackStats, callbackBaseline;
  portMUX_TYPE callbackMux = portMUX_INITIALIZER_UNLOCKED;
  int rxHardwareIndex = -1, rxInputSignal = -1;
  CallbackStats readCallbackStats() {
    CallbackStats result;
    portENTER_CRITICAL(&callbackMux); result = callbackStats; portEXIT_CRITICAL(&callbackMux);
    return result;
  }
  static uint32_t nowUs() { return static_cast<uint32_t>(esp_timer_get_time()); }
  void resetDiagnostics() {
    diagnostics = EgoDiagnostics{}; diagnostics.generation = generation;
    seenActivityStamp = activityStampUs; diagnosticsPublishedAt = 0;
    callbackBaseline = readCallbackStats();
  }
  void updateDiagnostics() {
    const uint32_t activity = activityStampUs;
    const uint64_t now = nowUs64();
    if(activity != seenActivityStamp) {
      seenActivityStamp = activity;
      diagnostics.activityAt = egoActivityTime(activity,now);
    }
    if(now-diagnosticsPublishedAt < cfg::EGO_DIAGNOSTIC_PERIOD_US) return;
    const auto stats = readCallbackStats();
    if(stats.callbacks-callbackBaseline.callbacks != diagnostics.callbacks)
      diagnostics.callbackAt = egoActivityTime(stats.at,nowUs64());
    diagnostics.callbacks = stats.callbacks-callbackBaseline.callbacks;
    diagnostics.idleCallbacks = stats.idle-callbackBaseline.idle;
    diagnostics.lowCallbacks = stats.low-callbackBaseline.low;
    diagnostics.queued = stats.queued-callbackBaseline.queued;
    if(diagnostics.callbacks) {
      diagnostics.callbackSymbols = stats.symbols;
      diagnostics.callbackFirst = stats.first;
    }
    // Read-only S3 register inspection. Never repair or rewrite the matrix,
    // pin direction, RMT state or timing from diagnostic code.
    if(rxHardwareIndex >= 0) {
      diagnostics.rxChannel = SOC_RMT_TX_CANDIDATES_PER_GROUP+rxHardwareIndex;
      diagnostics.inputGpio = gpio_ll_get_in_signal_connected_io(&GPIO,rxInputSignal);
      diagnostics.hardwareEnabled = RMT.chmconf[rxHardwareIndex].conf1.rx_en_chm;
      diagnostics.filterEnabled = RMT.chmconf[rxHardwareIndex].conf1.rx_filter_en_chm;
      diagnostics.filterTicks = RMT.chmconf[rxHardwareIndex].conf1.rx_filter_thres_chm;
      diagnostics.idleTicks = rmt_ll_rx_get_idle_thres(&RMT,rxHardwareIndex);
      diagnostics.clockDivider = rmt_ll_rx_get_channel_clock_div(&RMT,rxHardwareIndex);
      diagnostics.memoryBlocks = rmt_ll_rx_get_mem_blocks(&RMT,rxHardwareIndex);
      diagnostics.hardwareStatus = rmt_ll_rx_get_status_word(&RMT,rxHardwareIndex);
      diagnostics.hardwareInterrupts = rmt_ll_rx_get_interrupt_status_raw(&RMT,rxHardwareIndex);
    }
    diagnostics.at = now;
    diagnostics.lineHigh = gpio_get_level(DATA_PIN);
    diagnostics.receiving = autoReceive && !fault;
    diagnostics.transmitting = txBusy;
    diagnostics.halted = transportHalt.load();
    if(fault) diagnostics.state = EgoLinkState::FAULT;
    else if(benchPaused) diagnostics.state = EgoLinkState::PAUSED;
    else switch(state) {
      case State::WAIT_START: diagnostics.state = EgoLinkState::WAIT_START; break;
      case State::WAIT_ADJUST: diagnostics.state = EgoLinkState::WAIT_ADJUST; break;
      case State::WAIT_QUERY: diagnostics.state = EgoLinkState::QUERY; break;
      case State::STOPPED: diagnostics.state = EgoLinkState::STOPPED; break;
    }
    publishEgoDiagnostics(diagnostics); diagnosticsPublishedAt = now;
  }
  uint16_t queryDetail() const {
    if (state == State::WAIT_ADJUST) return 300;
    if (queryIndex < 14) return queryIndex + 1;
    if (queryIndex == 14) return 200;
    if (queryIndex == 15) return 201;
    return 100 + queryIndex - 16;
  }
  bool emit(EventKind kind, uint16_t value = 0, uint8_t index = 0, uint64_t at = 0) {
    CriticalEvent e; e.kind = kind; e.generation = generation;
    e.at = at ? at : nowUs64(); e.value = value; e.index = index;
    if (kind == EventKind::CELL) e.requestedAt = sweepRequestedAt;
    if (!postCritical(e)) { pending.valid = responseArmed = false; state = State::STOPPED; return false; }
    return true;
  }
  void emitRaw(const char *tag, const uint8_t *bytes, unsigned length) {
    LogRecord r; r.kind = LogKind::RAW; r.at = nowUs64();
    r.profile = Profile(requestedProfile.load());
    strlcpy(r.message, tag, sizeof(r.message)); r.detail = length;
    memcpy(r.message + 8, bytes, length); logRecord(r);
  }
  // Activity only: pulse-width decoding belongs entirely to RMT + EgoCodec.
  static void IRAM_ATTR onActivity(void *arg);

  static bool IRAM_ATTR onReceive(rmt_channel_handle_t channel,
                                  const rmt_rx_done_event_data_t *data, void *arg);

  static bool IRAM_ATTR onTransmit(rmt_channel_handle_t,
                                   const rmt_tx_done_event_data_t *, void *arg);

  static void onIdleTimer(void *arg) {
    auto *self = static_cast<EgoTransport *>(arg);
    if (self->worker) xTaskNotifyGive(self->worker);
  }

  void failTransport(const char *, esp_err_t err) {
    if (fault) return;
    fault = true; autoReceive = false; pending.valid = responseArmed = false;
    if (tx) rmt_disable(tx);
    if (rx) rmt_disable(rx);
    txBusy = false;
    // Deliberate shutdown: release even after partial driver initialization.
    gpio_set_direction(DATA_PIN, GPIO_MODE_INPUT);
    latchFault(Fault::RMT_DRIVER, uint16_t(err));
  }
  void stopRun(Fault reason, uint16_t detail = 0) {
    EgoTraceEntry trace;trace.kind=EgoTraceKind::FAULT;trace.at=nowUs64();
    trace.generation=generation;trace.epoch=epoch;trace.result=uint8_t(reason);trace.detail=detail;
    recordEgoTrace(trace);
    pending.valid = responseArmed = false; state = State::STOPPED;
    latchFault(reason, detail);
  }
  void schedule(TxKind kind) {
    if (fault || state == State::STOPPED || queryIndex >= QUERY_COUNT || transportHalt.load() ||
        requestedProfile.load() == uint32_t(Profile::BENCH)) return;
    pending.kind = kind; pending.scheduledUs = nowUs();
    if (kind == TxKind::ADJUST) EgoCodec::command("TSUJDA", 0, pending.bytes);
    else EgoCodec::command(QUERY_PLAN[queryIndex].wire, QUERY_PLAN[queryIndex].argument, pending.bytes);
    pending.valid = true; responseArmed = false;
    state = kind == TxKind::ADJUST ? State::WAIT_ADJUST : State::WAIT_QUERY;
  }
  bool restartCapture(bool arm) {
    autoReceive = false;
    epoch = epoch + 1; // Reject any frame queued before this transport boundary.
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

  void sendPending() {
    if (!pending.valid || txBusy || fault || requestedProfile.load() == uint32_t(Profile::BENCH)) return;
    if (diagnosticPulseOn.load()) { pending.scheduledUs=nowUs(); return; }
    const uint32_t age = nowUs() - pending.scheduledUs;
    if (age > PENDING_TX_TIMEOUT_US) {
      pending.valid = false;
      responseArmed = false;
      stopRun(Fault::TX_BUSY, queryDetail());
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
    const uint64_t submitted = nowUs64();
    txStartUs = uint32_t(submitted);
    txStartEdges = activityEdges;
    if (pending.kind == TxKind::QUERY && queryIndex == 0) sweepRequestedAt = submitted;
    const esp_err_t err = rmt_transmit(tx, encoder, txBuffer, sizeof(txBuffer), &config);
    if (err != ESP_OK) { failTransport("TX submit", err); return; }
    EgoTraceEntry trace;trace.kind=EgoTraceKind::TX;trace.at=submitted;
    trace.generation=generation;trace.epoch=epoch;trace.count=COMMAND_BITS;
    trace.outputSignal=GPIO.func_out_sel_cfg[DATA_PIN].func_sel;
    trace.outputEnabled=(GPIO.enable & (1U<<DATA_PIN))!=0;
    trace.openDrain=GPIO.pin[DATA_PIN].pad_driver;
    memcpy(trace.bytes,pending.bytes,9);
    for(unsigned i=0;i<COMMAND_BITS;++i)trace.symbols[i]=txBuffer[i].val;
    recordEgoTrace(trace);
    ++diagnostics.sent;
    pending.valid = false;
    if (rawEnabled.load()) emitRaw("TX", pending.bytes, 9);
  }
  void recordResponse(const uint8_t *bytes, uint64_t endedUs) {
    const Query &q = QUERY_PLAN[queryIndex];
    if (memcmp(bytes + 2, q.wire, 6)) return;
    const uint16_t data = bytes[0] | (uint16_t(bytes[1]) << 8);
    EventKind kind = EventKind::CELL;
    switch (q.kind) {
      case QueryKind::CELL: kind = EventKind::CELL; break;
      case QueryKind::SPC:
        if ((data >> 8) != 14 || (topology && topology != data)) { stopRun(Fault::TOPOLOGY, data); return; }
        topology = data; kind = EventKind::SPC; break;
      case QueryKind::CAP: kind = EventKind::CAP; break;
      case QueryKind::TEMP: kind = EventKind::TEMP; break;
    }
    if (!emit(kind, data, q.index, endedUs)) return;
    if(recoveryProbe && q.kind==QueryKind::SPC) {
      if(!emit(EventKind::RECOVERY_PROBE, data, q.index, endedUs))return;
      recoveryProbe=false;
    }
    queryRetries=0;retryAfterPulse=false;
    responseArmed = false;
    // No retry, skip or pipelining: a voltage reply is associated only with q.
    if (queryIndex == 17) {
      if(initialInfo && recoveryContinuation) {
        queryIndex=recoveryResumeIndex;
        emit(EventKind::RECOVERY_RESUME,0,recoveryResumeIndex,endedUs);
      } else queryIndex = initialInfo ? 0 : 14; // Recheck topology after temperature pair.
      initialInfo = false;
    } else if(queryIndex<14 && recoveryContinuation && recoveryResumeIndex>0 && queryIndex==13) {
      queryIndex=0; // Finish the tail of the interrupted sweep before wrapping.
    } else if(queryIndex<14 && recoveryContinuation && recoveryResumeIndex>0 &&
              queryIndex==(recoveryResumeIndex+13)%14) {
      ++sweeps;recoveryContinuation=false;queryIndex=(sweeps%2==0)?16:0;
    } else if (queryIndex == 13) {
      ++sweeps;recoveryContinuation=false;queryIndex = (sweeps % 2 == 0) ? 16 : 0;
    } else if (queryIndex == 14 && !initialInfo) queryIndex = 0;
    else ++queryIndex;
    schedule(TxKind::QUERY);
  }
  void handleFrame(const RawCapture &raw) {
    if (raw.epoch != epoch) { ++diagnostics.staleEpochs; return; }
    const DecodedFrame frame = EgoCodec::decode(raw.symbols, raw.count, raw.overflow);
    EgoTraceEntry trace;trace.kind=EgoTraceKind::RX;trace.at=raw.ended64Us;
    trace.generation=generation;trace.epoch=raw.epoch;trace.result=uint8_t(frame.kind);trace.count=raw.count;
    memcpy(trace.bytes,frame.bytes,9);
    static_assert(CAPTURE_SYMBOLS==96,"trace must hold complete captures");
    for(unsigned i=0;i<raw.count;++i)trace.symbols[i]=raw.symbols[i].val;
    recordEgoTrace(trace);
    recordEgoCapture(diagnostics,frame,raw.count,raw.ended64Us);
    if (frame.kind == FrameKind::EMPTY) return;
    if (frame.kind == FrameKind::OVERFLOW) { stopRun(Fault::RMT_OVERFLOW); return; }
    if (frame.kind == FrameKind::STATUS40) {
      if (rawEnabled.load()) emitRaw("AA40", frame.bytes, 5);
      if (state == State::WAIT_QUERY || state == State::WAIT_ADJUST || fullRunActive.load()) stopRun(Fault::PACK_SHUTDOWN);
      return;
    }
    if (frame.kind != FrameKind::COMMAND) { ++badFramesCount; return; }
    const uint8_t *bytes = frame.bytes;
    if (rawEnabled.load()) emitRaw("RX", bytes, 9);
    if (fault || state == State::STOPPED || transportHalt.load()) return;
    if (memcmp(bytes+2,"_TRATS",6) == 0) {
      if (state == State::WAIT_START || recoveryProbe) {
        recoveryProbe=false;pending.valid=responseArmed=false;state=State::WAIT_START;
        if (emit(EventKind::HANDSHAKE)) schedule(TxKind::ADJUST);
      }
      else stopRun(Fault::SESSION_LOST);
      return;
    }
    if (topology && memcmp(bytes+2,"CPS_DR",6) == 0 &&
        (uint16_t(bytes[0]) | uint16_t(bytes[1])<<8) != topology) { stopRun(Fault::TOPOLOGY); return; }
    // V8 epoch and TX boundary checks, plus reject captures after the timeout
    // even if task scheduling delayed processing of the timeout itself.
    if (!responseArmed || txBusy || pending.valid ||
        !responseInWindow(raw.epoch, epoch, raw.endedUs, waitSinceUs)) return;
    if (state == State::WAIT_ADJUST && memcmp(bytes+2,"TSUJDA",6) == 0) {
      responseArmed = false;
      if (emit(EventKind::SESSION, uint16_t(bytes[0]) | uint16_t(bytes[1])<<8, 0, raw.ended64Us)) schedule(TxKind::QUERY);
    } else if (state == State::WAIT_QUERY) recordResponse(bytes, raw.ended64Us);
  }
  void resetSession(uint32_t next) {
    const size_t previousQueryIndex=queryIndex;
    generation = next;
    resetDiagnostics();
    pending.valid = responseArmed = false;queryRetries=0;retryAfterPulse=false;
    state = State::WAIT_START; queryIndex = 14; initialInfo = true; sweeps = topology = 0;
    recoveryProbe=fullRunActive.load();
    if(!recoveryProbe) { recoveryContinuation=false;recoveryResumeIndex=0; }
    else if(previousQueryIndex<14) { recoveryContinuation=true;recoveryResumeIndex=uint8_t(previousQueryIndex); }
    else if(!recoveryContinuation) { recoveryContinuation=true;recoveryResumeIndex=0; }
    if (fault) { latchFault(Fault::RMT_DRIVER); return; } // driver shutdown requires ESP reset
    if (restartCapture(true)) {
      captureDrops = 0; rearmFailures = 0; seenDrops = 0;
      badFramesCount.store(0); captureDropsCount.store(0); rearmFailuresCount.store(0);
      emit(EventKind::TRANSPORT_READY);
      if(recoveryProbe)schedule(TxKind::QUERY);
    }
  }
  void poll() {
    protocolHeartbeatMs.store(uint32_t(nowUs64()/1000));
    if (requestedProfile.load() == uint32_t(Profile::BENCH)) {
      pending.valid = responseArmed = false; state = State::STOPPED;
      // Let an already-submitted waveform finish at released HIGH. READY
      // requires the acknowledgement below; no next command can be sent.
      if (txBusy) {
        if (uint32_t(nowUs()-txStartUs) > TX_WATCHDOG_US) {
          latchFault(Fault::TX_WATCHDOG); failTransport("bench pause", ESP_ERR_TIMEOUT);
        } else return;
      }
      if (!benchPaused) {
        autoReceive = false;
        if (!fault) {
          const esp_err_t err = rmt_disable(rx);
          if (err != ESP_OK) { failTransport("bench RX pause", err); return; }
        }
        epoch = epoch + 1; xQueueReset(captures); txCompleted = false;
        benchPaused = true;
      }
      const uint32_t next = requestedGeneration.load();
      if(generation != next) { generation = next; resetDiagnostics(); }
      if (pauseAckGeneration != generation && emit(EventKind::TRANSPORT_PAUSED)) pauseAckGeneration = generation;
      return;
    }
    if (benchPaused) {
      benchPaused = false;
      if (!fault) {
        const esp_err_t err = rmt_enable(rx);
        if (err != ESP_OK) failTransport("exit bench RX enable", err);
      }
      resetSession(requestedGeneration.load());
    }
    if (rearmError != ESP_OK) { latchFault(Fault::RMT_REARM, uint16_t(rearmError)); failTransport("RX rearm", rearmError); }
    if (captureDrops != seenDrops) { seenDrops = captureDrops; stopRun(Fault::RMT_CAPTURE_DROP); }
    captureDropsCount.store(captureDrops); rearmFailuresCount.store(rearmFailures);
    if (txCompleted) {
      txCompleted = false; waitSinceUs = txEndUs;
      EgoTraceEntry trace;trace.kind=EgoTraceKind::TX_DONE;
      trace.at=egoActivityTime(txEndUs,nowUs64());trace.generation=generation;trace.epoch=epoch;
      trace.gpioEdges=txObservedEdges;
      trace.outputSignal=GPIO.func_out_sel_cfg[DATA_PIN].func_sel;
      trace.outputEnabled=(GPIO.enable & (1U<<DATA_PIN))!=0;
      trace.openDrain=GPIO.pin[DATA_PIN].pad_driver;
      recordEgoTrace(trace);
      responseArmed = !fault && !pending.valid && (state == State::WAIT_ADJUST || state == State::WAIT_QUERY);
    }
    if (txBusy && uint32_t(nowUs()-txStartUs) > TX_WATCHDOG_US) {
      latchFault(Fault::TX_WATCHDOG); failTransport("TX watchdog", ESP_ERR_TIMEOUT);
    }
    if (transportHalt.load()) { pending.valid = responseArmed = false; state = State::STOPPED; }
    // Never reset the command buffer while hardware owns it.
    if (!txBusy && generation != requestedGeneration.load()) resetSession(requestedGeneration.load());
    RawCapture raw;
    for (unsigned i = 0; i < 6 && xQueueReceive(captures,&raw,0) == pdTRUE; ++i) handleFrame(raw);
    const bool pulseOn=diagnosticPulseOn.load();
    if(retryAfterPulse && !pulseOn && !fault && state==State::WAIT_QUERY) {
      retryAfterPulse=false;
      if(queryRetries<cfg::QUERY_RETRY_LIMIT){++queryRetries;schedule(TxKind::QUERY);}
      else stopRun(Fault::QUERY_TIMEOUT,queryDetail());
    }
    if(responseArmed && !fault && uint32_t(nowUs()-waitSinceUs)>QUERY_TIMEOUT_US) {
      responseArmed=false;
      if(state==State::WAIT_QUERY && pulseOn)retryAfterPulse=true;
      else if(state==State::WAIT_QUERY && queryRetries<cfg::QUERY_RETRY_LIMIT){++queryRetries;schedule(TxKind::QUERY);}
      else stopRun(Fault::QUERY_TIMEOUT,queryDetail());
    }
    sendPending();
  }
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
    // With one RX in this project, identify its matrix route for readback.
    // Allocation/operation remains owned entirely by the public IDF driver.
    for(int i=0; i<SOC_RMT_RX_CANDIDATES_PER_GROUP; ++i) {
      const int signal = rmt_periph_signals.groups[0].channels[SOC_RMT_TX_CANDIDATES_PER_GROUP+i].rx_sig;
      if(gpio_ll_get_in_signal_connected_io(&GPIO,signal)==DATA_PIN) {
        rxHardwareIndex = i; rxInputSignal = signal; break;
      }
    }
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
  void run() {
    worker = xTaskGetCurrentTaskHandle();
    captures = xQueueCreateStatic(6,sizeof(RawCapture),captureStorage,&captureControl);
    generation = requestedGeneration.load();
    resetDiagnostics();
    // This entire initialization executes on core 1, including ISR allocation.
    esp_err_t err = initRmt();
    if (err != ESP_OK) { latchFault(Fault::RMT_INIT, uint16_t(err)); failTransport("init",err); }
    else { autoReceive = true; err = rmt_receive(rx,rxBuffer,sizeof(rxBuffer),&receiveConfig);
      if (err != ESP_OK) failTransport("initial RX",err); else emit(EventKind::TRANSPORT_READY); }
    for (;;) { poll(); updateDiagnostics(); ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(1)); }
  }
};
void IRAM_ATTR EgoTransport::onActivity(void *arg) {
    auto *self = static_cast<EgoTransport *>(arg);
    const uint32_t now = static_cast<uint32_t>(esp_timer_get_time());
    self->lastEdgeUs = now;
    self->activityStampUs = now; // Timestamp and edge count only; no decoding.
    self->activityEdges = self->activityEdges + 1;
  }

bool IRAM_ATTR EgoTransport::onReceive(rmt_channel_handle_t channel,
                                  const rmt_rx_done_event_data_t *data, void *arg) {
    auto *self = static_cast<EgoTransport *>(arg);
    BaseType_t wake = pdFALSE;
    bool queued = false;
    if (self->autoReceive) {
      RawCapture frame = {};
      frame.epoch = self->epoch;
      frame.ended64Us = uint64_t(esp_timer_get_time());
      frame.endedUs = uint32_t(frame.ended64Us);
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
        queued = xQueueSendFromISR(self->captures, &frame, &wake) == pdTRUE;
        if (!queued) self->captureDrops = self->captureDrops + 1;
        vTaskNotifyGiveFromISR(self->worker, &wake);
      }
      // Record before rearming: the driver may reuse received_symbols at once.
      portENTER_CRITICAL_ISR(&self->callbackMux);
      ++self->callbackStats.callbacks;
      if(anyLow) ++self->callbackStats.low; else ++self->callbackStats.idle;
      if(queued) ++self->callbackStats.queued;
      self->callbackStats.at = frame.endedUs;
      self->callbackStats.symbols = frame.count;
      self->callbackStats.first = frame.count ? frame.symbols[0].val : 0;
      portEXIT_CRITICAL_ISR(&self->callbackMux);
      const esp_err_t err = rmt_receive(channel, self->rxBuffer, sizeof(self->rxBuffer), &self->receiveConfig);
      if (err != ESP_OK) {
        self->rearmError = err;
        self->rearmFailures = self->rearmFailures + 1;
        vTaskNotifyGiveFromISR(self->worker, &wake);
      }
    } else {
      portENTER_CRITICAL_ISR(&self->callbackMux);
      ++self->callbackStats.callbacks;
      self->callbackStats.at = uint32_t(esp_timer_get_time());
      self->callbackStats.symbols = data->num_symbols;
      self->callbackStats.first = data->num_symbols ? data->received_symbols[0].val : 0;
      portEXIT_CRITICAL_ISR(&self->callbackMux);
    }
    return wake == pdTRUE;
  }

bool IRAM_ATTR EgoTransport::onTransmit(rmt_channel_handle_t,
                                   const rmt_tx_done_event_data_t *, void *arg) {
    auto *self = static_cast<EgoTransport *>(arg);
    BaseType_t wake = pdFALSE;
    self->txEndUs = static_cast<uint32_t>(esp_timer_get_time());
    self->txObservedEdges = self->activityEdges - self->txStartEdges;
    // RX was enabled but not armed during our waveform. Arm it here, before
    // waking the task or printing anything, to catch a prompt battery reply.
    self->autoReceive = true;
    const esp_err_t err = rmt_receive(self->rx, self->rxBuffer, sizeof(self->rxBuffer), &self->receiveConfig);
    if (err != ESP_OK) { self->rearmError = err; self->rearmFailures = self->rearmFailures + 1; }
    self->txBusy = false;
    self->txCompleted = true;
    vTaskNotifyGiveFromISR(self->worker, &wake);
    return wake == pdTRUE;
  }

static EgoTransport transport; // Internal .bss, never PSRAM.
void runEgoTransport(void *) { transport.run(); }
