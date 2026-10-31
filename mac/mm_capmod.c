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
    m->capture    = mm_mac_capture;
    m->reader     = mm_mac_reader;
    m->imageScan  = mm_mac_image_scan;
    m->imageProbe = mm_mac_image_probe;
    m->dartParse  = mm_dart_parse;
    m->mount      = mm_mac_mount;
    m->mountRam   = mm_mac_mount_ram;
}
