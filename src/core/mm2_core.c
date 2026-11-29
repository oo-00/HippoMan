#include "core/mm2_core.h"

void mm2_core_init(MM2Core *core) {
    core->frame_count = 0;
    core->initialized = true;
}

void mm2_core_step_frame(MM2Core *core) {
    if (!core->initialized) {
        return;
    }
    core->frame_count++;
}
