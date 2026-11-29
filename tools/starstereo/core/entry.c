/*
 * ENTRY.C -- an attitude as it is typed (see ENTRY.H).
 */
#include <string.h>
#include "entry.h"
#include "stereo.h"

#define D90  (90L << 16)
#define D180 (180L << 16)
#define D360 (360L << 16)

typedef struct {
    int bearing;                         /* it was a quadrant bearing (N45E): v is already an azimuth */
    s32 v;                               /* the number, Q16.16 */
    s32 q;                               /* a quadrant's azimuth after it (30SE: 135), or -1 */
} tok;

static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int compass(int c) { c = up(c); return c == 'N' || c == 'S' || c == 'E' || c == 'W'; }

/* a quadrant written as letters -- N NE E SE S SW W NW -- as an azimuth (Q16.16); -1 if it isn't one. *len: letters read */
static s32 quadrant(const char *p, int *len)
{
    int a = up(p[0]), b = compass(p[1]) ? up(p[1]) : 0;
    *len = 0;
    if (!compass(a)) return -1;
    *len = b ? 2 : 1;
    if (!b) return a == 'N' ? 0 : a == 'E' ? D90 : a == 'S' ? D180 : (270L << 16);
    if ((a == 'N' || a == 'S') && (b == 'E' || b == 'W')) return a == 'N' ? (b == 'E' ? (45L << 16) : (315L << 16)) : (b == 'E' ? (135L << 16) : (225L << 16));
    return -1;
}
/* the angle between two azimuths, 0..180 */
static s32 apart(s32 a, s32 b) { s32 d = deg_norm(a - b); return d > D180 ? D360 - d : d; }

int att_parse(const char *s, int conv, int kind, int *kind_out, s32 *a1, s32 *a2)
{
    char buf[64];
    tok t[2];
    int nt = 0, arrow = 0, comma_sep, k;
    char *p;
    strncpy(buf, s, sizeof buf - 1); buf[sizeof buf - 1] = 0;
    comma_sep = !strpbrk(buf, "/ ;\t>") && !strstr(buf, "\xE2\x86\x92");
    if (comma_sep) for (p = buf; *p; p++) if (*p == ',') *p = ' ';      /* 045,30: the comma separates */
    for (p = buf; *p; ) {
        if (*p == ' ' || *p == '\t' || *p == '/' || *p == ';') { p++; continue; }
        if (*p == '-' && p[1] == '>') { arrow = 1; p += 2; continue; }
        if (*p == '>') { arrow = 1; p++; continue; }
        if ((unsigned char)p[0] == 0xE2 && (unsigned char)p[1] == 0x86 && (unsigned char)p[2] == 0x92) { arrow = 1; p += 3; continue; }
        if (nt == 2) return 0;
        if ((up(*p) == 'N' || up(*p) == 'S') && ((p[1] >= '0' && p[1] <= '9') || p[1] == '.')) {   /* N45E: a quadrant bearing */
            int ns = up(*p), ew;
            s32 a;
            if (!(k = st_parse_deg(p + 1, &a)) || a > D90) return 0;
            p += 1 + k;
            ew = up(*p);
            if (ew != 'E' && ew != 'W') return 0;
            p++;
            t[nt].bearing = 1; t[nt].q = -1;
            t[nt].v = ns == 'N' ? (ew == 'E' ? a : deg_norm(D360 - a)) : (ew == 'E' ? D180 - a : D180 + a);
            nt++;
            continue;
        }
        if ((*p >= '0' && *p <= '9') || *p == '.' || *p == ',') {
            if (!(k = st_parse_deg(p, &t[nt].v))) return 0;
            p += k;
            t[nt].bearing = 0; t[nt].q = -1;
            if (compass(*p)) { int len; if ((t[nt].q = quadrant(p, &len)) < 0) return 0; p += len; }
            nt++;
            continue;
        }
        return 0;
    }
    if (nt != 2) return 0;

    if (arrow) {                                         /* plunge -> trend: a line */
        if (t[0].bearing || t[0].q >= 0 || t[1].q >= 0) return 0;
        if (t[0].v < 0 || t[0].v > D90 || t[1].v < 0 || t[1].v > D360) return 0;
        *kind_out = 1; *a1 = deg_norm(t[1].v); *a2 = t[0].v;
        return 1;
    }
    if (t[1].q >= 0 || (t[0].bearing && kind == 0)) {   /* a strike: its dip's quadrant (or the right-hand rule) picks the side */
        s32 strike = t[0].v, d1, d2;
        if (t[0].q >= 0 || t[1].bearing) return 0;
        if (strike < 0 || strike > D360 || t[1].v < 0 || t[1].v > D90) return 0;
        d1 = deg_norm(strike + D90); d2 = deg_norm(strike - D90);
        if (t[1].q < 0) *a1 = d1;                        /* N45E 30: the right-hand rule */
        else {
            s32 e1 = apart(d1, t[1].q), e2 = apart(d2, t[1].q);
            if (e1 == e2) return 0;                      /* a quadrant along the strike: which side is not said */
            *a1 = e1 < e2 ? d1 : d2;
        }
        *kind_out = 0; *a2 = t[1].v;
        return 1;
    }
    if (t[0].q >= 0 || t[1].bearing) return 0;
    if (t[0].v < 0 || t[0].v > D360 || t[1].v < 0 || t[1].v > D90) return 0;
    *kind_out = kind;
    *a1 = deg_norm(kind == 0 && conv == CONV_RHR ? t[0].v + D90 : t[0].v);
    *a2 = t[1].v;
    return 1;
}
