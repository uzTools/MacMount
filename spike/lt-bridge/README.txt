Mini vMac's LocalTalk (-lt) exists only for OS X (BPF, LocalTalk-over-Ethernet 809B).
Linux build: setup_t -t lx64 ... then in cfg/CNFGGLOB.h set EmLocalTalk 1, add LTUDP.h
to src/, apply OSGLUXWN.diff (patch -p1). Run with LT_PORT=<own> LT_PEER=<bridge>.
ltbridge.py then joins that LLAP-over-UDP to EtherTalk over udptunnel (reuse.c shim,
XPP_MACID/XPP_PEERS).  Built, never run (see OPEN_ITEMS 2.37).
