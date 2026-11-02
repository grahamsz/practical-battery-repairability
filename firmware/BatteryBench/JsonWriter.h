#pragma once
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include <stddef.h>

class JsonWriter {
  char *buffer;
  size_t capacity, length=0;
  bool overflow=false;
public:
  JsonWriter(char *p, size_t n): buffer(p),capacity(n) { if(n) p[0]=0; }
  void add(const char *format, ...) __attribute__((format(printf,2,3))) {
    if(overflow) return;
    va_list args; va_start(args,format);
    int n=vsnprintf(buffer+length,capacity-length,format,args); va_end(args);
    if(n<0 || size_t(n)>=capacity-length) { overflow=true; return; }
    length+=n;
  }
  void number(double v, unsigned digits=3) { if(isfinite(v)) add("%.*f",int(digits),v); else add("null"); }
  bool ok() const { return !overflow; }
  const char *data() const { return buffer; }
  size_t size() const { return length; }
};
