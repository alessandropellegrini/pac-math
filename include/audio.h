#ifndef PACMATH_AUDIO_H
#define PACMATH_AUDIO_H

#include <stdint.h>

void audio_init(void);
void audio_play_flags(uint32_t sfx_flags);
void audio_shutdown(void);

#endif /* PACMATH_AUDIO_H */
