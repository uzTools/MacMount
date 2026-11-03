/*
 * mm_exmod.c — the entry point of the expansion module (mm_exmod.h).
 *
 * In a section of its own so that mac/module.ld can put it at offset 0 of
 * the code resource, which is where the panel jumps.  Every address it
 * hands out is computed from the program counter (-mpcrel), so the table
 * is right wherever the Resource Manager loaded the module — and right
 * only for as long as it stays there, which is why the panel keeps the
 * resource locked between filling the table and releasing it.
 */
#include "mm_exmod.h"

__attribute__((section(".text.modentry")))
void mm_exmod_fill(MMExpandModule *m)
{
    m->expandCreate = mm_mac_expand_create;
    m->expandEnd    = mm_mac_expand_end;
    m->dartBegin    = mm_dart_expand_begin;
    m->dartStep     = mm_dart_expand_step;
    m->dartDone     = mm_dart_expand_done;
    m->readerWindow = mm_reader_window;
    m->imageBegin   = mm_image_expand_begin;
    m->imageRewind  = mm_image_expand_rewind;
    m->imageStep    = mm_image_expand_step;
    m->imageSeek    = mm_image_expand_seek;
    m->imageDone    = mm_image_expand_done;
    m->reader       = mm_mac_reader;
    m->imageScan    = mm_mac_image_scan;
    m->dartParse    = mm_dart_parse;
    m->offerPrepare = mm_offer_prepare;
    m->offerFill    = mm_offer_fill;
    m->offerRun     = mm_offer_run;
    m->offerDemand  = mm_offer_demand;
    m->offerDemandBytes = mm_offer_demand_bytes;
}
