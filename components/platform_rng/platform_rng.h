#ifndef PLATFORM_RNG_H
#define PLATFORM_RNG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PLATFORM_RNG_ERR_INVALID_ARGUMENT (-1)
#define PLATFORM_RNG_ERR_NOT_INITIALIZED (-2)
#define PLATFORM_RNG_ERR_ALREADY_INITIALIZED (-3)

int platform_rng_init(void);
int platform_rng_get_bytes(uint8_t *output, size_t length);
void platform_rng_deinit(void);

#ifdef __cplusplus
}
#endif

#endif
