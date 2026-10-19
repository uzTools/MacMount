# What is missing from the drag library

What is open, and nothing that is closed: an item that is done is deleted
from here, not marked. What was built and taken back out is
`dragdrop/PARKED.md`; what each platform fact cost is `dragdrop/NOTES.md`.

---

## With the panel open, the Finder cannot drag a file anywhere

On a machine with no Drag Manager, the sender takes every press on a
file that moves more than three pixels, because it cannot know where a
drag will end until the button comes up. It then puts the pointer back
where the press was, so the Finder sees a drag of no distance. So while
the panel is open, a file dragged to another folder, to the desktop or
to the Trash stays where it was, and nothing says why. Measured on System
6.0.8 by `panel.py --finder-drag` and `--delete-image` (MacMount's
`VERIFIED.md`, the mark and a Finder drag). System 4.1 has not been run.

**Handing the gesture back afterwards does not work.** Leaving the
pointer where the drop was, for any drop not on the panel, changes
nothing on 6.0.8: its Finder treats a press handed to it with the button
already up as a click on the icon and moves nothing
(`dragdrop/NOTES.md`). On 4.1 the same press moves the file onto the
desktop wherever the pointer is, which for a drop on the Trash or a
folder is the wrong place.

**What would fix it is the other way round, and none of it is
measured.** Let the Finder drag as it does without us, and recognise a
drop on the panel from what the Finder does at the end of its own drag
rather than by taking the mouse at the start. That needs to know what a
Finder of 4.1 and 6.0.8 calls when a drag ends over a window it does
not own, and how to stop it then moving the file to the desktop.
