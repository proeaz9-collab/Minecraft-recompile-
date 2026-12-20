#ifndef HB_GUEST_SAVE_H
#define HB_GUEST_SAVE_H
#include "rofs.h"

typedef struct HBSaveDirectory HBSaveDirectory;
/* Caller chooses an existing app-private directory, never a guest path.
 * One instance owns the slot for the lifetime of the host. */
HBSaveDirectory *hb_save_open(CellFs *fs,const char *directory);
void hb_save_close(HBSaveDirectory *save);
#endif
