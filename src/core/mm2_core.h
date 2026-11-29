#ifndef MM2_CORE_H
#define MM2_CORE_H

#include "mm2_types.h"

typedef struct MM2Core {
    uint32_t frame_count;
    bool initialized;
} MM2Core;

void mm2_core_init(MM2Core *core);
void mm2_core_step_frame(MM2Core *core);

#endif
