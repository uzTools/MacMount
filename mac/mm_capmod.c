/*
 * mm_capmod.c — the entry point of the capture module (mm_capmod.h).
 *
 * mac/mm_exmod.c's shape: in a section of its own so that mac/module.ld
 * puts it at offset 0, and every address it hands out computed from the
 * program counter, so the table is right for as long as the panel keeps
 * the resource locked where it was loaded.
 */
#include "mm_capmod.h"

__attribute__((section(".text.modentry")))
void mm_capmod_fill(MMCaptureModule *m)
{
    m->sheet      = mm_mac_capture_sheet;
    m->target     = mm_mac_sheet_target;
    m->finish     = mm_mac_capture_finish;
    m->peekDetect = mm_mac_peek_detect;
    m->mount      = mm_mac_mount;
    m->mountDemand = mm_mac_mount_demand;
}
