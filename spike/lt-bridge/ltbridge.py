#!/usr/bin/env python3
"""ltbridge.py -- LLAP-over-UDP (Mini vMac, patched) <-> EtherTalk over
udptunnel (Basilisk II).  No routing: the Plus sees the server's nodes as
nodes of its own LocalTalk cable, net numbers kept as the server's.

  ltbridge.py LTPORT MMPORT SERVER_ID [BRIDGE_ID]   (peers: 127.0.1.N:6066)
Env LTB_LOG=file logs one line per packet.
"""
import os, socket, struct, sys, select, time

LTPORT, MMPORT, SRV = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
ME = int(sys.argv[4]) if len(sys.argv) > 4 else 9
MAC = bytes([0x42, 0x32, 0x7f, 0, 1, ME])
BCAST = bytes.fromhex("090007ffffff")
SNAP_DDP, SNAP_AARP = bytes.fromhex("aaaa030800079b"), bytes.fromhex("aaaa030000 0080f3".replace(" ", ""))
LOG = open(os.environ["LTB_LOG"], "a", buffering=1) if os.environ.get("LTB_LOG") else None
t0 = time.time()

def log(*a):
    if LOG: LOG.write("%8.3f %s\n" % (time.time() - t0, " ".join(str(x) for x in a)))

lt = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
lt.bind(("127.0.0.1", LTPORT))
eth = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
eth.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
eth.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
eth.bind(("127.0.1.%d" % ME, 6066))
mm = ("127.0.0.1", MMPORT)
lt_nodes = set()          # nodes seen on the LocalTalk side
srv_mac = {}              # ether node -> MAC
srv_net = [0]

def send_eth(dst_mac, payload_snap):
    body = payload_snap
    f = dst_mac + MAC + struct.pack(">H", len(body)) + body
    f += b"\0" * max(0, 60 - len(f))
    eth.sendto(f, ("127.0.1.%d" % SRV, 6066))

def from_lt(p):
    if len(p) < 3 or p[2] >= 0x80: return
    dst, src, typ = p[0], p[1], p[2]
    lt_nodes.add(src)
    if typ == 1:                                   # short DDP
        n = ((p[3] & 3) << 8) | p[4]; dsock, ssock, dt = p[5], p[6], p[7]
        data = p[8:3 + n]
        dnet = snet = 0
    elif typ == 2:
        n = ((p[3] & 3) << 8) | p[4]
        dnet, snet = struct.unpack(">HH", p[7:11]); dsock, ssock, dt = p[13], p[14], p[15]
        data = p[16:3 + n]
        if p[11] != dst and dst != 0xFF: pass
    else: return
    ln = 13 + len(data)
    ddp = struct.pack(">HHHHBBBBB", ln, 0, dnet, snet, dst, src, dsock, ssock, dt) + data
    log("LT>E", "t%d" % typ, "%d.%d.%d -> %d.%d.%d" % (snet, src, ssock, dnet, dst, dsock), "dt", dt, "len", len(data))
    mac = BCAST if dst == 0xFF else srv_mac.get(dst, bytes([0x42, 0x32, 0x7f, 0, 1, SRV]))
    send_eth(mac, SNAP_DDP + ddp)

def aarp(smac, b):
    fn = struct.unpack(">H", b[6:8])[0]
    shw, sp, dhw, dp = b[8:14], b[14:18], b[18:24], b[24:28]
    snode = sp[3]
    if fn in (1, 2, 3): srv_mac.setdefault(snode, smac); srv_net[0] = (sp[1] << 8) | sp[2] or srv_net[0]
    log("AARP", fn, "from", snode, "net", (sp[1] << 8) | sp[2], "target node", dp[3])
    if fn == 1 and dp[3] in lt_nodes:
        r = struct.pack(">HHBBH", 1, 0x809B, 6, 4, 2) + MAC + dp + shw + sp
        send_eth(smac, SNAP_AARP + r)

def from_eth(f):
    if len(f) < 14 + 8: return
    smac = f[6:12]
    if f[14:21] == SNAP_AARP: aarp(smac, f[21:]); return
    if f[14:21] != SNAP_DDP: return
    d = f[21:]
    n = ((d[0] & 3) << 8) | d[1]
    dnet, snet = struct.unpack(">HH", d[4:8]); dn, sn, ds, ss, dt = d[8], d[9], d[10], d[11], d[12]
    data = d[13:n]
    srv_mac.setdefault(sn, smac)
    if dn != 0xFF and dn not in lt_nodes:
        log("E>x drop", "%d.%d -> %d.%d" % (snet, sn, dnet, dn)); return
    log("E>LT", "%d.%d.%d -> %d.%d.%d" % (snet, sn, ss, dnet, dn, ds), "dt", dt, "len", len(data))
    ln = 13 + len(data)
    hdr = struct.pack(">HHHHBBBBB", ln, 0, dnet, snet, dn, sn, ds, ss, dt)
    lt.sendto(bytes([dn, sn, 2]) + hdr + data, mm)

while True:
    r, _, _ = select.select([lt, eth], [], [])
    for s in r:
        p = s.recv(4096)
        (from_lt if s is lt else from_eth)(p)
