/* backoff.h - how long to wait before reconnecting to the broker.
 *
 * Retrying immediately and forever would hammer a broker that is down (and if
 * 100 devices did that at the same moment, they would knock it over again as
 * soon as it came back). So the wait doubles after each failure, up to a cap,
 * and half of it is random ("jitter") so devices spread out:
 *
 *   attempt 0: 0.5-1 s, 1: 1-2 s, 2: 2-4 s, ... capped at 30-60 s
 */
#ifndef BACKOFF_H
#define BACKOFF_H

#include <stdint.h>

#define BACKOFF_BASE_MS  1000u
#define BACKOFF_CAP_MS  60000u

/* attempt: 0 for the first retry. random: any 32-bit random number
 * (esp_random() on the board; fixed values in the tests). */
uint32_t backoff_delay_ms(unsigned attempt, uint32_t random);

#endif
