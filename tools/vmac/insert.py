#!/usr/bin/env python3
"""insert.py — put a disk image into a running Mini vMac.

Taken from the PhotoCD Viewer sibling, which wrote it, and copied here
rather than imported across repositories: a harness that reaches into
another checkout by path breaks the moment either moves, and this file
has no dependencies of its own to keep in step.

Mini vMac mounts an image dropped onto its window, and that is the only
way in once it is running: the command line is read at startup and the
Control Mode has no open command on X11.  So this is an X drag-and-drop
SOURCE, spoken by hand, because there is no drag tool on this machine and
xdotool cannot send a client message.

    from insert import drop_file
    drop_file(dpy.env(), dpy.window(), "disc.hfv")

What it is FOR is the question no boot-time disk can ask: what the
program does when a disc arrives while it is already running.

The protocol is XDND version 5 (freedesktop), source half only:

    XdndEnter    here is a drag, and these are the types it offers
    XdndPosition it is over this point, is that somewhere you take it?
    XdndStatus   (from the target) yes, and this is the region
    XdndDrop     it has been let go
    SelectionRequest/SelectionNotify — the target asks for the bytes
    XdndFinished (from the target) done

The bytes are a `text/uri-list`, which is one `file://` URI per line.
"""
import ctypes
import ctypes.util
import os
import time

X11 = ctypes.CDLL(ctypes.util.find_library("X11"))

Atom = ctypes.c_ulong
Window = ctypes.c_ulong
Time = ctypes.c_ulong

ClientMessage = 33
SelectionRequest = 30
PropModeReplace = 0
AnyPropertyType = 0


class XClientMessageEvent(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong),
                ("send_event", ctypes.c_int), ("display", ctypes.c_void_p),
                ("window", Window), ("message_type", Atom),
                ("format", ctypes.c_int), ("data", ctypes.c_long * 5)]


class XSelectionRequestEvent(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong),
                ("send_event", ctypes.c_int), ("display", ctypes.c_void_p),
                ("owner", Window), ("requestor", Window),
                ("selection", Atom), ("target", Atom), ("property", Atom),
                ("time", Time)]


class XSelectionEvent(ctypes.Structure):
    _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong),
                ("send_event", ctypes.c_int), ("display", ctypes.c_void_p),
                ("requestor", Window), ("selection", Atom),
                ("target", Atom), ("property", Atom), ("time", Time)]


class XEvent(ctypes.Union):
    _fields_ = [("type", ctypes.c_int), ("client", XClientMessageEvent),
                ("selreq", XSelectionRequestEvent), ("sel", XSelectionEvent),
                ("pad", ctypes.c_long * 24)]


def _setup(lib):
    lib.XOpenDisplay.restype = ctypes.c_void_p
    lib.XOpenDisplay.argtypes = [ctypes.c_char_p]
    lib.XInternAtom.restype = Atom
    lib.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    lib.XDefaultRootWindow.restype = Window
    lib.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
    lib.XCreateSimpleWindow.restype = Window
    lib.XCreateSimpleWindow.argtypes = [ctypes.c_void_p, Window] + \
        [ctypes.c_int] * 4 + [ctypes.c_uint] * 3
    lib.XSendEvent.argtypes = [ctypes.c_void_p, Window, ctypes.c_int,
                               ctypes.c_long, ctypes.POINTER(XEvent)]
    lib.XChangeProperty.argtypes = [ctypes.c_void_p, Window, Atom, Atom,
                                    ctypes.c_int, ctypes.c_int,
                                    ctypes.c_char_p, ctypes.c_int]
    lib.XNextEvent.argtypes = [ctypes.c_void_p, ctypes.POINTER(XEvent)]
    lib.XPending.argtypes = [ctypes.c_void_p]


_setup(X11)


def drop_file(env, window, path, where=(100, 100), seconds=8.0):
    """Drop `path` onto X window `window`.  True if the target took it."""
    dpy = X11.XOpenDisplay(env["DISPLAY"].encode())
    if not dpy:
        raise RuntimeError("insert: cannot open %s" % env["DISPLAY"])
    target = int(window)

    def atom(name):
        return X11.XInternAtom(dpy, name.encode(), False)

    a_enter, a_pos = atom("XdndEnter"), atom("XdndPosition")
    a_status, a_drop = atom("XdndStatus"), atom("XdndDrop")
    a_finished, a_sel = atom("XdndFinished"), atom("XdndSelection")
    a_copy, a_uri = atom("XdndActionCopy"), atom("text/uri-list")

    root = X11.XDefaultRootWindow(dpy)
    src = X11.XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0)
    X11.XSetSelectionOwner(dpy, a_sel, src, 0)
    X11.XFlush(dpy)

    uri = ("file://" + os.path.abspath(path) + "\r\n").encode()

    def send(msg, l0=0, l1=0, l2=0, l3=0, l4=0):
        ev = XEvent()
        ev.client.type = ClientMessage
        ev.client.window = target
        ev.client.message_type = msg
        ev.client.format = 32
        ev.client.data[0] = l0 or src
        ev.client.data[1] = l1
        ev.client.data[2] = l2
        ev.client.data[3] = l3
        ev.client.data[4] = l4
        X11.XSendEvent(dpy, target, False, 0, ctypes.byref(ev))
        X11.XFlush(dpy)

    # Version 5 in the top byte; bit 0 of data[1] clear means "three types
    # or fewer, and they are in data[2..4]".
    send(a_enter, l1=5 << 24, l2=a_uri)
    send(a_pos, l2=(where[0] << 16) | where[1], l3=0, l4=a_copy)

    took = False
    dropped = False
    deadline = time.time() + seconds
    ev = XEvent()
    while time.time() < deadline:
        if not X11.XPending(dpy):
            time.sleep(0.05)
            continue
        X11.XNextEvent(dpy, ctypes.byref(ev))
        if ev.type == ClientMessage and ev.client.message_type == a_status:
            if not dropped:
                send(a_drop, l2=0)
                dropped = True
        elif ev.type == SelectionRequest:
            r = ev.selreq
            prop = r.property
            X11.XChangeProperty(dpy, r.requestor, prop, r.target, 8,
                                PropModeReplace, uri, len(uri))
            note = XEvent()
            note.sel.type = 31                      # SelectionNotify
            note.sel.requestor = r.requestor
            note.sel.selection = r.selection
            note.sel.target = r.target
            note.sel.property = prop
            note.sel.time = r.time
            X11.XSendEvent(dpy, r.requestor, False, 0, ctypes.byref(note))
            X11.XFlush(dpy)
            took = True
        elif ev.type == ClientMessage and ev.client.message_type == a_finished:
            break

    X11.XDestroyWindow(dpy, src)
    X11.XCloseDisplay(dpy)
    return took
