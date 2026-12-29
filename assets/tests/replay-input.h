/* Always exercise the production ABI and original UTF-8 manifest bytes. */
#ifndef PETVERSE_REPLAY_INPUT_H
#define PETVERSE_REPLAY_INPUT_H

#include "../../libs/contracts/pet_core.h"
#include <assert.h>
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#ifdef NDEBUG
#error "Artwork replay requires assertions"
#endif

static PvPack *read_pack(PvPackInfo *info) {
    static uint8_t data[PV_PACK_MAX_JSON + 1];
    PvPack *pack = NULL;
#ifdef _WIN32
    /* Bundled identity covers the original bytes, including line endings. */
    assert(_setmode(_fileno(stdin), _O_BINARY) != -1);
#endif
    const size_t len = fread(data, 1, sizeof data, stdin);
    assert(!ferror(stdin) && len && len <= PV_PACK_MAX_JSON);
    assert(pv_version() == PV_ABI_VERSION && pv_pack_api_version() == PV_PACK_API_VERSION);
    assert(pv_life_api_version() == PV_LIFE_API_VERSION && pv_echo_api_version() == PV_ECHO_API_VERSION);
    assert(pv_proactive_api_version() == PV_PROACTIVE_API_VERSION);
    assert(pv_ledge_api_version() == PV_LEDGE_API_VERSION && PV_LEDGE_API_VERSION == 1u);
    assert(pv_chain_api_version() == PV_CHAIN_API_VERSION && PV_CHAIN_API_VERSION == 1u);
    assert(PV_PACK_API_VERSION == 5u && PV_PACK_SCHEMA == 7u && sizeof(PvChainState) == 40);
    assert(!pv_pack_create(data, (uint32_t)len, &pack, info, NULL, 0));
    assert(pack && (info->schema == 6u || info->schema == 7u));
    return pack;
}
#endif
