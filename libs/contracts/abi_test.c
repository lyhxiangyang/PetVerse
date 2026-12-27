#include "pet_core.h"
#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
#define CHECK_LAYOUT static_assert
#else
#define CHECK_LAYOUT _Static_assert
#endif
CHECK_LAYOUT(sizeof(PvFrame) == 56, "PvFrame ABI v1");
CHECK_LAYOUT(offsetof(PvFrame, action) == 24, "action offset");
CHECK_LAYOUT(offsetof(PvFrame, reduced) == 52, "reduced offset");

static PvFrame read_frame(void *s, uint32_t ms) {
    PvFrame f;
    static const uint32_t start[] = {0, 0, 4, 8, 18, 25, 30, 34, 42, 47};
    assert(pv_step(s, ms, &f) == 0);
    assert(f.action >= 1 && f.action <= 8);
    assert(f.tile >= start[f.action] && f.tile < start[f.action + 1]);
    assert(f.mood <= 100 && f.facing_left <= 1);
    return f;
}

int main(void) {
    char buf[512];
    char tiny[7] = "xxxxxx";
    void *s;
    PvFrame f;
    assert(pv_version() == 1);
    assert(!pv_open(NULL) && !pv_open("") && !pv_open("\xff"));
    assert(pv_step(NULL, 0, &f) != 0);
    pv_close(NULL);
    s = pv_open(":memory:");
    assert(s && pv_step(s, 0, NULL) != 0);
    assert(!read_frame(s, 0).adopted);
    assert(pv_rename(s, "小龙") != 0);
    assert(pv_adopt(s, NULL) != 0 && pv_adopt(s, "\xff") != 0);
    pv_bounds(s, -1000, -30, 0, 720);
    assert(!pv_adopt(s, "　 "));
    assert(pv_adopt(s, "重复") != 0);
    assert(!pv_name(s, NULL, 512) && !pv_name(s, tiny, 0));
    assert(!pv_name(s, tiny, 6) && tiny[0] == 0 && tiny[6] == 0);
    assert(pv_name(s, tiny, 7) == 6 && !strcmp(tiny, "星月"));
    assert(!pv_rename(s, "  小月  "));
    assert(pv_rename(s, "  ") != 0 && pv_rename(s, "星\n月") != 0);
    assert(pv_name(s, buf, sizeof buf) == 6 && !strcmp(buf, "小月"));
    f = read_frame(s, 1000);
    assert(f.adopted && f.size == 96 && f.y == 624 && f.action == 1);
    pv_event(s, 5);
    pv_event(s, 3);
    f = read_frame(s, 0);
    assert(f.paused && !f.next_ms && f.action == 2);
    pv_event(s, 2);
    assert(read_frame(s, 16).action == 3);
    pv_event(s, 1);
    assert(read_frame(s, 0).action == 4);
    pv_drag(s, -500, 0);
    assert(read_frame(s, 0).action == 5);
    pv_release(s, 1000);
    assert(read_frame(s, 16).action == 6);
    f = read_frame(s, 300);
    assert(f.action == 7 && f.x > -500 && f.x <= -420);
    pv_drag(s, -700, 616);
    pv_release(s, 0);
    f = read_frame(s, 110);
    assert(f.action == 8 && f.y == 624 && f.x == -700);
    pv_event(s, 1);
    assert(read_frame(s, 0).action == 4);
    pv_event(s, 8);
    pv_event(s, 9);
    f = read_frame(s, UINT32_MAX);
    assert(f.reduced && f.size == 104 && f.y == 616 && !f.next_ms);
    pv_event(s, 11);
    assert(!pv_reply(s, 3, buf, sizeof buf));
    assert(!pv_reply(s, 0, tiny, sizeof tiny));
    for (uint32_t category = 0; category < 3; ++category) {
        char lines[4][512];
        for (int i = 0; i < 4; ++i) {
            uint32_t n = pv_reply(s, category, lines[i], sizeof lines[i]);
            assert(n && n == strlen(lines[i]));
            for (int j = 0; j < i; ++j) assert(strcmp(lines[i], lines[j]));
        }
        if (!category) assert(strstr(lines[0], "小月"));
    }
    pv_event(s, 12);
    pv_event(s, 13);
    pv_event(s, 6);
    pv_event(s, 7);
    pv_event(s, 10);
    f = read_frame(s, 0);
    assert(f.y == 624 && !f.paused && !f.reduced && f.next_ms == 250);
    pv_close(s);
    puts("C ABI v1 OK (12 functions, 8 actions, 12 replies)");
    return 0;
}
