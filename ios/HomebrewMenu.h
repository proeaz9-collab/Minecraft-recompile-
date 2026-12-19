#ifndef HB_HOMEBREW_MENU_H
#define HB_HOMEBREW_MENU_H
#include "HostSurface.h"
typedef struct { uint8_t selected, last_press; bool has_press, passed; } HBMenu;
enum { HB_MENU_TOP=16 };
void hb_menu_update(HBMenu *m, unsigned row, bool activated, bool passed);
bool hb_menu_frame(const HBMenu *m,uint32_t argb,uint8_t *bgra,size_t bytes);
#endif
