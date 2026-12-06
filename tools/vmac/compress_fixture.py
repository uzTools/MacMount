#!/usr/bin/env python3
"""compress_fixture.py — an ADC-compressed NDIF of a raw volume, for a run.

    tools/vmac/compress_fixture.py fixtures/mfs_400k.img .tmp/mfs_400k_adc.bin

`panel.py --compressed --read-file` needs a compressed image whose volume
holds a document an application on the boot disk claims, at the place
DOCUMENT_IN_WINDOW clicks: `fixtures/mfs_400k.img`'s `Read Me`
(TEXT/ttxt).  No committed fixture is both, so this writes one for the
run with the writer the committed `ndif_800k_adc.bin` comes from
(`make_fixtures.build_ndif_adc`), as MacBinary with both forks.  Eight
kilobytes of `make_fixtures.dense_patch` go into the middle of the
volume, in its free space, so that the data fork is more than one block:
a smaller one is not an image (`detect_ready`).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

import make_fixtures                                        # noqa: E402


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    with open(sys.argv[1], "rb") as f:
        raw = f.read()
    if len(raw) % 512:
        raise SystemExit("compress_fixture: %s is not whole blocks"
                         % sys.argv[1])
    with open(sys.argv[2], "wb") as f:
        f.write(make_fixtures.build_ndif_adc(
            "Disk Copy 6 Image",
            make_fixtures.dense_patch(raw, at=len(raw) // 2)))
    print("compress_fixture: %s, %d bytes" % (sys.argv[2],
                                               os.path.getsize(sys.argv[2])))


if __name__ == "__main__":
    main()
