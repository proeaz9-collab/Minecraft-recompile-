#include "ppu.h"
#include <stdio.h>
#include <inttypes.h>
int main(void) {
  uint64_t result=0;
  int status=ppu_demo_run(1000000,&result);
  printf("status=%d r3=%" PRIu64 "\n",status,result);
  return status;
}
