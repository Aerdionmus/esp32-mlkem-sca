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
#define PLATFORM_RNG_ERR_NOT_OWNER (-4)

/*
 * The task that successfully calls platform_rng_init() becomes the RNG owner.
 * platform_rng_get_bytes() and platform_rng_deinit() must be called from that
 * same task. These APIs are task-context-only and must not be called from an
 * ISR. The owner should deinitialize the RNG before its task exits.
 */
int platform_rng_init(void);
int platform_rng_get_bytes(uint8_t *output, size_t length);
void platform_rng_deinit(void);

#ifdef __cplusplus
}
#endif

#endif
