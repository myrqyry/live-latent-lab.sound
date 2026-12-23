/* Bounded Sound reader ABI for the upstream native tiny inference engine. */
#include "snt_tiny.h"
#include <stdlib.h>

int sound_sanotts_tiny(const void *blob, size_t bytes, const int32_t *ids,
                      int count, float scale, int max_frames,
                      snt_tiny_pcm_cb callback, void *user)
{
    if (!blob || bytes != 53254 || !ids || count < 3 || count > 1024 ||
        max_frames < 2 || max_frames > SNT_TINY_DEFAULT_MAX_FRAMES || !callback)
        return SNT_TINY_E_ARG;
    snt_tiny_model model;
    int result = snt_tiny_load(&model, blob, bytes);
    if (result)
        return result;
    snt_tiny_params params;
    snt_tiny_default_params(&params);
    params.length_scale = scale;
    params.max_frames = max_frames;
    params.chunk_samples = 256;
    size_t arena_bytes = 0;
    result = snt_tiny_arena_bytes(&model, count, params.chunk_samples, &arena_bytes);
    if (result)
        return result;
    if (!arena_bytes || arena_bytes > 1024 * 1024)
        return SNT_TINY_E_ARENA;
    void *arena = malloc(arena_bytes);
    if (!arena)
        return SNT_TINY_E_ARENA;
    result = snt_tiny_synthesize(&model, &params, arena, arena_bytes,
                                ids, count, callback, user, NULL);
    free(arena);
    return result;
}
