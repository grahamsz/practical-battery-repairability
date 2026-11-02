/* Battery Tester V1: standard LILYGO T-Display S3 + INA238 (user revision).
   See README.txt and VALIDATION.txt. NOT hardware-validated on S3.
   Preserved C3 V8 source: reference/EgoRmtSinglePin_V8_reference.ino.
   USB power and pack-derived 5V are mutually exclusive.
*/
#include "Runtime.h"
#include "ArchiveRuntime.h"
#include <driver/gpio.h>
#include <esp_arduino_version.h>
#include <esp_idf_version.h>

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "Select standard ESP32S3 Dev Module; this pin map is for T-Display S3."
#endif
#if ESP_ARDUINO_VERSION_MAJOR != 3 || ESP_IDF_VERSION_MAJOR != 5 || ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5,3,0)
#error "Requires Arduino-ESP32 3.x with ESP-IDF 5.3 through 5.x."
#endif

// IDF static task stack sizes are bytes; backing arrays are internal SRAM.
static StaticTask_t controlTask, egoTask, inaTask, displayTask, consoleTask;
static StaticTask_t networkTask, archiveTask, temperatureTask;
static StackType_t archiveStack[8192/sizeof(StackType_t)], temperatureStack[4096/sizeof(StackType_t)];
static StackType_t controlStack[12288/sizeof(StackType_t)], egoStack[8192/sizeof(StackType_t)], inaStack[6144/sizeof(StackType_t)];
static StackType_t displayStack[8192/sizeof(StackType_t)], consoleStack[10240/sizeof(StackType_t)];
static StackType_t networkStack[8192/sizeof(StackType_t)];

void setup() {
  // First actions, before Serial/display/I2C/RMT: preload and configure LOW.
  gpio_set_level(gpio_num_t(cfg::LEN),0);
  gpio_set_direction(gpio_num_t(cfg::LEN),GPIO_MODE_OUTPUT);
  gpio_set_level(gpio_num_t(cfg::POWER),1);
  gpio_set_direction(gpio_num_t(cfg::POWER),GPIO_MODE_OUTPUT);
  gpio_set_direction(gpio_num_t(cfg::MAKITA_DATA),GPIO_MODE_INPUT);
  gpio_set_direction(gpio_num_t(cfg::MAKITA_EN),GPIO_MODE_INPUT);
  gpio_set_pull_mode(gpio_num_t(cfg::MAKITA_DATA),GPIO_FLOATING);
  gpio_set_pull_mode(gpio_num_t(cfg::MAKITA_EN),GPIO_FLOATING);
  gpio_set_direction(gpio_num_t(cfg::EGO),GPIO_MODE_INPUT); // Released before RMT ownership.
  gpio_set_pull_mode(gpio_num_t(cfg::EGO),GPIO_FLOATING);
  gpio_set_direction(gpio_num_t(cfg::PAGE_BUTTON),GPIO_MODE_INPUT);
  gpio_set_direction(gpio_num_t(cfg::RUN_BUTTON),GPIO_MODE_INPUT);
  gpio_set_pull_mode(gpio_num_t(cfg::PAGE_BUTTON),GPIO_PULLUP_ONLY);
  gpio_set_pull_mode(gpio_num_t(cfg::RUN_BUTTON),GPIO_PULLUP_ONLY);
  initializeRuntime();
  initializeArchive();
  // First radio startup can calibrate/store PHY data in the prebuilt SDK.
  // Finish it with LEN LOW, before any RMT diagnostic session can begin.
  if(cfg::WIFI_ENABLED) initializeNetwork(); // Does not wait for association/DHCP.
  controllerTaskHandle=xTaskCreateStaticPinnedToCore(runController,"TestController",sizeof(controlStack),nullptr,23,controlStack,&controlTask,1);
  if(!controllerTaskHandle) { gpio_set_level(gpio_num_t(cfg::LEN),0); return; }
  if(!xTaskCreateStaticPinnedToCore(runLoadTemperature,"LoadTemp",sizeof(temperatureStack),nullptr,4,temperatureStack,&temperatureTask,0)) latchFault(Fault::LOAD_SENSOR);
  // WiFi's high-priority task runs on core 0. Keep bounded INA reads on core 1,
  // below both safety/control and EGO; LCD/HTTP/serial remain on core 0.
  if(!xTaskCreateStaticPinnedToCore(runInaMonitor,"InaMonitor",sizeof(inaStack),nullptr,cfg::INA_TASK_PRIORITY,inaStack,&inaTask,cfg::INA_TASK_CORE)) latchFault(Fault::INA_INIT);
  if(!xTaskCreateStaticPinnedToCore(runEgoTransport,"EgoTransport",sizeof(egoStack),nullptr,20,egoStack,&egoTask,1)) latchFault(Fault::RMT_INIT);
  // EGO runs at higher priority on setup's core and arms RX before setup
  // resumes. Only now start the recording scan on the other core.
  if(!xTaskCreateStaticPinnedToCore(runArchive,"RunArchive",sizeof(archiveStack),nullptr,2,archiveStack,&archiveTask,0)) latchFault(Fault::STORAGE);
  if(!xTaskCreateStaticPinnedToCore(runDisplay,"Display",sizeof(displayStack),nullptr,2,displayStack,&displayTask,0)) latchFault(Fault::DISPLAY_INIT);
  if(!xTaskCreateStaticPinnedToCore(runConsole,"Console",sizeof(consoleStack),nullptr,3,consoleStack,&consoleTask,0)) latchFault(Fault::CRITICAL_DROP);
  if(cfg::WIFI_ENABLED && !xTaskCreateStaticPinnedToCore(runNetwork,"Network",sizeof(networkStack),nullptr,1,networkStack,&networkTask,0))
    logEvent("Network task unavailable; local controls remain active");
}
void loop() { vTaskDelay(pdMS_TO_TICKS(1000)); }
