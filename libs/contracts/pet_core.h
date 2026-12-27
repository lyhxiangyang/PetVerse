#ifndef PET_CORE_H
#define PET_CORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ABI v1. Default alignment and C calling convention. All calls on a live
 * session must be serialized. Strings are UTF-8. The caller owns all buffers. */
typedef struct PvFrame {
    double x, y, size;
    uint32_t action, tile, facing_left, next_ms, mood, adopted, paused, reduced;
} PvFrame;

uint32_t pv_version(void);
/* Provide an existing parent directory or ":memory:". NULL on failure. */
void *pv_open(const char *db_path_utf8);
void pv_close(void *ctx);
/* Adopt once. A blank initial name selects 星月. Names are trimmed,
 * at most 24 Unicode scalar values, with no control characters.
 * Rename requires an adopted pet and a non-blank name.
 * Both return zero only after committing to the database. */
int32_t pv_adopt(void *ctx, const char *nickname_utf8);
int32_t pv_rename(void *ctx, const char *nickname_utf8);
/* Both string getters return bytes excluding NUL, or zero on failure.
 * Use a 512-byte buffer. No partial code points are returned. */
uint32_t pv_name(void *ctx, char *buf, uint32_t capacity);
/* Absolute logical coordinates, +x right, +y down. Drag the top-left corner.
 * Release once per drag with recent pointer velocity in logical points/second.
 * Sample both axes over the last ~100 ms and pass zero after a stop. */
void pv_bounds(void *ctx, double left, double top, double right, double bottom);
void pv_drag(void *ctx, double x, double y);
/* Legacy horizontal release. No ceiling or side attachment. */
void pv_release(void *ctx, double vx);
/* Let B = 5/6 of frame.size. Below 3B/s, a release within 10 points of
 * the top or either side can hang (4 s) or peek (2 s) and climb. Top wins
 * at corners. A faster release can arc up from the floor, drifting at most B.
 * The core owns the trajectory. Keep the window inside the supplied bounds. */
void pv_release_2d(void *ctx, double vx, double vy);
/* 1 pat, 2 walk, 3 sit, 4 stand, 5/6 pause/resume autonomy,
 * 7/8 size 96/104, 9/10 reduced/normal motion, 11/12 open/close chat,
 * 13 return to a safe spot. */
void pv_event(void *ctx, uint32_t kind);
/* 0 greeting, 1 affection, 2 joke. */
uint32_t pv_reply(void *ctx, uint32_t category, char *buf, uint32_t capacity);
/* Actions 1..8 retain tiles 0..46. Actions 9..14 are look, star play, rest,
 * peek, climb and hang (eight tiles each, starting at 47). Mirror the sprite
 * when facing_left == 1, including on the right edge.
 * Advance by a delta in ms. Zero reads the current state. Returns zero on
 * success. next_ms == 0 means wait for an external event before ticking. */
int32_t pv_step(void *ctx, uint32_t elapsed_ms, PvFrame *out);

#ifdef __cplusplus
}
#endif
#endif
