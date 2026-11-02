#include "Runtime.h"
#include "LoadTemperatureCodec.h"
#include <driver/gpio.h>
#include <esp_rom_sys.h>
namespace {
constexpr gpio_num_t pin=gpio_num_t(cfg::LOAD_TEMP_PIN);
portMUX_TYPE busMux=portMUX_INITIALIZER_UNLOCKED;
void release(){gpio_set_level(pin,1);}
bool resetBus() {
 release();esp_rom_delay_us(5);if(!gpio_get_level(pin))return false;
 gpio_set_level(pin,0);esp_rom_delay_us(480);
 portENTER_CRITICAL(&busMux);release();esp_rom_delay_us(70);bool present=!gpio_get_level(pin);portEXIT_CRITICAL(&busMux);
 esp_rom_delay_us(410);return present && gpio_get_level(pin);
}
void writeSlot(bool bit) {
 portENTER_CRITICAL(&busMux);gpio_set_level(pin,0);esp_rom_delay_us(bit?6:60);release();portEXIT_CRITICAL(&busMux);
 esp_rom_delay_us(bit?64:10);
}
bool readSlot() {
 portENTER_CRITICAL(&busMux);gpio_set_level(pin,0);esp_rom_delay_us(3);release();esp_rom_delay_us(10);
 bool bit=gpio_get_level(pin);portEXIT_CRITICAL(&busMux);esp_rom_delay_us(57);return bit;
}
void byteWrite(uint8_t byte){for(unsigned i=0;i<8;++i){writeSlot(byte&1);byte>>=1;}}
uint8_t byteRead(){uint8_t byte=0;for(unsigned i=0;i<8;++i)if(readSlot())byte|=1U<<i;return byte;}
bool identify() {
 if(!resetBus())return false;
 byteWrite(0x33);uint8_t rom[8];for(auto &b:rom)b=byteRead();
 return rom[0]==0x28 && loadtemp::crc8(rom,7)==rom[7];
}
bool convert() {
 if(!identify() || !resetBus())return false;
 byteWrite(0xCC);byteWrite(0x4E);byteWrite(0);byteWrite(0);byteWrite(0x3F); // 10-bit, no EEPROM writes.
 if(!resetBus())return false;
 byteWrite(0xCC);byteWrite(0x44);return true;
}
float readTemperature() {
 if(!readSlot() || !resetBus())return NAN; // Conversion must have finished.
 byteWrite(0xCC);byteWrite(0xBE);uint8_t scratch[9];for(auto &b:scratch)b=byteRead();
 return loadtemp::decode(scratch);
}
}
void runLoadTemperature(void *) {
 gpio_set_level(pin,1);gpio_set_direction(pin,GPIO_MODE_INPUT_OUTPUT_OD);gpio_set_pull_mode(pin,GPIO_FLOATING);
 for(;;) {
  bool ok=convert();vTaskDelay(pdMS_TO_TICKS(200)); // 10-bit conversion maximum 187.5 ms.
  CriticalEvent e;e.kind=EventKind::LOAD_TEMP;e.temperature=ok?readTemperature():NAN;e.at=nowUs64();postCritical(e);
  vTaskDelay(pdMS_TO_TICKS(50));
 }
}
