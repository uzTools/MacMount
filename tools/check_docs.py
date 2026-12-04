#!/usr/bin/env python3
"""check_docs.py — stop the documentation from rotting.

The Markdown files exist so a session that starts cold does not have to
rediscover what the last one learned. That only works if they are true, and
the way they stop being true is quiet: a file gets renamed, a symbol gets
deleted along with the diagnostic that needed it, and the note that points
at it goes on looking authoritative.

So this checks the claims that can be checked mechanically:

  1. every repository path named in a Markdown file exists
  2. every `make` target named exists in the Makefile
  3. every C identifier named in backticks that looks like one of ours
     (mm_*, kMM*, MM_*) is defined somewhere in the tree
  4. the documents a new session is told to read are all present
  5. every Markdown file is named by CLAUDE.md, so a new document cannot
     be added and then go unmentioned to the session that needs it — or,
     for a library's own documents, by that library's README, which
     CLAUDE.md names
  6. every section CLAUDE.md routes to actually exists, under that
     heading, in the file it names — a routing file that points at a
     renamed section sends a session to nothing and costs more than
     having no router at all

It cannot check that the prose is right. It can check that nothing it
points at has been deleted, which is the failure that actually happens.
"""

import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Files CLAUDE.md sends a new session to. If one of these disappears, a
# cold start has nothing to orient on.
REQUIRED = ["README.md", "CLAUDE.md", "DECISIONS.md", "PROGRESS.md", "OPEN_ITEMS.md",
            "VERIFIED.md", "MACOS-NOTES.md"]

# CLAUDE.md is what a cold session reads first, so every other document has
# to be reachable from it.  A document nobody is told about is a document
# nobody reads, which is the same as not having written it.
INDEX = "CLAUDE.md"

# A path-shaped thing inside backticks.
PATH_RE = re.compile(r"`([A-Za-z0-9_./-]+/[A-Za-z0-9_./-]+)`")
# `make foo`
MAKE_RE = re.compile(r"`make ([a-z0-9_]+)`")
# Our own identifiers.
IDENT_RE = re.compile(r"`(mm_[a-z0-9_]+|kMM[A-Za-z0-9_]+|MM_[A-Z0-9_]+)`")

# The routing file, and how it names a section of another document:
#     `VERIFIED.md` § `Tiers`
# The heading it points at may carry backticks of its own, so both sides
# are compared with backticks stripped.
ROUTER = "CLAUDE.md"
ROUTE_RE = re.compile(r"`([A-Za-z0-9_./-]+\.md)` § `([^`]+)`")
# A milestone named in the routing table, e.g. M21.
MILESTONE_RE = re.compile(r"\bM([0-9]+)\b")

# Named in the documents but deliberately not in the tree: directories
# that only exist after a build, the emulator artefacts setup.sh and
# mkdisk.py produce, and the real samples get_real_samples.py fetches by
# SHA-256.  All of them are things a document may name and a clean
# checkout has not got.
# ---- what left with the installer, and why three documents may name it ----
#
# Installing is a separate program now (CLAUDE.md decision 43), and these
# paths and symbols went with it.  PROGRESS.md, VERIFIED.md and
# ARCHAEOLOGY.md are allowed to name them, and nothing else is.
#
# The reason is what those three documents ARE.  PROGRESS.md records what
# each milestone delivered, VERIFIED.md what was run and when, and
# ARCHAEOLOGY.md the approach that was abandoned.  All three are records
# of the past, and the past had these files in it -- editing them to hide
# a file that existed at the time would not make them truer, it would
# make them wrong about something that actually happened.
#
# README.md, CLAUDE.md, DECISIONS.md, OPEN_ITEMS.md and MACOS-NOTES.md
# describe the program as it IS, so a reference to one of these in any of
# them is still a failure and is still reported.
HISTORICAL = ("PROGRESS.md", "VERIFIED.md", "ARCHAEOLOGY.md")

MOVED_OUT_PATHS = (
    "mac/mm_installer.c", "mac/mm_installer.r",
    "mac/mm_install.c", "mac/mm_install.h",
    "src/mm_resfork.c", "tests/unit_resfork.c",
    "tools/fetch_siblings.py", "tools/vmac/installer.py",
    "vendor/", "vendor/SIBLINGS",
    "vendor/CDFileAccess.bin", "vendor/MFSFileAccess.bin",
)

MOVED_OUT_IDENT = re.compile(r"^(mm_install|mm_pkg_|mm_resfork_|mm_displaced"
                             r"|MMInstall|MMPkg|kMMPkg|MMResFork|MM_RESFORK"
                             r"|MM_DISPLACED)")


def moved_out(doc, name):
    """True for a thing that went to the installer's repository, named in
    a document whose whole job is to record the past."""
    if doc not in HISTORICAL:
        return False
    return name in MOVED_OUT_PATHS or bool(MOVED_OUT_IDENT.match(name))


NOT_TRACKED = ("build/", "build-mac/", "vmac/", "qemu/", "bii/",
               "fixtures/real/",
               # Somebody else's repository, named with its own prefix so
               # that it reads as theirs: multiversal has carried the Drag
               # Manager definitions since 2026-09-26, and a document that
               # says where they live is not naming a file of ours.
               "multiversal/")


# Directories that hold a library with documents of its own.  None now:
# FinderDrop (finderdrop/) is a git submodule, and its documents are its
# own repository's to keep true.  Paths into it are still checked here.
LIBRARIES = []
# Submodules whose headings CLAUDE.md may route to.
SUBMODULES = ["finderdrop"]


def markdown_files():
    for name in sorted(os.listdir(REPO)):
        if name.endswith(".md"):
            yield name
    for lib in LIBRARIES:
        for name in sorted(os.listdir(os.path.join(REPO, lib))):
            if name.endswith(".md"):
                yield lib + "/" + name


def index_for(doc):
    """The document that has to name `doc`, and the spelling it uses."""
    lib, _, name = doc.rpartition("/")
    if lib and name != "README.md":
        return lib + "/README.md", doc
    return INDEX, doc


def tree_text():
    """Every tracked non-binary source file, concatenated."""
    out = subprocess.run(["git", "-C", REPO, "ls-files"],
                         capture_output=True, text=True).stdout.split()
    text = []
    for f in out:
        if not f.endswith((".c", ".h", ".S", ".r", ".py", ".sh", ".txt")) \
           and os.path.basename(f) not in ("Makefile", "CMakeLists.txt"):
            continue
        try:
            with open(os.path.join(REPO, f), encoding="utf-8",
                      errors="surrogateescape") as fh:
                text.append(fh.read())
        except OSError:
            pass
    return "\n".join(text)


def main():
    problems = []

    for name in REQUIRED:
        if not os.path.exists(os.path.join(REPO, name)):
            problems.append("%s is missing; CLAUDE.md sends a new session "
                            "to it" % name)

    makefile = open(os.path.join(REPO, "Makefile"), encoding="utf-8").read()
    targets = set(re.findall(r"^([a-z0-9_]+):", makefile, re.M))
    targets |= set(re.findall(r"^\.PHONY:(.*)$", makefile, re.M)[0].split()) \
        if ".PHONY:" in makefile else set()

    sources = tree_text()

    for doc in markdown_files():
        body = open(os.path.join(REPO, doc), encoding="utf-8").read()

        for path in sorted(set(PATH_RE.findall(body))):
            if path.startswith(NOT_TRACKED) or "://" in path:
                continue
            if moved_out(doc, path):
                continue
            # A directory reference like `src/` arrives without its slash.
            if os.path.exists(os.path.join(REPO, path)):
                continue
            problems.append("%s names %s, which does not exist" % (doc, path))

        for target in sorted(set(MAKE_RE.findall(body))):
            if target not in targets:
                problems.append("%s names `make %s`, which the Makefile "
                                "does not define" % (doc, target))

        for ident in sorted(set(IDENT_RE.findall(body))):
            if ident in sources or moved_out(doc, ident):
                continue
            problems.append("%s names %s, which is defined nowhere in "
                            "the tree" % (doc, ident))

    # 6. The routing file's section references have to resolve.
    router_path = os.path.join(REPO, ROUTER)
    if os.path.exists(router_path):
        router = open(router_path, encoding="utf-8").read()
        headings = {}
        routable = list(markdown_files())
        for lib in SUBMODULES:
            routable += [lib + "/" + n for n in sorted(
                os.listdir(os.path.join(REPO, lib))) if n.endswith(".md")]
        for doc in routable:
            body = open(os.path.join(REPO, doc), encoding="utf-8").read()
            headings[doc] = set(
                h.replace("`", "").replace("*", "").strip()
                for h in re.findall(r"^#+ (.+)$", body, re.M))
        for doc, section in ROUTE_RE.findall(router):
            want = section.replace("`", "").replace("*", "").strip()
            if doc not in headings:
                problems.append("%s routes to %s, which does not exist"
                                % (ROUTER, doc))
            elif not any(h == want or h.startswith(want)
                         for h in headings[doc]):
                problems.append("%s routes to \"%s\" in %s, which has no "
                                "such heading" % (ROUTER, want, doc))
        # The milestone index must not name a milestone that is not there.
        # The check is per table cell rather than by one regex over the
        # line: a pattern that has to span "M0, M2, M6" is easy to write
        # so that it silently matches only the one-milestone rows, which
        # is what the first version of this did.
        prog = open(os.path.join(REPO, "PROGRESS.md"), encoding="utf-8").read()
        have = set(re.findall(r"^(?:## |\| )(M[0-9]+)\b", prog, re.M))
        for line in router.splitlines():
            if not line.startswith("|"):
                continue
            cell = [c.strip() for c in line.strip().strip("|").split("|")][-1]
            if not re.fullmatch(r"M[0-9]+(\s*,\s*M[0-9]+)*", cell):
                continue
            for m in MILESTONE_RE.findall(cell):
                if "M" + m not in have:
                    problems.append("%s names milestone M%s, which "
                                    "PROGRESS.md does not have" % (ROUTER, m))

    # ---- the version, which four files state and one owns ----
    #
    # MM_VERSION in include/macmount.h is the source of truth.  The two
    # `vers` resources are what a user sees in Get Info, and
    # dist/README.txt is the release's own notes.  The sibling project
    # shipped four releases with its constant stuck at an old number
    # because nothing read it; this is that check.
    header = open(os.path.join(REPO, "include", "macmount.h"),
                  encoding="utf-8").read()
    m = re.search(r'#define\s+MM_VERSION\s+"([^"]+)"', header)
    if not m:
        problems.append("include/macmount.h has no MM_VERSION")
    else:
        version = m.group(1)
        for rsrc in ("mac/mm_cdev.r",):
            text = open(os.path.join(REPO, rsrc), encoding="utf-8").read()
            said = re.findall(r"resource 'vers'.*?\"([0-9][^\"]*)\"",
                              text, re.S)
            if not said:
                problems.append("%s has no 'vers' resource" % rsrc)
            elif said[0] != version:
                problems.append("%s says version %s where MM_VERSION is %s"
                                % (rsrc, said[0], version))
        notes = os.path.join(REPO, "dist", "README.txt")
        if os.path.exists(notes):
            first = open(notes, encoding="utf-8").read()
            if version not in first.split("\n")[0]:
                problems.append("dist/README.txt does not open with version "
                                "%s -- run tools/make_dist.sh" % version)

    for doc in markdown_files():
        if doc == INDEX:
            continue
        where, spelled = index_for(doc)
        if not os.path.exists(os.path.join(REPO, where)):
            problems.append("%s has no %s to be named in" % (doc, where))
            continue
        index = open(os.path.join(REPO, where), encoding="utf-8").read()
        if ("`%s`" % spelled) not in index:
            problems.append("%s is not named in %s, so a session that "
                            "starts cold will never find it" % (doc, where))

    if problems:
        for p in problems:
            print("check_docs: %s" % p, file=sys.stderr)
        print("check_docs: %d problem(s)" % len(problems), file=sys.stderr)
        sys.exit(1)

    print("check_docs: %d documents, every path, target, identifier and "
          "routed section they name exists" % len(list(markdown_files())))


if __name__ == "__main__":
    main()
