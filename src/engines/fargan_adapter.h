#pragma once
#ifdef __cplusplus
extern "C" {
#endif
typedef struct sound_fargan sound_fargan;
sound_fargan *sound_fargan_create(void);
void sound_fargan_destroy(sound_fargan *state);
/* 160 mono float samples, 16 kHz, normalized PCM. First frame primes state. */
int sound_fargan_process(sound_fargan *state,const float *input,float *output);
#ifdef __cplusplus
}
#endif
