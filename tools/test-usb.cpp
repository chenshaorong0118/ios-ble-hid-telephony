// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include "../firmware/ios_usb_hid_telephony/protocol.h"

struct Event { uint8_t id, data[8], n; unsigned hold; };
static Event events[8];
static int used;
static bool accept=true;
static bool capture(uint8_t id, const uint8_t *data, uint8_t n, unsigned hold) {
  assert(used<8 && n<=8);
  auto &e=events[used++];
  e.id=id; e.n=n; e.hold=hold; memcpy(e.data,data,n);
  return accept;
}
static void check(const char *text,int count) {
  used=0;
  char line[256]; strcpy(line,text);
  const char *result=command(line,capture);
  assert((!strcmp(result,"OK"))==(count>0) && used==count);
}
int main() {
  const char *ops[]={"hook","flash","hold","redial","drop","mute","t 6","t 7"};
  for(int i=0;i<8;i++){
    check(ops[i],1);
    assert(events[0].id==2 && events[0].n==1 && events[0].data[0]==(1<<i) && events[0].hold==60);
  }
  check("c 03ff",1); assert(events[0].id==1 && events[0].n==2 && events[0].data[1]==3 && events[0].data[0]==255);
  check("k home",1); assert(events[0].id==3 && events[0].n==8 && events[0].data[0]==8 && events[0].data[2]==11);
  check("k spot",1); check("k shot",1); check("k lock",1); check("k switch",1); check("k ctrlspc",1);
  check("hook now",0); check("c 400",0); check("t -1",0); check("t 8",0); check("c 0xz",0);
  char failure[]="mute";
  used=0; accept=false;
  assert(!strcmp(command(failure,capture),"ERR USB") && used==1);
  puts("telephony USB command tests OK");
}
