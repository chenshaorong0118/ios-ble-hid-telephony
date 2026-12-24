// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

using Emit = bool (*)(uint8_t, const uint8_t *, uint8_t, unsigned);

static bool number(const char *s, int low, int high, int &out, int base = 10) {
  if (!s || !*s) return false;
  char *end;
  long v = strtol(s, &end, base);
  if (*end || v < low || v > high) return false;
  out = (int)v;
  return true;
}

static const char *command(char *s, Emit emit) {
  const char *names[]={"hook","flash","hold","redial","drop","mute"};
  struct Shortcut { const char *name; uint8_t mods, key; };
  const Shortcut shortcuts[]={
    {"k home",8,0x0b},{"k spot",8,0x2c},{"k shot",10,0x20},
    {"k lock",9,0x14},{"k switch",8,0x2b},{"k ctrlspc",1,0x2c}
  };
  uint8_t data[8]={};
  int v;
  if (!strncmp(s,"c ",2) && number(s+2,0,0x3ff,v,16)) {
    data[0]=uint8_t(v); data[1]=uint8_t(v>>8);
    return emit(1,data,2,50) ? "OK" : "ERR USB";
  }
  for (auto k:shortcuts) {
    if (!strcmp(s,k.name)) {
      data[0]=k.mods; data[2]=k.key;
      return emit(3,data,8,50) ? "OK" : "ERR USB";
    }
  }
  int bit=-1;
  for (int i=0;i<6;i++) if (!strcmp(s,names[i])) bit=i;
  if (!strncmp(s,"t ",2) && number(s+2,0,7,v)) bit=v;
  if (bit<0) return "ERR command";
  data[0]=1u<<bit;
  return emit(2,data,1,60) ? "OK" : "ERR USB";
}
