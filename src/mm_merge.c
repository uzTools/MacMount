/*
 * mm_merge.c — the merge state machine.
 *
 * Merging writes the promoted clusters back over the base image.  Three
 * things make it survivable, and all three are decisions rather than
 * implementation details:
 *
 *   - It refuses outright if the base has changed since the shadow was
 *     created.  A shadow written against a different base does not
 *     produce a damaged file, it produces a plausible one.
 *   - It marks each cluster as it goes, so a crash mid-merge resumes
 *     where it stopped.  A half-merged image is the worst possible state
 *     and the only defence is knowing exactly how far it got.
 *   - It moves one cluster per call.  The caller keeps the machine, so a
 *     merge can be shown, interrupted and resumed rather than being a
 *     modal wait with no way out.
 *
 * The destination is the base image, or a copy of it — merge-to-a-copy is
 * the same walk with a different `dest`, which is why it is offered.
 */

#include "macmount.h"
#include "mm_bytes.h"

MMStatus mm_merge_begin(MMMerge *m, MMShadow *sh, const MMFingerprint *record,
                        uint8_t *mergedBitmap, uint32_t mergedBytes,
                        void *scratch, uint32_t scratchLen)
{
    MMFingerprint now;
    uint32_t      i;
    MMStatus      st;

    if (!m || !sh || !record || !mergedBitmap || !scratch)
        return kMMErrParam;
    if (mergedBytes < sh->geom.bitmapBytes)
        return kMMErrNoSpace;
    /* One block is enough here and in mm_merge_step: both copy in whole
       512-byte blocks, for the reason mm_shadow_promote does. */
    if (scratchLen < MM_VBLOCK_BYTES)
        return kMMErrNoSpace;

    mm_zero(m, (uint32_t)sizeof(*m));
    m->merged = mergedBitmap;
    mm_zero(mergedBitmap, sh->geom.bitmapBytes);

    m->state = kMMMergeVerify;

    st = mm_fingerprint(&sh->base, record->modDate, scratch, scratchLen, &now);
    if (st != kMMOk) {
        m->state = kMMMergeFailed;
        return st;
    }

    if (!mm_fingerprint_equal(&now, record)) {
        m->state = kMMMergeRefused;
        return kMMErrCorrupt;
    }

    for (i = 0; i < sh->geom.clusterCount; i++) {
        if (mm_shadow_present(sh, i))
            m->pending++;
    }

    m->nextCluster = 0;
    m->state = (m->pending == 0) ? kMMMergeDone : kMMMergeCopy;
    return kMMOk;
}

static int merge_done_with(const MMMerge *m, uint32_t cluster)
{
    return (m->merged[cluster >> 3] & (uint8_t)(1u << (cluster & 7u))) != 0;
}

MMStatus mm_merge_step(MMMerge *m, MMShadow *sh, MMBlockIO *dest,
                       void *scratch, uint32_t scratchLen)
{
    uint32_t cluster, off, len;
    MMStatus st;

    if (!m || !sh || !dest || !dest->write || !scratch)
        return kMMErrParam;
    if (m->state == kMMMergeDone)
        return kMMOk;
    if (m->state != kMMMergeCopy)
        return kMMErrParam;
    if (scratchLen < MM_VBLOCK_BYTES)
        return kMMErrNoSpace;

    /* Skip clusters that were never promoted and clusters a previous run
       already merged; the second is what makes this resumable. */
    for (cluster = m->nextCluster; cluster < sh->geom.clusterCount; cluster++) {
        if (mm_shadow_present(sh, cluster) && !merge_done_with(m, cluster))
            break;
    }

    if (cluster >= sh->geom.clusterCount) {
        m->nextCluster = sh->geom.clusterCount;
        m->state = kMMMergeDone;
        return kMMOk;
    }

    off = cluster * sh->geom.clusterBytes;
    len = sh->geom.clusterBytes;
    if (off >= sh->geom.imageBytes)
        return kMMErrRange;
    if (len > sh->geom.imageBytes - off)
        len = sh->geom.imageBytes - off;

    {
        uint32_t step = (scratchLen / MM_VBLOCK_BYTES) * MM_VBLOCK_BYTES;
        uint32_t done;

        for (done = 0; done < len; done += step) {
            uint32_t take = (len - done < step) ? len - done : step;

            st = sh->shadow.read(sh->shadow.ctx, off + done, scratch, take);
            if (st != kMMOk) {
                m->state = kMMMergeFailed;
                return st;
            }

            st = dest->write(dest->ctx, off + done, scratch, take);
            if (st != kMMOk) {
                m->state = kMMMergeFailed;
                return st;
            }
        }
    }

    /* Mark only after the write has been accepted.  Marking first would
       let a crash skip a cluster on resume, which is precisely the
       half-merged image this design exists to avoid. */
    m->merged[cluster >> 3] |= (uint8_t)(1u << (cluster & 7u));
    m->copied++;
    m->nextCluster = cluster + 1;

    if (m->copied >= m->pending)
        m->state = kMMMergeDone;

    return kMMOk;
}
