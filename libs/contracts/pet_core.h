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

typedef struct PvWindow {
    uint64_t id;
    double left, top, right, bottom;
} PvWindow;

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
/* Visible normal windows, front to back, stable nonzero IDs. Use full,
 * unclipped rectangles in the bounds coordinate system. The core copies at
 * most 256 entries in memory. Pass NULL, 0 to clear. Support is zero in
 * free flight and on the desktop. A pointer chase keeps the launch window
 * ID. At rest on a window, y + size * 250/256 is the contact line. */
void pv_windows(void *ctx, const PvWindow *windows, uint32_t count);
uint64_t pv_support(void *ctx);
/* Optional pointer observation, in absolute logical desktop coordinates.
 * After pv_step, query the full interval from the previous sample in ms.
 * Zero disables sampling. When due, send the current position with valid=1,
 * then pv_step(ctx, 0, &frame). Distance >= 2.25 bodies counts as leaving.
 * valid=0 discards a candidate (e.g. button down or unavailable).
 * valid=2 reports a confirmed same-display departure beyond 3 body lengths.
 * Pass x=y=0 for 0 and 2. Invalid samples never count as leaving.
 * No sample can shorten the 6 s chase cooldown. See POINTER.md for examples.
 * Never replay a history. Direct body enter/leave still use events 14/15. */
void pv_pointer(void *ctx, double x, double y, uint32_t valid);
uint32_t pv_pointer_delay(void *ctx);
void pv_drag(void *ctx, double x, double y);
/* Legacy horizontal release. No ceiling or side attachment. */
void pv_release(void *ctx, double vx);
/* Let B = 5/6 of frame.size. Below 3B/s, a release within 10 points of
 * the top or either side can hang (4 s) or peek (2 s) and climb. Top wins
 * at corners. Gentle placement also accepts feet up to 8 points below a
 * clear window edge. A faster release can arc up and drift at most 5B.
 * The core owns the trajectory. Keep the window inside the supplied bounds. */
void pv_release_2d(void *ctx, double vx, double vy);
/* 1 pat, 2 walk, 3 front sit, 4 stand, 5/6 pause/resume autonomy,
 * 7/8 size 96/104, 9/10 reduced/normal motion, 11/12 open/close chat,
 * 13 return to a safe spot, 14/15 pointer enter/leave, 16 run.
 * 17..20 reserved. Perform once in place with 21 high five, 22 wash,
 * 23 stretch, 24 roll, 25 flutter, 26 star sneeze. A single pat (1)
 * during the raised paw (tile 156) completes the high five. Leaving
 * after the invitation begins does not cancel it. A continuous eligible
 * hover can invite after 1200 ms. Automatic invitations require a fresh
 * enter after a 45 s cooldown. Manual shows also work while paused. */
void pv_event(void *ctx, uint32_t kind);
/* 0 greeting, 1 affection, 2 joke. */
uint32_t pv_reply(void *ctx, uint32_t category, char *buf, uint32_t capacity);
/* Actions 1..8 retain tiles 0..46. Actions 9..14 are look, star play, rest,
 * peek, climb and hang (eight tiles each, starting at 47). Actions 15..19
 * are front sit, loaf, hover, run and pounce (eight tiles each, starting
 * at 95, 103, 111, 119 and 127 respectively). Action 20 is a pointer
 * chase (135..150 at 24 fps, once). Actions 21..26 use 12 tiles each,
 * starting at 151, 163, 175, 187, 199 and 211 (12, 8, 8, 8, 12, 12 fps).
 * All six are one-shots. High five holds tile 156 from 417 to 3299 ms,
 * then withdraws by 3717 ms or plays 157..162 for 500 ms on a hit.
 * With reduced motion, show 156, 169, 181, 193, 205 or 217 only.
 * In this mode the raised paw accepts a pat immediately for 2800 ms.
 * Mirror the sprite when facing_left == 1, including on the right edge.
 * Advance by a delta in ms. Zero reads the current state. Returns zero on
 * success. next_ms == 0 means wait for an external event before ticking. */
int32_t pv_step(void *ctx, uint32_t elapsed_ms, PvFrame *out);

#ifdef __cplusplus
}
#endif
#endif
