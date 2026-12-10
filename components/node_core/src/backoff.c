#include "backoff.h"

#define BACKOFF_MAX_SHIFT 16u   /* 1 s << 16 is far past the cap already */

uint32_t backoff_delay_ms(unsigned attempt, uint32_t random)
{
    uint32_t ceiling = BACKOFF_CAP_MS;
    if (attempt < BACKOFF_MAX_SHIFT) {
        uint32_t exp = BACKOFF_BASE_MS << attempt;
        if (exp < ceiling) ceiling = exp;
    }
    uint32_t half = ceiling / 2u;
    return half + random % (ceiling - half + 1u);    /* [half, ceiling] */
}
