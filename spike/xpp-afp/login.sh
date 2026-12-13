#!/bin/sh
# login.sh RUNDIR -- drive Chooser to log in to the share.  The password is
# read from $MM_AFP_PWFILE by the harness's `typepw`, never from here.
R=$1
c() { echo "$*" >> "$R/cmd"; sleep "${W:-2}"; }
NASIP=$(cat "$R/../nasip")
sleep 50
c click 469 275            # "not shut down properly"
W=15 c click 200 400       # Finder to front
c click 20 9               # Apple menu
c click 72 122             # Chooser
W=5 c click 229 140        # AppleShare
c click 484 331            # Server IP Address...
c type "$NASIP"
W=14 c key Return
c type "$NASUSER"
c key Tab
c typepw
c shot login-filled-DELETE
W=18 c click 541 340       # Connect
c click 220 111            # the volume "Mac"
W=12 c click 462 265       # OK
c shot logged-in
