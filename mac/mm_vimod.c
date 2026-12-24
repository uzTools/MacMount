/*
 * mm_vimod.c — the entry point of the volume-image module
 * (mac/mm_volimg.h), in the shape of mac/mm_exmod.c.
 */
#include "mm_volimg.h"

__attribute__((section(".text.modentry")))
void mm_vimod_fill(MMVolImgModule *m)
{
    m->run = mm_volimg_run;
}
