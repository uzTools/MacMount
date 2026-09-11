#!/usr/bin/env python3
"""Fetch, pin and check the sibling artifacts the installer carries.

A sibling is a separate program.  What crosses the line between the two
repositories is a released artifact and its digest -- never source, never
a build, never a version number that has to move in step.  This script is
that line, and it has three modes:

  --check    verify what is committed in vendor/ against vendor/SIBLINGS.
             The build runs this.  It needs no network and no account,
             which is what lets the installer be built from a clone.

  (default)  download each artifact from the pinned tag of its repository
             and refuse it if the digest disagrees.  Run on the
             maintainer's machine, never in CI.

  --update   the same, but write the digest that arrived into
             vendor/SIBLINGS.  This is how a pin MOVES, and it is a
             separate verb because moving a pin silently is the failure
             the digest exists to prevent: an installer that carries a
             different program from the one its manifest names.

`--from DIR` takes the bytes out of a local checkout's dist/ instead of a
release.  It exists because these repositories are private, so the
download does not work for anybody but their owner yet; it is the same
two checks afterwards, and it still refuses a digest that disagrees.

`--only FILE` does one row.  It is what makes --from usable now that
there is more than one sibling: each lives in its own checkout, so there
is no single directory the bytes can all come out of, and without this
the second sibling's row would fail looking for the first's file.  The
check at the end still covers everything in the manifest, so doing one
row cannot leave another quietly wrong.
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VENDOR = os.path.join(HERE, "vendor")
MANIFEST = os.path.join(VENDOR, "SIBLINGS")


def entries():
    """The manifest, as (file, repo, tag, sha256) tuples."""
    out = []
    with open(MANIFEST, "r") as f:
        for n, line in enumerate(f, 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            parts = line.split()
            if len(parts) != 4:
                sys.exit("%s:%d: want 4 columns, got %d" % (MANIFEST, n,
                                                            len(parts)))
            out.append(tuple(parts))
    if not out:
        sys.exit("%s names no artifacts" % MANIFEST)
    return out


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(65536), b""):
            h.update(block)
    return h.hexdigest()


def macbinary_ok(path):
    """The wrapper, checked here because the failure is silent later.

    A code resource copied out of the data fork installs, boots and does
    nothing -- CDFileAccess.bin has an EMPTY data fork and its whole
    program in the resource fork, and an artifact that arrived the other
    way round would produce an installer that copies nothing and says it
    worked.  Version 0 at offset 0 and 74, and a resource fork with
    something in it, is as much as this can ask without a parser.
    """
    with open(path, "rb") as f:
        head = f.read(128)
    if len(head) != 128:
        return "shorter than a MacBinary header"
    if head[0] != 0 or head[74] != 0:
        return "not MacBinary (version bytes are not zero)"
    n = head[1]
    if n < 1 or n > 63:
        return "MacBinary name length %d" % n
    rsrc = int.from_bytes(head[87:91], "big")
    if rsrc == 0:
        return "empty resource fork"
    size = os.path.getsize(path)
    data = int.from_bytes(head[83:87], "big")
    if 128 + data + rsrc > size:
        return "header claims more than the file holds"
    return None


def check(quiet=False):
    bad = 0
    for name, repo, tag, want in entries():
        path = os.path.join(VENDOR, name)
        if not os.path.exists(path):
            print("MISSING %s -- run `make fetch-siblings`" % name)
            bad += 1
            continue
        got = digest(path)
        if got != want:
            print("DIGEST  %s\n          manifest %s\n          file     %s"
                  % (name, want, got))
            bad += 1
            continue
        why = macbinary_ok(path)
        if why is not None:
            print("WRAPPER %s: %s" % (name, why))
            bad += 1
            continue
        if not quiet:
            print("ok      %s  %s %s" % (name, repo, tag))
    return bad


def fetch_one(name, repo, tag, into, from_dir):
    dst = os.path.join(into, name)
    if from_dir:
        src = os.path.join(from_dir, name)
        if not os.path.exists(src):
            src = os.path.join(from_dir, "dist", name)
        if not os.path.exists(src):
            sys.exit("%s: no %s under %s" % (name, name, from_dir))
        shutil.copyfile(src, dst)
        return "%s (local)" % src
    cmd = ["gh", "release", "download", tag, "--repo", repo,
           "--pattern", name, "--output", dst, "--clobber"]
    try:
        subprocess.run(cmd, check=True, stdout=subprocess.PIPE)
    except FileNotFoundError:
        sys.exit("gh is not installed; use --from to take the bytes out of "
                 "a local checkout")
    except subprocess.CalledProcessError as e:
        sys.exit("%s %s: gh exited %d.  A private repository needs an "
                 "account that can read it; --from takes the bytes out of "
                 "a local checkout instead." % (repo, tag, e.returncode))
    return "%s %s" % (repo, tag)


def fetch(update, from_dir, only):
    rows = entries()
    if only:
        rows = [r for r in rows if r[0] == only]
        if not rows:
            sys.exit("%s names no artifact called %s" % (MANIFEST, only))
    tmp = tempfile.mkdtemp(prefix="mm-siblings-")
    moved = []
    try:
        for name, repo, tag, want in rows:
            where = fetch_one(name, repo, tag, tmp, from_dir)
            path = os.path.join(tmp, name)
            why = macbinary_ok(path)
            if why is not None:
                sys.exit("%s from %s: %s" % (name, where, why))
            got = digest(path)
            if got != want and not update:
                sys.exit("%s from %s: digest %s, manifest says %s.\n"
                         "The pin has not moved, so this is either the "
                         "wrong bytes or a tag that was replaced.  "
                         "--update is how a pin moves, deliberately."
                         % (name, where, got, want))
            moved.append((name, got, where))
        for name, got, where in moved:
            shutil.copyfile(os.path.join(tmp, name),
                            os.path.join(VENDOR, name))
            print("%s  <- %s\n  %s" % (name, where, got))
        if update:
            rewrite({name: got for name, got, _ in moved})
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def rewrite(digests):
    """Put the new digests back, leaving every comment where it was."""
    out = []
    changed = 0
    with open(MANIFEST, "r") as f:
        for line in f:
            body = line.split("#", 1)[0].strip()
            parts = body.split()
            if len(parts) == 4 and parts[0] in digests:
                new = digests[parts[0]]
                if new != parts[3]:
                    changed += 1
                parts[3] = new
                out.append("%-18s%-24s%-9s%s\n" % tuple(parts))
            else:
                out.append(line)
    with open(MANIFEST, "w") as f:
        f.writelines(out)
    print("vendor/SIBLINGS: %d digest%s rewritten"
          % (changed, "" if changed == 1 else "s"))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check", action="store_true",
                    help="verify vendor/ against the manifest; no network")
    ap.add_argument("--update", action="store_true",
                    help="move the pin to whatever arrives")
    ap.add_argument("--from", dest="from_dir", metavar="DIR",
                    help="take the bytes out of a local checkout")
    ap.add_argument("--only", metavar="FILE",
                    help="just this one artifact; each sibling has a "
                         "checkout of its own, so --from does one at a time")
    ap.add_argument("-q", "--quiet", action="store_true")
    args = ap.parse_args()

    if args.check:
        if args.update or args.from_dir or args.only:
            sys.exit("--check does not fetch anything")
        sys.exit(1 if check(args.quiet) else 0)
    fetch(args.update, args.from_dir, args.only)
    sys.exit(1 if check(args.quiet) else 0)


if __name__ == "__main__":
    main()
