/*
 * mm_mntmod.c — the entry point of the mount module (mm_mntmod.h), in the
 * shape of mac/mm_exmod.c.
 */
#include "mm_mntmod.h"

__attribute__((section(".text.modentry")))
void mm_mntmod_fill(MMMountModule *m)
{
    m->sheet       = mm_mac_capture_sheet;
    m->target      = mm_mac_sheet_target;
    m->compose     = mm_mac_capture_compose;
    m->mount       = mm_mac_mount;
    m->mountDemand = mm_mac_mount_demand;
    m->holding     = mm_mac_volume_holding;
    m->rejoin      = mm_mac_mount_rejoin;
}
