/*
 * mm_flmod.c — the entry point of the floppy module (mac/mm_floppy.h), in
 * the shape of mac/mm_exmod.c.
 */
#include "mm_floppy.h"

__attribute__((section(".text.modentry")))
void mm_flmod_fill(MMFloppyModule *m)
{
    m->run = mm_floppy_run;
}
