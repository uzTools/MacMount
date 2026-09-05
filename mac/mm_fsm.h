/*
 * mm_fsm.h — an MFS file system for Apple's File System Manager.
 *
 * What lets a Macintosh that has forgotten MFS mount one anyway.  Mac OS
 * 8 took MFS out of the File Manager; the File System Manager is Apple's
 * documented way to put a file system back, and OPEN_ITEMS.md 2.9 has
 * the measurements that say it will ask us: a descriptor installed and
 * ENABLED from an ordinary application is dispatched _MountVol for our
 * synthetic drive queue entry on 8.1 and on 9.2.2.
 *
 * Everything here takes its memory from the globals pointer FSM hands
 * back on every call and from the VCB extension FSM allocates for each
 * volume.  No C globals, no allocation once installed: the same rules as
 * the driver, because this code is meant to be hosted by the driver one
 * day (decision 41's argument) and is hosted by MMProbe today.
 *
 * Read-only, and one directory, because that is what MFS is.
 */

#ifndef MM_FSM_H
#define MM_FSM_H

#include <Types.h>

#include "macmount.h"

/* 'MM'.  Unregistered with Apple, which the FSM guide asks for in the
   $0100-$7FFF range; nothing on a machine this runs on has ever claimed
   it, and a duplicate says so with fsmDuplicateFSIDErr. */
#define MM_FSM_FSID          0x4D4D

/* The stack FSM switches to when it dispatches to us. */
#define MM_FSM_STACK_BYTES   16384L

/* How many runs a fork may be in before a read of it is refused. */
#define MM_FSM_EXTENTS       32

/* The last few calls dispatched, and what each answered, for the host
   to show when something goes wrong inside the File Manager. */
#define MM_FSM_TRACE         12

typedef struct MMFsmGlobals MMFsmGlobals;

/* How big a globals block to allocate -- in the system heap, which the
   FSM guide requires -- and how to initialise it. */
uint32_t mm_fsm_globals_bytes(void);
void     mm_fsm_init(MMFsmGlobals *g);

/* The two procs a File System Descriptor points at.  Both pascal,
   because FSM calls them so. */
pascal OSErr mm_fsm_comm(short message, void *paramBlock, void *globals);
pascal OSErr mm_fsm_hfsci(void *theVCB, short selectCode, void *paramBlock,
                          void *globals, short fsid);

/* Diagnostics: how many calls were dispatched, and the trace. */
long  mm_fsm_calls(const MMFsmGlobals *g);
short mm_fsm_mounted(const MMFsmGlobals *g);
/* index 0 is the oldest kept; returns 0 past the end. */
int   mm_fsm_trace(const MMFsmGlobals *g, int index, short *sel, short *err);

#endif /* MM_FSM_H */
