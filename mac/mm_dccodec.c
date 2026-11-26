/*
 * mm_dccodec.c — the entry of one codec's 'MMdc' (mac/mm_dcmod.h).
 *
 * Compiled once per codec with MM_DC_CODEC its bit (MM_DEMAND_ADC and the
 * rest), which is also the resource ID: the function at offset 0 of the
 * resource is that codec as the cache calls it, so the panel stores the
 * copy's address in the cache's table and nothing else is needed.  The
 * codec and the helpers under it come out of the core by --gc-sections;
 * nothing here or there calls back into the cache's code.
 */
#include "macmount.h"

#if MM_DC_CODEC == 1
#define DC_CODEC mm_demand_adc
#elif MM_DC_CODEC == 2
#define DC_CODEC mm_demand_deflate
#elif MM_DC_CODEC == 4
#define DC_CODEC mm_demand_dart_fast
#elif MM_DC_CODEC == 8
#define DC_CODEC mm_demand_dart_best
#elif MM_DC_CODEC == 16
#define DC_CODEC mm_demand_track
#else
#error "MM_DC_CODEC is one of 1, 2, 4, 8, 16"
#endif

MMStatus mm_dccodec_entry(MMDemand *d, const MMChunk *c, uint8_t *slot);

__attribute__((section(".text.modentry")))
MMStatus mm_dccodec_entry(MMDemand *d, const MMChunk *c, uint8_t *slot)
{
    return DC_CODEC(d, c, slot);
}
