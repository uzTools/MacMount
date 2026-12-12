/*
 * mm_hsmod.c — the entry point of the host module (mm_hsmod.h), in the
 * shape of mac/mm_exmod.c.
 */
#include "mm_hsmod.h"

__attribute__((section(".text.modentry")))
void mm_hsmod_fill(MMHostModule *m)
{
    m->open = mm_mac_capture_open;
    m->runs = mm_mac_host_runs;
    m->find = mm_mac_find_file;
}
