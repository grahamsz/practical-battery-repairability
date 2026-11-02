#include "Runtime.h"
#include "ControllerModel.h"
#include <driver/gpio.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_lcd_io_i80.h>
#include <freertos/semphr.h>
#include <stdarg.h>

namespace {
// Bundled ESP-IDF esp_lcd driver; no TFT_eSPI/Arduino_GFX dependency.
// I80 pins, landscape mirror and 35-pixel gap follow LILYGO's factory example.
DMA_ATTR uint16_t pixels[320*16];
StaticSemaphore_t doneControl;
SemaphoreHandle_t done;
esp_lcd_panel_handle_t panel;
uint16_t foreground = 0xFFFF, background = 0;
bool IRAM_ATTR transferDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *) {
  BaseType_t wake = pdFALSE; xSemaphoreGiveFromISR(done,&wake); return wake == pdTRUE;
}
// Compact original 5x7 row font, uppercase with lowercase folded for display.
const uint8_t letters[26][7] = {
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
 {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
 {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
 {7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
 {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
 {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}
};
const uint8_t digits[10][7] = {
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
 {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
 {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
 {14,17,17,15,1,1,14}
};
uint8_t glyph(char ch, unsigned y) {
  if (ch >= 'a' && ch <= 'z') ch -= 32;
  if (ch >= 'A' && ch <= 'Z') return letters[ch-'A'][y];
  if (ch >= '0' && ch <= '9') return digits[ch-'0'][y];
  switch (ch) {
    case '.': return y == 6 ? 4 : 0;
    case ':': return y == 2 || y == 5 ? 4 : 0;
    case '-': return y == 3 ? 14 : 0;
    case '+': return y == 3 ? 14 : (y >= 2 && y <= 4 ? 4 : 0);
    case '/': return y >= 1 && y <= 5 ? 1 << (y-1) : 0;
    case '>': return y == 3 ? 2 : ((y == 2 || y == 4) ? 4 : ((y == 1 || y == 5) ? 8 : 0));
    case '=': return y == 2 || y == 4 ? 14 : 0;
    case '!': return y < 4 || y == 6 ? 4 : 0;
    case '?': { const uint8_t a[7]={14,17,1,2,4,0,4}; return a[y]; }
    case '*': return y == 3 ? 31 : (y == 2 || y == 4 ? 10 : 0);
    case '%': { const uint8_t a[7]={25,25,2,4,8,19,19}; return a[y]; }
    default: return 0;
  }
}
void textAt(int x, int y, unsigned scale, const char *format, ...) __attribute__((format(printf,4,5)));
void textAt(int x, int y, unsigned scale, const char *format, ...) {
  char line[100]; va_list ap; va_start(ap,format); vsnprintf(line,sizeof(line),format,ap); va_end(ap);
  for (const char *p=line; *p && x < 320; ++p, x += 6*scale)
    for (unsigned gy=0; gy<7; ++gy) for (unsigned gx=0; gx<5; ++gx)
      if (glyph(*p,gy) & (1 << (4-gx)))
        for (unsigned dy=0; dy<scale; ++dy) for (unsigned dx=0; dx<scale; ++dx) {
          int xx=x+gx*scale+dx, yy=y+gy*scale+dy;
          if (xx>=0 && xx<320 && yy>=0 && yy<16) pixels[yy*320+xx]=foreground;
        }
}
bool initializeDisplay() {
  done = xSemaphoreCreateBinaryStatic(&doneControl);
  gpio_set_level(gpio_num_t(cfg::LCD_RD),1); gpio_set_direction(gpio_num_t(cfg::LCD_RD),GPIO_MODE_OUTPUT);
  esp_lcd_i80_bus_handle_t bus;
  esp_lcd_i80_bus_config_t bc = {};
  bc.dc_gpio_num=cfg::LCD_DC; bc.wr_gpio_num=cfg::LCD_WR; bc.clk_src=LCD_CLK_SRC_DEFAULT;
  for (unsigned i=0;i<8;++i) bc.data_gpio_nums[i]=cfg::LCD_DATA[i];
  bc.bus_width=8; bc.max_transfer_bytes=sizeof(pixels);
  if (esp_lcd_new_i80_bus(&bc,&bus)!=ESP_OK) return false;
  esp_lcd_panel_io_i80_config_t ic = {};
  ic.cs_gpio_num=cfg::LCD_CS; ic.pclk_hz=16000000; ic.trans_queue_depth=1;
  ic.on_color_trans_done=transferDone; ic.lcd_cmd_bits=ic.lcd_param_bits=8;
  ic.dc_levels.dc_data_level=1; ic.flags.swap_color_bytes=1;
  esp_lcd_panel_io_handle_t io;
  if (esp_lcd_new_panel_io_i80(bus,&ic,&io)!=ESP_OK) return false;
  esp_lcd_panel_dev_config_t pc = {};
  pc.reset_gpio_num=cfg::LCD_RST; pc.rgb_ele_order=LCD_RGB_ELEMENT_ORDER_RGB; pc.bits_per_pixel=16;
  if (esp_lcd_new_panel_st7789(io,&pc,&panel)!=ESP_OK) return false;
  if (esp_lcd_panel_reset(panel)!=ESP_OK || esp_lcd_panel_init(panel)!=ESP_OK ||
      esp_lcd_panel_invert_color(panel,true)!=ESP_OK || esp_lcd_panel_swap_xy(panel,true)!=ESP_OK ||
      esp_lcd_panel_mirror(panel,false,true)!=ESP_OK || esp_lcd_panel_set_gap(panel,0,35)!=ESP_OK ||
      esp_lcd_panel_disp_on_off(panel,true)!=ESP_OK) return false;
  gpio_set_direction(gpio_num_t(cfg::BACKLIGHT),GPIO_MODE_OUTPUT); gpio_set_level(gpio_num_t(cfg::BACKLIGHT),1);
  return true;
}
const char *value(char *out, float v, bool valid, unsigned decimals=2) {
  if (!valid || !isfinite(v)) strlcpy(out,"N/A",16);
  else snprintf(out,16,"%.*f",decimals,double(v));
  return out;
}
// Presentation floor only; signed INA measurements still drive protection,
// accounting and diagnostics. Missing values must remain unavailable.
float displayFloor(float v) { return isfinite(v) ? std::max(0.0f,v) : v; }
// Three quiet pages: overview, groups, and temperatures/network. Debug detail
// remains available through Serial REPORT without occupying the LCD.
void drawStrip(const Snapshot &s, const NetworkSnapshot &net, unsigned row, uint64_t now) {
  const uint16_t muted=0x9CD3, accent=0x4FBA;
  foreground=0xFFFF; background=0x0842;
  if(!row) background=s.state==TestState::FAULT ? 0x8800 : (s.load ? 0x02A8 : 0x1967);
  for(auto &p:pixels) p=background;
  char a[16],b[16];
  const bool live=s.ina.valid && ControllerModel::fresh(now,s.ina.at,cfg::INA_FRESH_US);
  if(!row) {
    textAt(6,1,1,"%s  /  %s",profileName(s.profile),stateName(s.state));
    textAt(248,1,1,"LOAD %s",s.load?"ON":"OFF"); return;
  }
  if(row==10) {
    foreground=muted;
    textAt(6,0,1,net.connected && net.available ? "WEB HTTP://%s" : (net.connected?"WEB UNAVAILABLE":"WIFI CONNECTING..."),net.ip);
    return;
  }
  if(s.page==1 && s.profile==Profile::EGO) {
    if(row>=1 && row<=7) for(unsigned col=0;col<2;++col) {
      unsigned i=row-1+col*7; const auto &v=s.latest[i];
      bool stale=!ControllerModel::fresh(now,v.at,cfg::CELL_FRESH_US);
      foreground=stale?muted:(s.complete.valid && i+1==s.complete.minIndex?0xFFE0:0xFFFF);
      textAt(6+col*160,0,2,"%02u %s%s",i+1,value(a,v.volts,v.valid),stale?"!":"V");
    }
    if(row==8) { foreground=accent; textAt(6,3,1,"SPREAD %s MV",value(a,s.complete.spreadV*1000,s.complete.valid,0)); }
    if(row==9) { foreground=muted; textAt(6,3,1,"! OLD READING    B1: NEXT PAGE"); }
    return;
  }
  if(s.page==2) {
    switch(row) {
      case 1: foreground=accent; textAt(6,3,1,"TEMPERATURES"); break;
      case 2: textAt(6,0,2,"PACK 1   %s C",value(a,s.tempC[0],ControllerModel::fresh(now,s.tempAt[0],cfg::TEMP_FRESH_US),1)); break;
      case 3: textAt(6,0,2,"PACK 2   %s C",value(a,s.tempC[1],ControllerModel::fresh(now,s.tempAt[1],cfg::TEMP_FRESH_US),1)); break;
      case 4: textAt(6,0,2,"BOARD    %s C",value(a,s.ina.dieC,live,1)); break;
      case 5: foreground=muted; textAt(6,3,1,"BOARD = INA238 DIE"); break;
      case 6: textAt(6,0,2,"LOAD     %s C",value(a,s.loadC,ControllerModel::fresh(now,s.loadTempAt,cfg::LOAD_TEMP_FRESH_US),1)); break;
      case 7: foreground=accent; textAt(6,3,1,"SESSION %s",s.energy.incomplete?"PARTIAL - DATA GAP":"MEASURED LOAD BRANCH"); break;
      case 8: foreground=muted; textAt(6,3,1,"B1: NEXT    B1 HOLD: CHANGE PROFILE"); break;
      case 9: foreground=0xFFE0; textAt(6,3,1,"DISCONNECT PACK AFTER TEST"); break;
    }
    return;
  }
  switch(row) {
    case 1:
      foreground=accent;
      if(s.haveTopology && s.haveCapacity) textAt(6,3,1,"EGO %uS%uP    NOMINAL %.2F AH",s.series,s.parallel,double(s.capacity*s.parallel*0.01f));
      else textAt(6,3,1,s.profile==Profile::BENCH?"BENCH SUPPLY / 10 SECOND RUN":"WAKE PACK TO CONNECT");
      break;
    case 2: textAt(6,0,2,"%s V",value(a,s.ina.busV,live)); textAt(170,0,2,"%s A",value(b,displayFloor(s.ina.currentA),live)); break;
    case 3:
      foreground=muted;
      textAt(6,3,1,"POWER %s W",value(a,displayFloor(s.ina.powerW),live,1));
      textAt(170,3,1,"PACK %s C",value(b,fmaxf(s.tempC[0],s.tempC[1]),ControllerModel::fresh(now,s.tempAt[0],cfg::TEMP_FRESH_US)&&ControllerModel::fresh(now,s.tempAt[1],cfg::TEMP_FRESH_US),1)); break;
    case 4:
      foreground=accent; textAt(6,4,1,"SESSION DELIVERED%s",s.energy.incomplete?" - PARTIAL":""); break;
    case 5:
      textAt(6,0,2,"%s AH",value(a,s.energy.ah,s.energy.started,3)); textAt(170,0,2,"%s WH",value(b,s.energy.wh,s.energy.started,1)); break;
    case 6: {
      const uint64_t sec=s.totals.startedOnce?((s.totals.stopped?s.totals.stopped:now)-s.totals.started)/1000000:0;
      foreground=muted; textAt(6,3,1,"RUN %02llu:%02llu:%02llu",sec/3600,sec/60%60,sec%60);
      if(s.profile==Profile::EGO) textAt(170,3,1,"MIN G%02u %sV",s.complete.minIndex,value(a,s.complete.minV,s.complete.valid));
      break;
    }
    case 7:
      if(s.reason!=Fault::NONE) { foreground=s.state==TestState::FAULT?0xFAAA:0xFFE0; textAt(6,3,1,"%s %u",faultName(s.reason),s.detail); }
      else if(s.state==TestState::OBSERVE) textAt(6,3,1,"CHECKING PACK  %u / 3 SWEEPS",s.observations);
      else if(!live) { foreground=0xFFE0; textAt(6,3,1,"MEASUREMENTS UNAVAILABLE"); }
      else textAt(6,3,1,s.load?"DISCHARGE IN PROGRESS":"LOAD IS OFF");
      break;
    case 8: foreground=muted;
      if(s.linkRecovering)textAt(6,3,1,s.retryAt?"LINK RETRY PENDING / LOAD OFF":"RECONNECTING / WAKE PACK IF NEEDED");
      else if(s.state==TestState::OBSERVE && s.reason==Fault::USER_STOP)textAt(6,3,1,"RECOVERY / REARM: %u OF 3 SWEEPS",s.observations);
      else textAt(6,3,1,s.load?"BUTTON 2: STOP":(s.state==TestState::READY?"HOLD B2 1S / RELEASE TO START":"B1: PAGE    WEB: NEW SESSION"));
      break;
    case 9: foreground=0xFFE0; textAt(6,3,1,"DISCONNECT PACK AFTER TEST"); break;
  }
}
}

void runDisplay(void *) {
  if (!initializeDisplay()) { latchFault(Fault::DISPLAY_INIT); vTaskDelete(nullptr); return; }
  for (;;) {
    Snapshot s=readSnapshot(); const auto net=readNetwork(); const uint64_t now=nowUs64();
    for(unsigned row=0;row<11;++row) {
      drawStrip(s,net,row,now);
      const unsigned y=row*16, height=std::min(16U,170U-y);
      if(esp_lcd_panel_draw_bitmap(panel,0,y,320,y+height,pixels)!=ESP_OK || xSemaphoreTake(done,pdMS_TO_TICKS(40))!=pdTRUE) {
        latchFault(Fault::DISPLAY_INIT); vTaskDelete(nullptr); return;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(250));
  }
}
