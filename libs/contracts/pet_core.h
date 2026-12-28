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

/* schema 2 的 cellMap。8 列 × 29 行，共 232 个物理格。
 * 223 个动作格中，46 复用站姿，另六个收势复用正坐 95（物理格 94）。
 * 16 个过渡格 223..238 对应物理格 216..231。绘制和透明命中都先换算。 */
static inline uint32_t pv_physical_tile(uint32_t tile) {
    if (tile >= 239) return UINT32_MAX;
    if (tile >= 223) return tile - 7;
    if (tile < 46) return tile;
    if (tile == 46) return 0;
    if (tile < 150) return tile - 1;
    if (tile <= 210 && (tile - 150) % 12 == 0) return 94;
    return tile - 2 - (tile - 151) / 12;
}

/* 在按下且命中不透明像素时调用一次。u、v 按显示格左上角归一化到 [0,1)，
 * 由此处还原朝向。缓存返回值，仅在确认单击时交给 pv_event。举爪交由核心
 * 按原时机处理。只为正坐、趴卧、抬头三组原画分区，过渡格一律返回 1。 */
static inline uint32_t pv_touch_event(uint32_t tile, uint32_t facing_left, double u, double v) {
    if (tile < 95 || tile > 118 || !(u >= 0 && u < 1 && v >= 0 && v < 1)) return 1;
    if (facing_left) u = 1 - u;
    if (tile >= 103 && tile <= 110) {
        /* 趴卧的下巴贴着前爪，右侧翅尖比左侧略高，往下是星尾。 */
        if (u >= .25 && u <= .72 && v >= .86) return 31;
        if ((u < .23 && v >= .74 && v < .87) ||
            (u > .73 && v >= .65 && v < .77)) return 30;
        if (u >= .29 && u <= .69 && v >= .61 && v < .86) return 28;
        return 1;
    }
    if (u >= .30 && u <= .71 && v >= .32 && v < .54) return 28;
    if ((u < .33 || u > .69) && v >= .49 && v < .69) return 30;
    if (u >= .25 && u <= .72 && v >= .78 && (u < .46 || u > .55)) return 31;
    if (u >= .36 && u <= .65 && v >= .54 && v < .93) return 29;
    return 1;
}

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
 * Keep ~100 ms of samples plus the preceding endpoint. Interpolate both axes
 * over the final 48 ms (shorter if needed). Pass zero for spans below 8 ms,
 * displacement below 0.5 pt, or a stationary tail of 50 ms or longer. */
void pv_bounds(void *ctx, double left, double top, double right, double bottom);
/* Visible normal windows, front to back, stable nonzero IDs. Use full,
 * unclipped rectangles in the bounds coordinate system. The core copies at
 * most 256 entries in memory. Pass NULL, 0 to clear. Support is zero in
 * free flight and on the desktop. An outward leap detaches at takeoff.
 * Refresh visible ledges in flight, including during action 20. At rest on a window, y + size * 250/256
 * is the contact line. */
void pv_windows(void *ctx, const PvWindow *windows, uint32_t count);
uint64_t pv_support(void *ctx);
/* Optional pointer observation, in absolute logical desktop coordinates.
 * After pv_step, query the full interval from the previous sample in ms.
 * Zero disables sampling. When due, send the current position with valid=1,
 * then pv_step(ctx, 0, &frame). Pass x=y=0 for valid=0 (button down or
 * unavailable) and valid=2 (same display, beyond 4 body lengths). Both
 * clear pending samples. Continue observing during play when the delay
 * is nonzero. Use the current frame centre and B = size * 5/6.
 * See POINTER.md for examples.
 * Never replay a history. Direct body enter/leave still use events 14/15. */
void pv_pointer(void *ctx, double x, double y, uint32_t valid);
uint32_t pv_pointer_delay(void *ctx);
void pv_drag(void *ctx, double x, double y);
/* Legacy horizontal release. No ceiling or side attachment. */
void pv_release(void *ctx, double vx);
/* Let B = 5/6 of frame.size. Below 3B/s, a release within 10 points of
 * the top or either side can hang (4 s) or peek (2 s) and climb. Top wins
 * at corners. Gentle placement also accepts feet up to 8 points below a
 * clear window edge. For a throw, discard each raw component below 0.35B/s
 * in magnitude, then scale both together. An arc drifts at most 5B.
 * After the apex, glide until a visible ledge, side wall or floor is hit.
 * The core owns the trajectory. Keep the window inside the supplied bounds. */
void pv_release_2d(void *ctx, double vx, double vy);
/* 1 pat, 2 walk, 3 front sit, 4 stand, 5/6 pause/resume autonomy,
 * 7/8 size 96/104, 9/10 reduced/normal motion, 11/12 open/close chat,
 * 13 return to a safe spot, 14/15 pointer enter/leave, 16 run.
 * 17..20 and 27 reserved. Perform once in place with 21 high five, 22 wash,
 * 23 stretch, 24 roll, 25 flutter, 26 star sneeze. Single click events
 * 28 face, 29 belly, 30 wings and 31 paws share the pat reward timer.
 * They play actions 26, 24, 25 and 2 (reduced tile 6) respectively, or
 * an ordinary pat when chat is open. A single pat (1)
 * during the raised paw (tile 156) completes the high five. Leaving
 * after the invitation begins does not cancel it. A continuous eligible
 * hover can invite after 1200 ms. Automatic invitations require a fresh
 * enter after a 45 s cooldown. Manual shows also work while paused. */
void pv_event(void *ctx, uint32_t kind);
/* 0 greeting, 1 affection, 2 joke. */
uint32_t pv_reply(void *ctx, uint32_t category, char *buf, uint32_t capacity);
/* ABI v1 的 PvFrame 为 56 字节。action 仍为 1..26 的逻辑行为。
 * tile 是本次实际显示的逻辑格，只能取本动作原画或过渡格 223..238。
 * 223..226 从正坐到趴卧，227..230 从正坐到侧身，均可选帧、倒放、镜像。
 * 231..234 是伏低摆尾，235..238 是越窗失足。
 * facing_left 为该格的显示朝向。只画这一格，按这一格命中，勿在端上补帧。
 * next_ms 已包含过渡截止。减弱动效时不出过渡格。
 *
 * Actions 1..8 use tiles 0..46. Action 2 is a low swat (4..7 at 10 fps,
 * once). Actions 9..14 are look, star play, rest,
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
