#pragma once
#include <stdint.h>
#include <math.h>
namespace loadtemp {
inline uint8_t crc8(const uint8_t *p,unsigned n) {
 uint8_t crc=0;for(unsigned i=0;i<n;++i){uint8_t b=p[i];for(unsigned j=0;j<8;++j){bool mix=(crc^b)&1;crc>>=1;if(mix)crc^=0x8C;b>>=1;}}return crc;
}
inline float decode(const uint8_t (&scratch)[9]) {
 if(crc8(scratch,8)!=scratch[8] || scratch[4]!=0x3F || scratch[5]!=0xFF || scratch[7]!=0x10)return NAN;
 const int16_t raw=int16_t(uint16_t(scratch[0])|(uint16_t(scratch[1])<<8));
 const float c=float(raw&~3)/16;return c>=-55 && c<=125?c:NAN;
}
}
