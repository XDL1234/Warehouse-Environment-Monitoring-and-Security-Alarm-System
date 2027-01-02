#include "gateway.h"
#include <string.h>

extern void gw_ai_event(uint8_t type, unsigned value);

int gw_ai(const char *line)
{
    static const char *const prefix[] = {"$AI,NONE,", "$AI,FIRE,", "$AI,INTRUDE,", "$AI,FACE,"};
    unsigned i, n = 0, v = 0;
    const char *p;
    for (i = 0; i < 4; i++)
        if (!strncmp(line, prefix[i], strlen(prefix[i]))) break;
    if (i == 4) return 0;
    p = line + strlen(prefix[i]);
    while (*p >= '0' && *p <= '9' && n < 5) {
        v = v * 10 + *p++ - '0';
        n++;
    }
    if (!n || *p || (!i && v) || (i && !v) || (i != 3 && v > 100)) return 0;
    gw_ai_event((uint8_t)i, v);
    return 1;
}
