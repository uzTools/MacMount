/*
 * mm_txmod.c — the entry point of the text module (mm_txmod.h), in the
 * shape of mac/mm_exmod.c.
 */
#include "mm_txmod.h"
#include "mm_mac.h"

__attribute__((section(".text.modentry")))
void mm_txmod_fill(MMTextModule *m)
{
    m->status     = mm_status_text;
    m->wrapper    = mm_wrapper_text;
    m->format     = mm_format_text;
    m->formatHint = mm_format_hint_text;
    m->mountWhat  = mm_mount_what_text;
    m->mountNeed  = mm_mount_need_text;
    m->container  = mm_container_text;
    m->filesystem = mm_filesystem_text;
    m->cueState   = mm_cue_state_text;
    m->tracks     = mm_tracks_text;
    m->size       = mm_size_text;
    m->mediaKind  = mm_media_kind;
    m->logRead    = mm_mac_log_read;
    m->logTail    = mm_log_tail;
}
