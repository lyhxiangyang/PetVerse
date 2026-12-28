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

/* Legacy helpers for this release's bundled art only. The physical layout and
 * logical IDs change with the pack. Never mix headers, libraries and artwork
 * from different versions. New renderers use pv_step_ex and pv_probe_touch. */
static inline uint32_t pv_physical_tile(uint32_t tile) {
    if (tile >= 215) return UINT32_MAX;
    if (tile < 46) return tile;
    if (tile == 46) return 0;
    if (tile >= 146 && tile <= 194 && (tile - 146) % 12 == 0) return 94;
    return tile - 1 - (tile > 146) - (tile > 158) - (tile > 170) -
           (tile > 182) - (tile > 194);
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
/* Adopt once. A blank initial name selects the pack default. Names are trimmed,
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
 * free flight and on the desktop. Refresh ledges before advancing flight.
 * At rest on a window, y + size * baseline / cell is the contact line. */
void pv_windows(void *ctx, const PvWindow *windows, uint32_t count);
uint64_t pv_support(void *ctx);
/* Deprecated ABI stubs. No background pointer input is accepted or required.
 * pv_pointer is inert and pv_pointer_delay always returns zero. */
void pv_pointer(void *ctx, double x, double y, uint32_t valid);
uint32_t pv_pointer_delay(void *ctx);
void pv_drag(void *ctx, double x, double y);
/* Legacy horizontal release. No ceiling or side attachment. */
void pv_release(void *ctx, double vx);
/* Let B = 5/6 of frame.size. Below 3B/s, a release within 10 points of
 * the top or either side can hang (4 s) or peek (2 s) and climb. Top wins
 * at corners. Gentle placement also accepts feet up to 8 points below a
 * clear window edge. For a throw, discard each raw component below 0.35B/s
 * in magnitude, then scale both together. Rising throws retain drift through glide.
 * After the apex, glide until a visible ledge, side wall or floor is hit.
 * The core owns the trajectory. Keep the window inside the supplied bounds. */
void pv_release_2d(void *ctx, double vx, double vy);
/* 1 pat/accept, 2 walk, 3 sit, 4 stand, 5/6 pause/resume autonomy,
 * 7/8 size 96/104, 9/10 reduced/normal motion, 11/12 open/close chat,
 * 13 recover, 14/15 body enter/leave, 16 run. 17..20 and 27 reserved.
 * Send 14 only on real local movement into visible pixels. Leave or press
 * before 200 ms cancels without cooldown. Refresh next_ms even when the
 * displayed tile does not change. A continuous visit can invite at 1200 ms.
 * 21..26 are optional legacy menu bindings. 28..31 are direct face, belly,
 * wing and paw touches. New callers use the menu and ticket APIs below. */
void pv_event(void *ctx, uint32_t kind);
/* 0 greeting, 1 affection, 2 joke. */
uint32_t pv_reply(void *ctx, uint32_t category, char *buf, uint32_t capacity);
/* ABI v1. On the default pack, action uses codes 1..19 and 21..26.
 * tile is the displayed logical tile, including transitions (207..214).
 * facing_left is the flip bit. Advance by elapsed_ms exactly once. Zero
 * reads the current state. next_ms == 0 means wait for an external event. */
int32_t pv_step(void *ctx, uint32_t elapsed_ms, PvFrame *out);

#define PV_PACK_API_VERSION       1u
#define PV_PACK_SCHEMA            3u
#define PV_PACK_MAX_JSON          1048576u
#define PV_PACK_MAX_PNG           33554432u  /* each file */
#define PV_PACK_MAX_DIMENSION     8192u      /* each atlas side */
#define PV_PACK_MAX_PIXELS        16777216u  /* atlas total */
#define PV_PACK_MAX_PORTRAIT      4096u      /* each portrait side */
#define PV_PACK_MAX_MENU          128u
#define PV_PACK_TEXT_CAPACITY     2048u      /* includes NUL */
#define PV_PACK_ERROR_CAPACITY    256u
#define PV_PACK_NONE              UINT32_MAX
#define PV_PACK_ACTION_BASE       65536u

/* pv_pack_create, pv_step_ex, pv_perform and pv_commit_touch statuses. */
#define PV_PACK_OK                0
#define PV_PACK_INVALID_ARG      (-1)
#define PV_PACK_INVALID_JSON     (-2)
#define PV_PACK_BAD_SCHEMA       (-3)
#define PV_PACK_LIMIT            (-4)
#define PV_PACK_BAD_REFERENCE    (-5)
#define PV_PACK_INVALID_DATA     (-6)
#define PV_PACK_REJECTED         (-7)   /* disabled, interrupted or stale */
#define PV_PACK_INTERNAL         (-8)
#define PV_TOUCH_PAT_EFFECT       1    /* commit only, successful ordinary pat */

/* pv_pack_text. Global fields take index 0. All strings are UTF-8. */
#define PV_TEXT_ID                 1u
#define PV_TEXT_VERSION            2u
#define PV_TEXT_DISPLAY_NAME       3u
#define PV_TEXT_DEFAULT_NAME       4u
#define PV_TEXT_WELCOME            5u
#define PV_TEXT_HELP               6u
#define PV_TEXT_MENU_LABEL         7u   /* index in [0, menu_count) */
#define PV_TEXT_CLIP_ID            8u   /* index in [0, clip_count) */
#define PV_TEXT_PAT_LABEL          9u
#define PV_TEXT_ACCEPT_LABEL      10u
#define PV_TEXT_OFFER_HINT        11u

/* Semantic flags. Never derive behavior from base.action, tile or clip. */
#define PV_FLAG_IDLE              0x00000001u  /* resting mode */
#define PV_FLAG_STANDING          0x00000002u  /* subset of IDLE */
#define PV_FLAG_HELD              0x00000004u
#define PV_FLAG_AIRBORNE          0x00000008u  /* sample windows before step */
#define PV_FLAG_EDGE              0x00000010u  /* peek, climb or hang */
#define PV_FLAG_HOVER_ELIGIBLE    0x00000020u  /* entry permitted by mode */
#define PV_FLAG_TAPPABLE          0x00000040u  /* a press can produce a ticket */
#define PV_FLAG_CAN_PERFORM       0x00000080u  /* menu exists and allowed */
#define PV_FLAG_INVITING          0x00000100u  /* offer incl. raise/withdraw */
#define PV_FLAG_CAN_ACCEPT        0x00000200u  /* subset of INVITING */
#define PV_FLAG_PAT               0x00000400u  /* pat or its return */
#define PV_FLAG_TRANSITION        0x00000800u  /* displayed frame is a join/turn */
#define PV_FLAG_HOVER_PENDING     0x00001000u  /* no pose change yet */
#define PV_FLAG_HOVER_GREETING    0x00002000u
#define PV_FLAG_CAN_WALK          0x00004000u
#define PV_FLAG_CAN_RUN           0x00008000u

typedef struct PvPack PvPack;  /* immutable, opaque */

/* 104 bytes. Hashes are 32 raw bytes each, in the order written in hex. */
typedef struct PvPackInfo {
    uint32_t schema;            /* 0 */
    uint32_t cell;              /* 4, square side in source pixels */
    uint32_t columns;           /* 8 */
    uint32_t rows;              /* 12 */
    uint32_t baseline;          /* 16, pixels down from cell top */
    uint32_t physical_count;    /* 20, columns * rows */
    uint32_t logical_count;     /* 24 */
    uint32_t clip_count;        /* 28, number of entries in actions */
    uint32_t menu_count;        /* 32 */
    uint32_t zone_count;        /* 36, number of nonzero zone sets */
    uint8_t atlas_sha256[32];   /* 40 */
    uint8_t portrait_sha256[32];/* 72 */
} PvPackInfo;

/* 72 bytes. base.tile is the package's current logical tile.
 * base.facing_left is the FINAL horizontal flip bit, including art facing.
 * base.action is an optional legacy tag or PV_PACK_ACTION_BASE + clip.
 * Before adoption physical and clip are PV_PACK_NONE, flags/zone_set zero. */
typedef struct PvFrameEx {
    PvFrame base;             /* 0, unchanged 56-byte v1 layout */
    uint32_t physical;        /* 56, ready for row-major crop */
    uint32_t clip;            /* 60, zero-based action index, even in a join */
    uint32_t flags;           /* 64, bitwise OR of PV_FLAG_* */
    uint32_t zone_set;        /* 68, zero = plain pat, otherwise 1..zone_count */
} PvFrameEx;

uint32_t pv_pack_api_version(void);

/* Exactly one UTF-8 JSON document, no terminal NUL in length. Both out and
 * info are required. Error text is optional (NULL,0), contains no file data.
 * On failure clear valid outputs and return a negative status.
 * Before opening storage, the host must verify both PNGs against info and
 * decode those SAME bounded bytes. No filesystem access or image decoding by this function. */
int32_t pv_pack_create(const uint8_t *json, uint32_t json_len,
                       PvPack **out, PvPackInfo *info,
                       char *error_utf8, uint32_t error_capacity);
/* A physical cell is used if any action frame, reduced frame or transition
 * path references it. Only used cells require visible art. NULL/outside => 0. */
uint32_t pv_pack_uses_tile(const PvPack *pack, uint32_t physical);
void pv_pack_close(PvPack *pack); /* NULL is harmless */

/* Returns byte count excluding NUL, 0 on failure. Never truncates a string. */
uint32_t pv_pack_text(const PvPack *pack, uint32_t field, uint32_t index,
                      char *buf, uint32_t capacity);

/* Presentation of one welcome or reply. The host renders the returned
 * style directly, independent of the text and the order of previous calls. */
#define PV_BUBBLE_CLOUD            1u
#define PV_BUBBLE_EARS             2u
#define PV_BUBBLE_NIGHT            3u
#define PV_BUBBLE_NOTE             4u
#define PV_BUBBLE_BURST            5u
#define PV_BUBBLE_MIST             6u

/* Paired with PV_TEXT_WELCOME. Returns PV_BUBBLE_* or 0 for NULL. */
uint32_t pv_pack_welcome_bubble(const PvPack *pack);
/* Same categories, action and per-category cursor as pv_reply. Call one
 * reply function per interaction. On success writes a NUL-terminated UTF-8
 * string and PV_BUBBLE_* to a separate, required bubble_out. Returns the
 * byte count excluding NUL. Failure returns 0, leaves bubble_out unchanged
 * and neither advances the cursor nor starts an action. */
uint32_t pv_reply_ex(void *ctx, uint32_t category, char *buf, uint32_t capacity,
                     uint32_t *bubble_out);

/* Shares immutable compiled data. Use existing pv_close on the session.
 * The session remains valid after pv_pack_close. NULL on failure. */
void *pv_open_pack(const char *db_path_utf8, const PvPack *pack);

/* Advance exactly once, or use elapsed_ms=0 for a read. Same time as pv_step.
 * pv_perform is limited to the CURRENT session's declared menu indices. */
int32_t pv_step_ex(void *ctx, uint32_t elapsed_ms, PvFrameEx *out);
int32_t pv_perform(void *ctx, uint32_t menu_index);

/* After local alpha hit, before advancing or leaving hover. u,v in [0,1),
 * top-left origin in the displayed cell. Do NOT unflip on the host.
 * Returns a nonzero single-use session ticket, or 0 for no pending tap.
 * Cancel tickets for double-click, drag, cancellation and discarded presses.
 * Tokens are opaque. Never pass them to pv_event or use them as menu indices. */
uint64_t pv_probe_touch(void *ctx, const PvFrameEx *displayed, double u, double v);
int32_t pv_commit_touch(void *ctx, uint64_t ticket);
void pv_cancel_touch(void *ctx, uint64_t ticket);

/* Life API v1. Additive to ABI v1 and Pack API v1. */
#define PV_LIFE_API_VERSION        1u
#define PV_HOST_ASLEEP             1u
#define PV_HOST_FULLSCREEN         2u
#define PV_HOST_HIDDEN             4u
#define PV_HOST_EXIT               8u
#define PV_HOST_LOCKED            16u
#define PV_LIFE_STORAGE          (-9)

#define PV_MIND_CALM               0u
#define PV_MIND_PLAYFUL            1u
#define PV_MIND_RESTING            2u
#define PV_LIFE_REUNION_PENDING    1u
#define PV_LIFE_REUNION_ACTIVE     2u
#define PV_LIFE_SILENT             4u
#define PV_LIFE_SAVE_PENDING       8u

typedef struct PvLifeSnapshot {
    uint32_t days, phase, activity, curiosity;           /* 0,4,8,12 */
    uint32_t mood, energy, calm_habit, play_habit;       /* 16,20,24,28 */
    uint32_t mind, flags, quiet_left_ms, reward_left_ms; /* 32,36,40,44 */
} PvLifeSnapshot;

uint32_t pv_life_api_version(void);
/* UTC Unix milliseconds [1000,253402300799999]. Offset east of UTC in
 * minutes [-720,840], fixed at adoption or the first sync of an old save.
 * Supply the complete current host mask, zero for awake and visible. The
 * ASLEEP, FULLSCREEN, HIDDEN and LOCKED bits combine. EXIT is standalone
 * and flushes before pv_close. LOCKED means confirmed session lock or
 * inactivity only. Display sleep without lock uses HIDDEN. Only ASLEEP
 * counts as sleep. A wake into LOCKED alone can keep one reunion eligible
 * until unlock within 30000 ms, without extending any offline interval.
 * Call after opening, before adoption, on context changes and before
 * reading the status line. Never pass suspended time to either step.
 * No animation advance. Read step(0) and reschedule after a change.
 * PV_LIFE_STORAGE means persistence failed. Still honor the supplied mask.
 * Retry at the next event, never in a tight loop. Other errors use
 * PV_PACK_INVALID_ARG, PV_PACK_REJECTED and PV_PACK_INTERNAL. */
int32_t pv_life_sync(void *ctx, int64_t unix_ms, int32_t offset_min, uint32_t host_flags);
/* Pure read. 48 bytes. Before adoption returns PV_PACK_REJECTED.
 * Failure clears a valid output. days starts at 1, phase at days 1/91/366
 * is 1/2/3 respectively. Traits, mood and energy are 0..100, the two habits
 * total at most 20. Use PV_MIND_* and PV_LIFE_* for mind and flags.
 * Remaining milliseconds are descriptive, never separate timer requests. */
int32_t pv_life_snapshot(void *ctx, PvLifeSnapshot *out);

/* Proactive API v1. Independent of high-five, chat and touch tickets. */
#define PV_PROACTIVE_API_VERSION  1u
#define PV_PRO_MAX_LINES         64u
#define PV_PRO_TEXT_CAPACITY    512u
#define PV_PRO_LABEL_CAPACITY    64u

/* options: full mask. Zero disables and revokes the secondary permissions. */
#define PV_PRO_ON             1u
#define PV_PRO_IDLE           2u
#define PV_PRO_NIGHT          4u
#define PV_PRO_MUTED          8u

/* Input op. ENV and POLL take token 0. All others require the exact token. */
#define PV_PRO_ENV            1u
#define PV_PRO_POLL           2u
#define PV_PRO_VERIFY         3u
#define PV_PRO_SHOWN          4u
#define PV_PRO_READ           5u
#define PV_PRO_YES            6u
#define PV_PRO_LATER          7u
#define PV_PRO_EXPIRE         8u
#define PV_PRO_CANCEL         9u
/* gate. UNAVAILABLE is for a missing Focus capability only. */
#define PV_PRO_UNKNOWN        0u
#define PV_PRO_BLOCKED        1u
#define PV_PRO_CLEAR          2u
#define PV_PRO_UNAVAILABLE    3u
/* Input flags. READY includes reliable visibility, fit and no competing UI. */
#define PV_PRO_READY          1u
#define PV_PRO_VISIBLE        2u
#define PV_PRO_CONTINUOUS     4u
/* hold: current union of reading reasons, including child controls. */
#define PV_PRO_HOVER          1u
#define PV_PRO_FOCUS          2u
#define PV_PRO_PRESS          4u
#define PV_PRO_ASSIST         8u
/* idle: one coarse observation, only at authorized POLL and VERIFY. */
#define PV_PRO_NO_SAMPLE      0u
#define PV_PRO_ACTIVE         1u  /* <20000 ms */
#define PV_PRO_PAUSE          2u  /* 20000..90000 ms inclusive */
#define PV_PRO_AWAY           3u  /* >90000 ms */
#define PV_PRO_NO_SOURCE      4u  /* no supported source */
#define PV_PRO_BAD_SAMPLE     5u  /* failed/invalid observation */

/* State flags, phase, kind and text fields respectively. */
#define PV_PRO_AVAILABLE      1u
#define PV_PRO_DIRTY          2u
#define PV_PRO_SAMPLE         4u
#define PV_PRO_FOLLOWUP       8u
#define PV_PRO_HELD          16u
#define PV_PRO_NONE           0u
#define PV_PRO_PREPARED       1u
#define PV_PRO_VERIFIED       2u
#define PV_PRO_SHOWING        3u
#define PV_PRO_ANSWERED       4u
#define PV_PRO_SAY            1u
#define PV_PRO_ASK            2u
#define PV_PRO_REPLY          3u
#define PV_PRO_TEXT           1u
#define PV_PRO_ACCEPT         2u
#define PV_PRO_DEFER          3u
#define PV_PRO_RESPONSE       4u

typedef struct PvProactiveInput {
    uint64_t token;                            /* 0 */
    uint32_t op, gate, flags, hold;             /* 8,12,16,20 */
    uint32_t idle, reserved;                    /* 24,28 */
} PvProactiveInput;                            /* 32 bytes */

typedef struct PvProactiveState {
    uint64_t token;                            /* 0 */
    uint32_t options, saved_options, flags;    /* 8,12,16 */
    uint32_t phase, line_id, bubble, kind;      /* 20,24,28,32 */
    uint32_t remaining_ms, next_ms, missed;    /* 36,40,44 */
    uint32_t interval_ms, reserved;            /* 48,52 */
} PvProactiveState;                            /* 56 bytes */

typedef struct PvProactiveExample {
    uint32_t line_id, bubble, kind;             /* 0,4,8 */
} PvProactiveExample;                          /* 12 bytes */

uint32_t pv_proactive_api_version(void);
/* Pure read. next_ms is a separate one-shot deadline (0 = wait for input).
 * Combine with animation and ledge deadlines. interval_ms is policy only.
 * Re-read after inputs and host changes. Drop UI when its token is gone.
 * No AVAILABLE before adoption or with an old pack. Reserved fields are 0. */
int32_t pv_proactive_state(void *ctx, PvProactiveState *out);
/* On -9 re-read state. Restrictive changes take effect immediately (DIRTY),
 * new permissions require a successful save. */
int32_t pv_proactive_set(void *ctx, uint32_t options);
/* Advance awake time once via step, including stopped idle. Supply current
 * pv_life_sync before decisions. ENV reports a gate/READY change. For POLL
 * and VERIFY sample idle only if SAMPLE, READY and CLEAR or UNAVAILABLE.
 * POLL -> PREPARED. Lay out offscreen, VERIFY -> VERIFIED. Both share a
 * 2000 ms lifetime. After actual presentation send SHOWN with READY|VISIBLE.
 * READ on hold changes, YES/LATER and EXPIRE need READY|VISIBLE|CONTINUOUS.
 * YES returns a NEW token for the reply. Use step(0) to read its first pose.
 * CANCEL withdraws at any stage. Interruptions precede EXPIRE. No idle test
 * after VERIFY. A normal skip returns 0 and NONE. On error state outputs
 * are zeroed. -1 invalid, -7 rejected/stale, -8 internal, -9 storage.
 * On failure re-read state. Never close a newer surface for a stale event. */
int32_t pv_proactive_event(void *ctx, const PvProactiveInput *input,
                           PvProactiveState *out);
/* Pure UTF-8 read by stable B number 1..64. Bytes excluding NUL, 0 on
 * absent field, invalid input or insufficient capacity. Never truncated. */
uint32_t pv_proactive_text(void *ctx, uint32_t line_id, uint32_t field,
                           char *buf, uint32_t capacity);
/* Pure metadata. Exactly one of bubble (PV_BUBBLE_* example) and line_id
 * (1..64, all authored lines) is nonzero. Missing entry returns -7.
 * Preview answers use RESPONSE locally. No events, actions or sampling. */
int32_t pv_proactive_preview(void *ctx, uint32_t bubble, uint32_t line_id,
                             PvProactiveExample *out);

#ifdef __cplusplus
}
#endif
#endif
