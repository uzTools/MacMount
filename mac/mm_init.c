/*
 * mm_init.c — 'INIT' (0): open .MacMount at startup (decision 57).
 *
 * The startup loader runs this out of the panel's file.  `sysz` only makes
 * sure the room is free when the loader reaches the file; whatever loads
 * later may use it, so what is not taken now cannot be counted on
 * (MACOS-NOTES.md, "How big the System 6 system heap is").
 *
 * It mounts nothing and remembers nothing.  A driver that does not open is
 * not reported: startup goes on, and the panel tries again when an image
 * is loaded, and says why if that fails.
 *
 * The loader keeps every register for us and calls offset 0 (module.ld).
 * There is no A5 world and QuickDraw is not set up: nothing here may draw.
 */
#include "mm_mac.h"

__attribute__((section(".text.modentry")))
void mm_init_main(void)
{
    short ref;

    if (mm_mac_installed_driver() == 0)
        (void)mm_mac_install_driver(&ref);
}
