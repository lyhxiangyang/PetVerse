/* Linked only against ea03f3b. Exercise its bundled pack and public ABI. */
#include "pet_core.h"
#include <assert.h>
#include <string.h>

int main(int argc, char **argv) {
    assert(argc == 3 && strlen(argv[2]) == 1);
    const unsigned visit = (unsigned)(argv[2][0] - '0');
    assert(visit <= 3);
    const int64_t t = INT64_C(1704067200000) +
        (visit == 3 ? 37 * 3600000 + 200000 : (visit ? 25 * 3600000 : 0) + visit * 10000);
    void *ctx = pv_open(argv[1]);
    assert(ctx && pv_life_sync(ctx, t, 480, 0) == 0);
    if (visit == 0) {
        assert(pv_adopt(ctx, "月兔") == 0);
    } else {
        char name[512];
        assert(pv_name(ctx, name, sizeof name) > 0);
        const char *previous[] = {"", "星兔", "小月", "月芽"};
        assert(strcmp(name, previous[visit]) == 0);
        assert(pv_rename(ctx, visit == 1 ? "小月" : "月芽") == 0);
        pv_event(ctx, visit == 1 ? 8 : 7);
        pv_event(ctx, visit == 1 ? 9 : 10);
    }
    pv_event(ctx, 1);
    PvLifeSnapshot life;
    assert(pv_life_snapshot(ctx, &life) == 0);
    assert(life.mood == 70 + 5 * visit && life.calm_habit == 1 + visit);
    assert(life.play_habit == 0 && life.reward_left_ms == 5000);
    assert(pv_life_sync(ctx, t, 480, PV_HOST_EXIT) == 0);
    pv_close(ctx);
    return 0;
}
