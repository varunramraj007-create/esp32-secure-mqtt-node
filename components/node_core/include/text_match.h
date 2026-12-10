/* text_match.h - compare a payload that is NOT NUL-terminated (MQTT delivers
 * raw bytes plus a length) against a known word, ignoring ASCII case. */
#ifndef TEXT_MATCH_H
#define TEXT_MATCH_H

#include <stdbool.h>
#include <stddef.h>

/* true if text[0..len) equals word, ignoring A-Z/a-z case. */
bool text_equals_ci(const char *text, size_t len, const char *word);

#endif
