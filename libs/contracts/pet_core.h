#ifndef PET_CORE_H
#define PET_CORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ABI v2. Default C alignment, serialized calls on each live handle.
 * All strings are UTF-8 with NUL. Input and output buffers must be valid
 * and disjoint. Hosts check every API version before using the library.
 * Every asynchronous callback captures its originating session and epoch.
 * Release all old surfaces, pending gestures and timers after a switch.
 * Epoch mismatch returns PV_STALE_EPOCH on status APIs, zero on reply.
 * Never retry a stale callback using the newly selected epoch. */
#define PV_ABI_VERSION 2u
typedef struct PvFrame {
    double x, y, size;
    uint32_t action, tile, facing_left, next_ms, mood, adopted, paused, reduced;
} PvFrame;

typedef struct PvWindow {
    uint64_t id;
    double left, top, right, bottom;
} PvWindow;

uint32_t pv_version(void);
void pv_close(void *ctx);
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
/* Opt in only on an eligible desktop. PREVIEW must never read real windows.
 * READY/BUSY set host availability, initially busy. Settle prior time first.
 * Pass NULL,0 except for FRESH. It carries 0..255 complete, distinct rows.
 * After a ground step with SCENE_DUE, reply synchronously once (expires at
 * 150 ms), then step(0). Report FAILED for unreliable or >100 ms captures.
 * In ROAM_AIR, send instead of pv_windows BEFORE stepping if the end of
 * this step is >=80 ms from the previous pre-step sample. Send FAILED for
 * steps >150 ms. Ordinary support uses pv_windows after stepping; skip
 * unreliable refreshes entirely. An empty reliable sample means no windows. */
#define PV_ROAM_READY   1u
#define PV_ROAM_BUSY    2u
#define PV_ROAM_FRESH   3u
#define PV_ROAM_FAILED  4u
int32_t pv_roam_scene(void *ctx, uint64_t epoch, uint32_t op, const PvWindow *windows, uint32_t count);
uint64_t pv_support(void *ctx);
/* First real drag establishes the hold. Advance elapsed awake time exactly
 * once BEFORE each further sample (including the final release position),
 * even when next_ms was zero. Sample step(0) after input and reschedule. */
void pv_drag(void *ctx, double x, double y);
/* Capture loss: safe placement without a throw or edge attachment. */
void pv_cancel_drag(void *ctx);
/* Let B = 5/6 of frame.size. Below 3B/s, a release within 10 points of
 * the top or either side can hang (4 s) or peek (2 s) and climb. Top wins
 * at corners. Gentle placement also accepts feet up to 8 points below a
 * clear window edge. For a throw, discard each raw component below 0.35B/s
 * in magnitude, then scale both together. Glide and edge attachment
 * require author bindings. Rising throws retain drift through glide.
 * The core owns the trajectory. Keep the window inside the supplied bounds. */
void pv_release_2d(void *ctx, double vx, double vy);
/* Commands are requests, never event codes. Unsupported commands
 * return INVALID_ARG. Inapplicable commands return REJECTED.
 * Preference writes and rename preserve PV_STALE_EPOCH (including a
 * different handle changing the active profile) and PV_STORE_BUSY.
 * Neither error applies the new profile values in memory.
 * Use real local body enter/leave notifications only. */
#define PV_CMD_WALK         2u
#define PV_CMD_SIT          3u
#define PV_CMD_STAND        4u
#define PV_CMD_PAUSE        5u
#define PV_CMD_RESUME       6u
#define PV_CMD_SIZE_96      7u
#define PV_CMD_SIZE_104     8u
#define PV_CMD_REDUCE       9u
#define PV_CMD_NORMAL      10u
#define PV_CMD_OPEN_CHAT   11u
#define PV_CMD_CLOSE_CHAT  12u
#define PV_CMD_RECOVER     13u
#define PV_CMD_ENTER       14u
#define PV_CMD_LEAVE       15u
#define PV_CMD_RUN         16u
int32_t pv_command(void *ctx, uint64_t epoch, uint32_t command);

#define PV_PACK_API_VERSION       6u
#define PV_PACK_SCHEMA            7u  /* also reads 6, info.schema reports input */
#define PV_PACK_MAX_JSON          1048576u
#define PV_PACK_MAX_PNG           33554432u  /* each file */
#define PV_PACK_MAX_DIMENSION     8192u      /* each atlas side */
#define PV_PACK_MAX_PIXELS        16777216u  /* atlas total */
#define PV_PACK_MAX_PORTRAIT      4096u      /* each portrait side */
#define PV_PACK_MAX_MENU          128u
#define PV_PACK_TEXT_CAPACITY     2048u      /* includes NUL */
#define PV_PACK_ERROR_CAPACITY    256u
#define PV_PACK_NONE              UINT32_MAX

/* All status returns are signed. Only a touch commit can also return
 * a positive value: a one-shot visual effect, never evidence of a reward. */
#define PV_PACK_OK                0
#define PV_PACK_INVALID_ARG      (-1)
#define PV_PACK_INVALID_JSON     (-2)
#define PV_PACK_BAD_SCHEMA       (-3)
#define PV_PACK_LIMIT            (-4)
#define PV_PACK_BAD_REFERENCE    (-5)
#define PV_PACK_INVALID_DATA     (-6)
#define PV_PACK_REJECTED         (-7)   /* disabled, interrupted or stale */
#define PV_PACK_INTERNAL         (-8)
#define PV_LIFE_STORAGE           (-9)
#define PV_BUFFER_TOO_SMALL      (-10)
#define PV_NOT_FOUND             (-11)
#define PV_PACK_MISMATCH         (-12)
#define PV_PACK_CONFLICT         (-13)
#define PV_STALE_EPOCH           (-14)
#define PV_STORE_BUSY            (-15)
#define PV_STORE_CORRUPT         (-16)
#define PV_STORE_VERSION         (-17)
#define PV_EFFECT_NONE             0
#define PV_EFFECT_HEART            1
#define PV_EFFECT_SPARK            2

/* pv_pack_text. Global fields take index 0. All strings are UTF-8. */
#define PV_TEXT_ID                 1u
#define PV_TEXT_VERSION            2u
#define PV_TEXT_DISPLAY_NAME       3u
#define PV_TEXT_DEFAULT_NAME       4u
#define PV_TEXT_MENU_LABEL         7u  /* short name at compiled index, except Invite */
#define PV_TEXT_CLIP_ID            8u  /* diagnostics only */

#define PV_CAP_NONE       0u
#define PV_CAP_DIRECT     1u
#define PV_CAP_DEFAULT    2u
#define PV_CAP_SAFE_POSE  3u
/* Explicit semantic codes. PART and MANUAL are aggregate queries.
 * Only DIRECT and DEFAULT grant an optional capability. */
#define PV_EVT_NONE                            0u
#define PV_EVT_POSE_BASE                     1000u
#define PV_EVT_POSE_REST                     1001u
#define PV_EVT_POSE_STAND                    1002u
#define PV_EVT_TRAVEL_WALK                   1003u
#define PV_EVT_TRAVEL_RUN                    1004u
#define PV_EVT_DRAG_HOLD                     1005u
#define PV_EVT_AIR_FALL                      1006u
#define PV_EVT_AIR_RISE                      1007u
#define PV_EVT_AIR_GLIDE                     1008u
#define PV_EVT_LAND                          1009u
#define PV_EVT_EDGE_PEEK                     1010u
#define PV_EVT_EDGE_CLIMB                    1011u
#define PV_EVT_EDGE_HANG                     1012u
#define PV_EVT_TOUCH_PAT                     1013u
#define PV_EVT_TOUCH_PART                    1014u
#define PV_EVT_HOVER_GREET                   1015u
#define PV_EVT_INVITE_OFFER                  1016u
#define PV_EVT_INVITE_HIT                    1017u
#define PV_EVT_MANUAL                        1018u
#define PV_EVT_REUNION_CALM                  1019u
#define PV_EVT_REUNION_PLAY                  1020u
#define PV_EVT_DRAG_CATCH                    1101u
#define PV_EVT_DRAG_UNHOOK                   1102u
#define PV_EVT_DRAG_LIFT                     1103u
#define PV_EVT_DRAG_WAIT                     1104u
#define PV_EVT_PLACE_SIDE                    1105u
#define PV_EVT_PLACE_TOP                     1106u
#define PV_EVT_THROW_UP                      1107u
#define PV_EVT_THROW_LEVEL                   1108u
#define PV_EVT_THROW_DOWN                    1109u
#define PV_EVT_AIR_APEX                      1110u
#define PV_EVT_AIR_CEILING                   1111u
#define PV_EVT_AIR_WALL_UP                   1112u
#define PV_EVT_AIR_WALL_DOWN                 1113u
#define PV_EVT_EDGE_HANG_DROP                1114u
#define PV_EVT_LAND_ENTRY                    1115u
#define PV_EVT_LAND_PLACE_LEDGE              1116u
#define PV_EVT_LAND_CATCH_LEDGE              1117u
#define PV_EVT_LAND_CLIMB                    1118u
#define PV_EVT_LAND_HARD                     1119u
#define PV_EVT_LAND_GLIDE                    1120u
#define PV_EVT_LAND_SOFT                     1121u
#define PV_EVT_LAND_THROW                    1122u
#define PV_EVT_LEDGE_LOST                    1123u
#define PV_EVT_LEDGE_BLOCKED                 1124u
#define PV_EVT_LEDGE_ADJUST                  1125u
#define PV_EVT_TRAVEL_TURN                   1126u
#define PV_EVT_CHAT_OPEN                     1127u
#define PV_EVT_INVITE_TIMEOUT                1128u
#define PV_EVT_IDLE_LOOK                     1201u
#define PV_EVT_IDLE_PLAY                     1202u
#define PV_EVT_IDLE_REST                     1203u
#define PV_EVT_IDLE_HOP                      1204u
#define PV_EVT_IDLE_TIDY                     1205u
#define PV_EVT_IDLE_STRETCH                  1206u
#define PV_EVT_IDLE_ROLL                     1207u
#define PV_EVT_IDLE_WAVE                     1208u
#define PV_EVT_IDLE_SURPRISE                 1209u
#define PV_EVT_CHAT_GREET                    1301u
#define PV_EVT_CHAT_AFFECTION                1302u
#define PV_EVT_CHAT_JOKE                     1303u
#define PV_EVT_ANSWER_COZY                   1401u
#define PV_EVT_ANSWER_TIDY                   1402u
#define PV_EVT_ANSWER_BREEZE                 1403u
#define PV_EVT_ANSWER_SPARK                  1404u
#define PV_EVT_ANSWER_LOOK                   1405u
#define PV_EVT_ANSWER_TAP                    1406u
#define PV_EVT_ANSWER_GAZE                   1407u
#define PV_EVT_ANSWER_REST                   1408u
#define PV_EVT_ANSWER_SURPRISE               1409u
#define PV_EVT_ANSWER_HOP                    1410u
#define PV_EVT_ANSWER_ROLL                   1411u
#define PV_EVT_ANSWER_STRETCH                1412u
#define PV_EVT_RIDE_LEFT                     1501u
#define PV_EVT_RIDE_RIGHT                    1502u
#define PV_EVT_RIDE_UP                       1503u
#define PV_EVT_RIDE_DOWN                     1504u
#define PV_EVT_RIDE_STOP                     1505u
#define PV_EVT_DRAG_SWING                    1506u
#define PV_EVT_ECHO_FIRST                    1511u
#define PV_EVT_ECHO_SECOND                   1512u
#define PV_EVT_ECHO_THIRD                    1513u
#define PV_EVT_ROAM_FLY_READY                1601u
#define PV_EVT_ROAM_FLY_UP                   1602u
#define PV_EVT_ROAM_FLY_DOWN                 1603u
#define PV_EVT_ROAM_HOP_READY                1604u
#define PV_EVT_ROAM_HOP_UP                   1605u
#define PV_EVT_ROAM_HOP_DOWN                 1606u
#define PV_EVT_LEDGE_HIDE                    1701u
#define PV_EVT_LEDGE_REVEAL                  1702u
#define PV_EVT_LEDGE_BALANCE                 1703u
#define PV_EVT_LEDGE_FISH                    1704u
#define PV_EVT_LEDGE_NAP                     1705u
#define PV_EVT_CORNER_NEST                   1706u
#define PV_EVT_CROSS_POINT                   1711u
#define PV_EVT_CROSS_READY                   1712u
#define PV_EVT_CROSS_AIR                     1713u
#define PV_EVT_CROSS_LAND                    1714u
#define PV_EVT_CHAIN_PAIR                    1801u
#define PV_EVT_CHAIN_REPEAT                  1802u
#define PV_EVT_BUBBLE_LIFT                   1901u
#define PV_EVT_BUBBLE_POP                    1902u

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

#define PV_FLAG_CAN_STAND         0x00010000u
#define PV_FLAG_CAN_SIT           0x00020000u
#define PV_FLAG_CAN_PAT           0x00040000u
#define PV_FLAG_SCENE_DUE         0x00080000u  /* schedule only, no change to a press */
#define PV_FLAG_ROAM_AIR          0x00100000u  /* subset of AIRBORNE */

#define PV_FLAG_LEDGE_DUE         0x00200000u  /* schedule only, like SCENE_DUE */
#define PV_FLAG_CROSS_AIR         0x00400000u  /* subset of AIRBORNE, never ROAM_AIR */

typedef struct PvPack PvPack;  /* immutable, opaque */

#define PV_LEDGE_API_VERSION     1u
#define PV_LEDGE_STATE           1u
#define PV_LEDGE_ENABLE          2u
#define PV_LEDGE_FIXTURE         3u
#define PV_LEDGE_RESET           4u
#define PV_LEDGE_SAMPLE          5u
#define PV_LEDGE_MISS            6u
#define PV_LEDGE_OPEN            7u
#define PV_LEDGE_LEFT            8u
#define PV_LEDGE_RIGHT           9u
#define PV_LEDGE_VERIFY         10u
#define PV_LEDGE_AIR            11u
#define PV_LEDGE_CANCEL         12u

#define PV_LEDGE_PHASE_IDLE      0u
#define PV_LEDGE_PHASE_MENU      1u
#define PV_LEDGE_PHASE_READY     2u
#define PV_LEDGE_PHASE_DUE       3u
#define PV_LEDGE_PHASE_AIR       4u
#define PV_LEDGE_PHASE_CORNER    5u
#define PV_LEDGE_PHASE_POINT     6u  /* Companion CROSS only */
#define PV_LEDGE_PHASE_POINT_DUE 7u
#define PV_LEDGE_DIR_LEFT        1u
#define PV_LEDGE_DIR_RIGHT       2u

typedef struct PvLedgeState {
    uint64_t token;            /* zero only in IDLE */
    uint32_t phase, directions, contact_ms, reserved;
} PvLedgeState;                /* 24 bytes, reserved zero */
uint32_t pv_ledge_api_version(void);
/* Opt in after adoption, once per epoch. ENABLE is SINGLE only. FIXTURE
 * is for isolated synthetic inputs only. RESET aborts, keeping opt-in.
 * STATE is a pure read. Pass zero token for ops 1..5 and OPEN, otherwise
 * the exact originating token (MISS in IDLE uses zero). On error, out is
 * cleared. Read STATE again but never retry an old callback on a new ticket.
 * SAMPLE replaces pv_windows for support. OPEN, LEFT/RIGHT, VERIFY in DUE
 * or POINT_DUE and AIR also take fresh, reliable, full rows (0..255, <=100 ms capture).
 * Otherwise pass NULL,0. MISS reports failed capture, not a reliable empty
 * table. Only the separate keyboard action list may OPEN, never management
 * menus or help. Keep ROAM_BUSY through selection. Cancel on dismissal,
 * scene change or expiry (>=12000 ms awake), do not advance during tracking.
 * Reply synchronously to LEDGE_DUE within 150 ms with VERIFY (CORNER takes
 * no rows). In CROSS_AIR send AIR BEFORE stepping when age+dt >=80 ms or
 * (contact_ms > 0 && dt >= contact_ms). Zero means no predicted window.
 * Report MISS on dt >150 ms. Re-read step(0) after input.
 * Autonomous POINT reports remaining contact_ms (1..600), then POINT_DUE
 * needs VERIFY to enter READY with a NEW token. READY lasts 420 ms, then
 * DUE needs its own fresh VERIFY. Anchor each deadline once at sample end.
 * Handle DUE before SAMPLE. BUSY withdraws autonomous preflight only. */
int32_t pv_ledge(void *ctx, uint64_t epoch, uint64_t token, uint32_t op,
                 const PvWindow *rows, uint32_t count, PvLedgeState *out);
/* First two physical cells for a directly bound 17xx clip. Check visible
 * differences at both sizes on the same decoded bytes before opening.
 * Unbound -7, invalid event/argument -1. Both outputs zero on failure. */
int32_t pv_ledge_pair(const PvPack *pack, uint32_t event, uint32_t cells[2]);

/* Mutually exclusive modes, never combine as flags. */
#define PV_OPEN_LOCAL          1u
#define PV_OPEN_PREVIEW        2u
#define PV_OPEN_SINGLE         3u
#define PV_ID_CAPACITY        37u
#define PV_NAME_CAPACITY      97u
#define PV_INSTANCE_ACTIVE     1u

/* Canonical lower-case UUIDv4 text. No IDs, nicknames or paths in logs. */
typedef struct PvIdentity {
    uint64_t epoch;
    char pack_id[37], instance_id[37];
    uint8_t reserved[6];
} PvIdentity;                  /* 88 bytes */

typedef struct PvInstanceRow {
    int64_t adopted_at;        /* UTC Unix seconds */
    uint32_t flags;
    char pack_id[37], instance_id[37], nickname[97];
    uint8_t reserved;
} PvInstanceRow;               /* 184 bytes */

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

/* 88 bytes. base.action = clip + 1 is diagnostic only. base.tile is
 * logical, physical is ready to crop and base.facing_left is the final flip.
 * Until adoption: no event, action, flags, zone or stamp, clip and physical
 * both PV_PACK_NONE. Preserve the entire displayed frame for input. */
typedef struct PvFrameEx {
    PvFrame base;
    uint32_t physical, clip, flags, zone_set;
    uint32_t event, reserved;  /* 72, 76 (zero) */
    uint64_t input_stamp;      /* 80, opaque */
} PvFrameEx;

#define PV_COMPANION_API_VERSION       1u
#define PV_COMPANION_STATE             1u
#define PV_COMPANION_ENABLE            2u
#define PV_COMPANION_FIXTURE           3u
#define PV_COMPANION_CANCEL            4u
#define PV_COMPANION_PRESS             5u

#define PV_COMPANION_CROSS             1u
#define PV_COMPANION_BUBBLE            2u
#define PV_COMPANION_RHYTHM            4u

#define PV_COMPANION_PHASE_IDLE           0u
#define PV_COMPANION_PHASE_BUBBLE_OFFER   1u
#define PV_COMPANION_PHASE_BUBBLE_HELD    2u
#define PV_COMPANION_PHASE_BUBBLE_LIFT    3u
#define PV_COMPANION_PHASE_BUBBLE_POP     4u
#define PV_COMPANION_PHASE_RHYTHM_DEMO    5u
#define PV_COMPANION_PHASE_RHYTHM_OFFER   6u
#define PV_COMPANION_PHASE_RHYTHM_HELD    7u
#define PV_COMPANION_PHASE_RHYTHM_LISTEN  8u
#define PV_COMPANION_PHASE_RHYTHM_REPLY   9u

typedef struct PvCompanionState {
    uint64_t token, ticket;                    /* 0, 8 */
    uint32_t phase, enabled, left_ms, count;   /* 16, 20, 24, 28 */
} PvCompanionState;                            /* 32 bytes */

uint32_t pv_companion_api_version(void);
/* STATE is a pure read. ENABLE (adopted SINGLE) or FIXTURE (adopted
 * synthetic :memory: PREVIEW) once per epoch. arg = verified ability mask,
 * intersected with pack support. Only CROSS needs prior Ledge opt-in.
 * Read crossings via pv_ledge. CANCEL and PRESS use the current nonzero
 * phase token. Otherwise token=0. STATE and CANCEL require arg=0.
 * Only PRESS takes displayed and normalized [0,1) u,v, after alpha hit.
 * Otherwise pass NULL,0,0. Required out is cleared on error. Only a
 * successful PRESS returns a nonzero ticket for commit/cancel_touch.
 * OFFER: arg = ceil(system double click ms), 1..2000. Press before the
 * absolute deadline, then settle <=100 ms of awake time. Keep stepping
 * through HELD. Release within 600 ms, commit after double click routing.
 * LISTEN: arg=0, press and release inside the drawn circle. Settle time
 * through release before immediate commit. Never extend the deadline.
 * Keep OFFER/LISTEN wakes <=50 ms. BUSY alone preserves ground play.
 * CANCEL on hard interruptions. Never rebind an old callback or ticket. */
int32_t pv_companion(void *ctx, uint64_t epoch, uint64_t token, uint32_t op,
                     uint32_t arg, const PvFrameEx *displayed, double u, double v,
                     PvCompanionState *out);

#define PV_CHAIN_API_VERSION      1u
#define PV_CHAIN_STATE            0u
#define PV_CHAIN_ENABLE           1u
#define PV_CHAIN_PRESENT          2u
#define PV_CHAIN_DISMISS          3u
#define PV_CHAIN_RESET            4u

#define PV_CHAIN_PHASE_IDLE       0u
#define PV_CHAIN_PHASE_READY      1u
#define PV_CHAIN_PHASE_SHOWN      2u
#define PV_CHAIN_MARK_FEATHER     1u
#define PV_CHAIN_MARK_STAR        2u
#define PV_CHAIN_MARK_DROP        3u
#define PV_CHAIN_MARK_RIPPLE      4u
#define PV_CHAIN_MARK_RING        5u

typedef struct PvChainState {
    uint64_t token;
    double u, v;               /* displayed normalized coordinates, already flipped */
    uint32_t phase, mark, event, left_ms;
} PvChainState;                /* 40 bytes, all zero when no hint */

uint32_t pv_chain_api_version(void);
/* Opt in after adoption once per epoch. STATE (pure read), ENABLE
 * (idempotent) and RESET take token 0. RESET is a synchronous host
 * boundary only. It clears chain eligibility, keeping ordinary tickets.
 * PRESENT uses the original READY token and the actual drawn, still
 * hittable base frame. All other ops require displayed == NULL. DISMISS
 * takes the original READY or SHOWN token. On error out is zeroed.
 * Re-read STATE but never retry an old callback on a new token.
 * PRESENT starts [0,6000) awake ms. Honor the earlier host/core deadline,
 * dismiss before a late probe, probe on press BEFORE advancing frames.
 * Re-read step(0) after changes. Hints must be click-through. */
int32_t pv_chain(void *ctx, uint64_t epoch, uint64_t token, uint32_t op,
                 const PvFrameEx *displayed, PvChainState *out);

uint32_t pv_pack_api_version(void);

/* Exactly one UTF-8 JSON document, no terminal NUL in length. Both out and
 * info are required. Error text is optional (NULL,0), contains no file data.
 * On failure clear valid outputs and return a negative status.
 * Before opening storage, the host must verify both PNGs against info and
 * decode those SAME bounded bytes. No filesystem access or image decoding by this function. */
int32_t pv_pack_create(const uint8_t *json, uint32_t json_len,
                       PvPack **out, PvPackInfo *info,
                       char *error_utf8, uint32_t error_capacity);
/* 1 for either exact built-in manifest (ID, version and original bytes).
 * NULL or other definitions return 0. This grants no storage permission.
 * Always route external packs to PREVIEW, even for byte-identical copies. */
uint32_t pv_pack_is_bundled(const PvPack *pack);
/* A physical cell is used if any action frame, reduced frame or transition
 * path references it. Only used cells require visible art. NULL/outside => 0. */
uint32_t pv_pack_uses_tile(const PvPack *pack, uint32_t physical);
void pv_pack_close(PvPack *pack); /* NULL is harmless */

/* Returns byte count excluding NUL, 0 on failure. Never truncates a string. */
uint32_t pv_pack_text(const PvPack *pack, uint32_t field, uint32_t index,
                      char *buf, uint32_t capacity);

int32_t pv_pack_capability(const PvPack *pack, uint32_t event, uint32_t *kind);

/* Read-only probe of a SINGLE file. Never creates a profile. A missing
 * file or valid empty profile returns OK and all zeroes. On failure the
 * output is also cleared: check status before offering adoption. Never
 * probe a local profile from preview. Use a literal path, no URI or :memory:. */
int32_t pv_local_identity(const char *path, PvIdentity *out);

/* SINGLE uses profiles-0.18.sqlite3 (application_id PV18, user_version 5).
 * It accepts either bundled pack and a file
 * path. Open only after explicit choice or to restore the probed identity.
 * Verify the requested PV_TEXT_ID and both PNGs before opening. Check
 * pv_identity again before life_sync. Reject a changed binding. The first
 * pv_adopt requires an awake clock. New and select (even current) return
 * PV_PACK_REJECTED for a valid request at the current epoch.
 * LOCAL preserves the original multi-instance tests with the original
 * starmoon manifest, a separate file or :memory:. LOCAL and SINGLE files
 * have distinct application IDs and cannot be interchanged.
 * PREVIEW accepts any valid pack but only :memory:, never sends proactive
 * messages or samples. The session retains a shared pack reference.
 * On error *out is NULL. Keep a live pack handle for LOCAL adopt/select.
 * Supply life_sync before adoption or switch. Never send EXIT to switch. */
int32_t pv_open_pack_ex(const char *path, const PvPack *pack, uint32_t mode, void **out);
/* Before adoption pack_id is already set, instance_id empty and epoch zero. */
int32_t pv_identity(void *ctx, PvIdentity *out);
/* Read a fresh snapshot ordered by adoption time then ID. NULL,0 queries
 * the count. On BUFFER_TOO_SMALL only *count changes to the needed size. */
int32_t pv_list_instances(void *ctx, PvInstanceRow *rows, uint32_t capacity, uint32_t *count);
/* First adoption only. Blank uses the pack default. All names are trimmed,
 * up to 24 Unicode scalars without controls. Rename requires a nonempty name. */
int32_t pv_adopt(void *ctx, const char *nickname);
/* LOCAL only, with a valid awake clock and an existing active companion.
 * Each new adoption creates a distinct instance even if names match.
 * Re-selecting the active ID is a no-op. A failed switch keeps the current
 * binding and pending life state. A switch retries a pending life save in
 * its transaction. Retry PV_STORE_BUSY once the write lock is released.
 * Pending privacy changes must be saved first or switching fails with -9.
 * On change refresh identity, life, speech, bounds and frame. */
int32_t pv_adopt_new(void *ctx, uint64_t epoch, const PvPack *pack, const char *nickname);
int32_t pv_select_instance(void *ctx, uint64_t epoch, const PvPack *pack, const char *instance_id);
int32_t pv_rename(void *ctx, uint64_t epoch, const char *nickname);

/* Framework speech. Native clients render the supplied text and style. */
#define PV_BUBBLE_CLOUD            1u
#define PV_BUBBLE_EARS             2u
#define PV_BUBBLE_NIGHT            3u
#define PV_BUBBLE_NOTE             4u
#define PV_BUBBLE_BURST            5u
#define PV_BUBBLE_MIST             6u

#define PV_SPEECH_WELCOME        1u
#define PV_SPEECH_HELP           2u
#define PV_SPEECH_PAT_LABEL      3u
#define PV_SPEECH_ACCEPT_LABEL   4u
#define PV_SPEECH_OFFER_HINT     5u
#define PV_SPEECH_INVITE_LABEL   6u
#define PV_SPEECH_CHAT_LABEL     7u
#define PV_SPEECH_COMPACT_HELP   8u
#define PV_SPEECH_TEXT_CAPACITY  2048u
/* Pure read. CHAT_LABEL takes category 0..2, other fields index 0.
 * Required bubble_out receives zero for non-bubble text. Labels do not
 * grant capabilities. Only direct invite.offer + invite.hit reserve index
 * 0 for INVITE_LABEL. Author items start at 1 in that case, else 0.
 * In preview, use pv_pack_text(PV_TEXT_MENU_LABEL, index) and pv_perform
 * with the same author indices. HELP and COMPACT_HELP follow this scope. */
uint32_t pv_speech_text(void *ctx, uint32_t field, uint32_t index,
                        char *buf, uint32_t capacity, uint32_t *bubble_out);
/* Categories 0 greeting, 1 affection, 2 joke. Returns bytes excluding NUL.
 * Failure returns zero without changing bubble_out, cursor or animation. */
uint32_t pv_reply_ex(void *ctx, uint64_t epoch, uint32_t category, char *buf,
                     uint32_t capacity, uint32_t *bubble_out);

/* Advance elapsed awake ms once. Zero is a pure read. next_ms == 0 means
 * wait for external input. Menu indices include the framework invite. */
int32_t pv_step_v2(void *ctx, uint32_t elapsed_ms, PvFrameEx *out);
int32_t pv_perform(void *ctx, uint64_t epoch, uint32_t menu_index);

#define PV_INTENT_PAT     1u
#define PV_INTENT_ACCEPT  2u
/* After local alpha hit, probe the original frame before stepping.
 * Top left origin, u,v in [0,1). No host flip. A zero return means no
 * single tap, not transparency: preserve drag, secondary and double click.
 * Only CAN_ACCEPT captures a body press as a high-five. Raising or
 * withdrawing the paw outside the window follows normal touch rules.
 * The ticket cannot become an acceptance if the window later opens.
 * Intent is for a dedicated keyboard/accessibility action. Such a pat never
 * grants effects or rewards. Accept requires the same open invitation.
 * Commit once for PV_EFFECT_* or a negative error. Cancel on drag,
 * double click or discard. An unbound first region never falls through. */
uint64_t pv_probe_touch_v2(void *ctx, const PvFrameEx *displayed, double u, double v);
uint64_t pv_probe_intent(void *ctx, const PvFrameEx *displayed, uint32_t intent);
int32_t pv_commit_touch(void *ctx, uint64_t ticket);
void pv_cancel_touch(void *ctx, uint64_t ticket);

/* Transient play. Read state even when the physical tile did not change. */
#define PV_ECHO_API_VERSION  1u
#define PV_ECHO_OPEN         1u
#define PV_ECHO_TAP          2u
#define PV_ECHO_CLOSE        3u
#define PV_ECHO_STATE        4u

#define PV_ECHO_CLOSED       0u
#define PV_ECHO_LISTENING    1u
#define PV_ECHO_PAUSING      2u
#define PV_ECHO_REPLAYING    3u
#define PV_ECHO_READY        4u

#define PV_ECHO_AVAILABLE    1u
#define PV_ECHO_CAN_OPEN     2u
#define PV_ECHO_CAN_TAP      4u
#define PV_ECHO_REDUCED      8u

typedef struct PvEchoState {
    uint64_t token;                                  /* 0, zero when closed */
    uint32_t phase, input_count, replay_count, flags; /* 8,12,16,20 */
} PvEchoState;                                       /* 24 bytes */

uint32_t pv_echo_api_version(void);
/* STATE is a pure read. STATE and OPEN require token 0. OPEN returns a
 * fresh panel token. TAP and CLOSE require the originating epoch and token.
 * Advance awake time once before input. Use step(0) afterwards. next_ms
 * includes all beat, retry and idle deadlines. Intervals 180..1500 ms,
 * first reply 300 ms after tap three, idle close after 12 s. Early taps
 * succeed unchanged. Probe the displayed pet BEFORE closing to keep a tap.
 * Invalid arguments -1, stale epoch -14, expired token or unavailable -7.
 * On error out is cleared. Discard it and re-read STATE for the live UI.
 * Never close a newer panel in response to an old callback. */
int32_t pv_echo(void *ctx, uint64_t epoch, uint64_t token, uint32_t op, PvEchoState *out);

#define PV_BUBBLE_API_VERSION    1u
#define PV_BUBBLE_OPEN           1u
#define PV_BUBBLE_BEGIN          2u
#define PV_BUBBLE_RELEASE        3u
#define PV_BUBBLE_FIXED          4u
#define PV_BUBBLE_WIND           5u
#define PV_BUBBLE_RESET          6u
#define PV_BUBBLE_CLOSE          7u
#define PV_BUBBLE_STATE          8u

#define PV_BUBBLE_CLOSED         0u
#define PV_BUBBLE_IDLE           1u
#define PV_BUBBLE_BLOWING        2u
#define PV_BUBBLE_WAIT_WIND      3u
#define PV_BUBBLE_LIFTING        4u
#define PV_BUBBLE_POPPING        5u
#define PV_BUBBLE_READY          6u

#define PV_BUBBLE_AVAILABLE      1u
#define PV_BUBBLE_CAN_OPEN       2u
#define PV_BUBBLE_CAN_BLOW       4u
#define PV_BUBBLE_CAN_WIND       8u
#define PV_BUBBLE_REDUCED       16u
#define PV_BUBBLE_HOLD_EXPIRED  32u

typedef struct PvBubbleState {
    uint64_t token;                               /* 0, zero when closed */
    uint32_t round, phase, size_permille, flags;   /* 8,12,16,20 */
} PvBubbleState;                                  /* 24 bytes */

uint32_t pv_bubble_api_version(void);
/* STATE (pure read) and OPEN take token=round=0. OPEN returns a fresh
 * token and round 0. CLOSE is panel-wide, taking this token and round 0.
 * All other commands require the originating token and exact round.
 * BEGIN and FIXED increment round on success. RESET cancels BLOWING or
 * WAIT_WIND only. Advance awake time once before input and step(0) after.
 * At 5 s a hold expires without release. WIND must arrive within [0,2400)
 * ms of RELEASE or FIXED. IDLE and READY close after 12 s. Probe the
 * displayed pet before dismissal. Invalid arguments -1, stale epoch -14,
 * stale panel/round or inapplicable -7, internal error -8. Errors clear out.
 * Re-read STATE and discard stale input. Never promote RESET to CLOSE. */
int32_t pv_bubble(void *ctx, uint64_t epoch, uint64_t token, uint32_t round,
                  uint32_t op, PvBubbleState *out);

/* Synchronous host boundary only (e.g. display/Space change, blocked
 * geometry sample). Cancels play and skips ride detection on the next
 * pv_windows, preserving physics, press tickets, cooldown and any swing
 * already consumed by this hold. Use token-bound CLOSE for panel callbacks. */
int32_t pv_play_reset(void *ctx, uint64_t epoch);

/* Life API v1. */
#define PV_LIFE_API_VERSION        1u
#define PV_HOST_ASLEEP             1u
#define PV_HOST_FULLSCREEN         2u
#define PV_HOST_HIDDEN             4u
#define PV_HOST_EXIT               8u
#define PV_HOST_LOCKED            16u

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
 * minutes [-720,840], fixed at adoption.
 * Supply the complete current host mask, zero for awake and visible. The
 * ASLEEP, FULLSCREEN, HIDDEN and LOCKED bits combine. EXIT is standalone
 * and flushes before pv_close. LOCKED means confirmed session lock or
 * inactivity only. Display sleep without lock uses HIDDEN. Only ASLEEP
 * counts as sleep. A wake into LOCKED alone can keep one reunion eligible
 * until unlock within 30000 ms, without extending any offline interval.
 * Call after opening, before adoption, on context changes and before
 * reading the status line. Never pass suspended time to step.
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

/* Proactive API v2. Independent of high-five, chat and touch tickets. */
#define PV_PROACTIVE_API_VERSION  2u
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
#define PV_PRO_HAS_EXAMPLES  32u  /* read-only examples, independent of delivery */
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
 * No delivery in preview or before adoption. Reserved fields are 0. */
int32_t pv_proactive_state(void *ctx, PvProactiveState *out);
/* On -9 re-read state. Restrictive changes take effect immediately (DIRTY),
 * new permissions require a successful save. */
int32_t pv_proactive_set(void *ctx, uint64_t epoch, uint32_t options);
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
 * (1..64, supported framework lines) is nonzero. Missing entry returns -7.
 * Preview answers use RESPONSE locally. No events, actions or sampling. */
int32_t pv_proactive_preview(void *ctx, uint32_t bubble, uint32_t line_id,
                             PvProactiveExample *out);

/* Desktop v1. See DESKTOP.md. This API never advances time.
 * Zero all unused fields. No pointer, key, title, text or idle input. */
#define PV_DESKTOP_API_VERSION 1u
#define PV_DESK_STATE          1u
#define PV_DESK_ENABLE         2u  /* adopted SINGLE only */
#define PV_DESK_FIXTURE        3u  /* adopted PREVIEW, synthetic only */
#define PV_DESK_SAMPLE         4u
#define PV_DESK_RESET          5u  /* observation lost */
#define PV_DESK_SET            6u  /* arg = complete options */
#define PV_DESK_TALK           7u  /* explicit double click before OPEN_CHAT */
#define PV_DESK_FIRST          8u
#define PV_DESK_SECOND         9u
#define PV_DESK_DISMISS       10u
#define PV_DESK_EXPLORE       11u  /* explicit local outing */
#define PV_DESK_CORRECT       12u  /* arg = preference 0..2 */
#define PV_DESK_FORGET        13u  /* clear observations and correction */

/* options. Default QUIET|DAILY|ENV|TRIPS. Memory and display opt in
 * separately. Revoking MEMORY forgets it. No persistent precise grant. */
#define PV_DESK_QUIET          1u
#define PV_DESK_DAILY          2u
#define PV_DESK_ENV            4u
#define PV_DESK_TRIPS          8u
#define PV_DESK_MEMORY        16u
#define PV_DESK_SHARE         32u
#define PV_DESK_DEFAULT       15u
#define PV_DESK_AUTO           0u
#define PV_DESK_CALM           1u
#define PV_DESK_PLAY           2u

/* SAMPLE flags. FRESH means complete usable geometry, READY also excludes
 * competing UI. Gate uses PV_PRO_* independent of speech opt-in. */
#define PV_DESK_FRESH          1u
#define PV_DESK_READY          2u
#define PV_DESK_RISK           4u  /* unsafe or obstructed */
#define PV_DESK_PRECISE        8u  /* FIXTURE only, valid editor and caret */
#define PV_DESK_TYPING        16u  /* FIXTURE only */
#define PV_DESK_PAUSE         32u  /* FIXTURE only, brief pause */
#define PV_DESK_BEAT          64u  /* FIXTURE only, rhythm change */
#define PV_DESK_IME          128u  /* FIXTURE only, candidate present */
#define PV_DESK_SECURE       256u  /* protected control */
#define PV_DESK_MINIMIZED    512u  /* FIXTURE only, previous front */
#define PV_DESK_CLOSED      1024u  /* FIXTURE only, previous front */

typedef struct PvDesktopRect {
    double left, top, right, bottom;
} PvDesktopRect;

typedef struct PvDesktopInput {
    uint64_t token, front;                       /* 0,8 */
    uint32_t flags, age_ms, gate, arg;           /* 16,20,24,28 */
    PvDesktopRect editor, caret, candidate;      /* 32,64,96 */
} PvDesktopInput;                                /* 128 bytes */

/* State flags */
#define PV_DESK_ENABLED        1u
#define PV_DESK_SAFE           2u
#define PV_DESK_EXACT          4u
#define PV_DESK_HIDE           8u  /* hide pet and hit targets together */
#define PV_DESK_CHOICES       16u
#define PV_DESK_DIRTY         32u
#define PV_DESK_CONTEXT       64u  /* TALK is available */
#define PV_DESK_PENDING      128u  /* a local trip is outstanding */

/* phase */
#define PV_DESK_IDLE           0u
#define PV_DESK_LOOK           1u
#define PV_DESK_WALK           2u
#define PV_DESK_REST           3u
#define PV_DESK_AVOID          4u
#define PV_DESK_ACTIVITY       5u
#define PV_DESK_REACT          6u
#define PV_DESK_QUESTION       7u
#define PV_DESK_REPLY          8u
#define PV_DESK_AWAY           9u
#define PV_DESK_RETURN        10u
#define PV_DESK_GIFT          11u
#define PV_DESK_KEEP          12u
#define PV_DESK_REUNION       13u
#define PV_DESK_ANNIVERSARY   14u

/* scene */
#define PV_DESK_NONE           0u
#define PV_DESK_NEAR           1u
#define PV_DESK_WRITING        2u
#define PV_DESK_TIDY           3u
#define PV_DESK_STUDY          4u
#define PV_DESK_GAME           5u
#define PV_DESK_NAP            6u
#define PV_DESK_MISHAP         7u
#define PV_DESK_MOVE           8u
#define PV_DESK_STOP           9u
#define PV_DESK_SHRINK        10u
#define PV_DESK_GONE          11u
#define PV_DESK_SWITCH        12u
#define PV_DESK_CORNER        13u
#define PV_DESK_STROKE        14u
#define PV_DESK_REPEAT        15u
#define PV_DESK_TRIP          16u
#define PV_DESK_BOND          17u
#define PV_DESK_SPACE         18u
#define PV_DESK_CLOSE         19u

/* gift and text IDs */
#define PV_DESK_STAR           1u
#define PV_DESK_LEAF           2u
#define PV_DESK_LETTER         3u
#define PV_DESK_LINE           1u
#define PV_DESK_LABEL_A        2u
#define PV_DESK_LABEL_B        3u
#define PV_DESK_ITEM_NAME      4u
#define PV_DESK_TEXT_CAPACITY  512u

typedef struct PvDesktopState {
    uint64_t token;                               /* 0, dialogue only */
    uint32_t options, flags, phase, scene;         /* 8..20 */
    uint32_t event, next_ms, left_ms, bubble;      /* 24..36 */
    uint32_t gift, stars, leaves, letters;         /* 40..52 */
    uint32_t calm, play, preference, correction;   /* 56..68 */
    uint32_t stage, quiet_ms, reserved0, reserved1;/* 72..84 */
} PvDesktopState;                                 /* 88 bytes */

uint32_t pv_desktop_api_version(void);
/* Only SAMPLE takes windows, front to back like pv_windows, 0..255 rows.
 * SAMPLE, SET, CORRECT and token operations FIRST/SECOND/DISMISS require
 * input. Otherwise input=NULL. On error re-read STATE, never retry tokens.
 * Call step(elapsed) once, SAMPLE, then step(0) and STATE before paint. */
int32_t pv_desktop(void *ctx, uint64_t epoch, uint32_t op, const PvDesktopInput *input,
                   const PvWindow *windows, uint32_t count, PvDesktopState *out);
/* LINE/LABEL_A/LABEL_B take current token and index 0. ITEM_NAME takes
 * token 0 and gift ID 1..3. Returns UTF-8 byte length excluding NUL or 0. */
uint32_t pv_desktop_text(void *ctx, uint64_t epoch, uint64_t token, uint32_t field,
                         uint32_t index, char *buf, uint32_t capacity);

#ifdef __cplusplus
}
#endif
#endif
