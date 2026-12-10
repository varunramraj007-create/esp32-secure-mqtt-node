#include "text_match.h"

#include <string.h>

static char ascii_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

bool text_equals_ci(const char *text, size_t len, const char *word)
{
    if (text == NULL || word == NULL || strlen(word) != len) return false;
    for (size_t i = 0; i < len; i++) {
        if (ascii_lower(text[i]) != ascii_lower(word[i])) return false;
    }
    return true;
}
