/*
 * FAULT.C -- faults: the slip columns, the sense, the hanging wall's movement, the kinematic axes (FAULT.H).
 */
#include <string.h>
#include "fault.h"

const char *const fault_sense_name[5] = { "unknown", "normal", "reverse", "dextral", "sinistral" };

/* a name as wuffle compares them: lower case, letters and digits only */
static void squash(const char *s, char *o, int size)
{
    int k = 0;
    for (; *s && k < size - 1; s++) {
        char c = *s >= 'A' && *s <= 'Z' ? (char)(*s + 32) : *s;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o[k++] = c;
    }
    o[k] = 0;
}
static int one_of(const char *s, const char *const *names)
{
    for (; *names; names++) if (!strcmp(s, *names)) return 1;
    return 0;
}
static const char *const TREND[] = { "trend", "tr", "trd", "lineationtrend", "azimuth", "az", "bearing", "plungeazimuth", "plungeaz",
    "plungedirection", "plungedir", "trendazimuth", "lineationazimuth", "slicktrend", "striatrend", "sliptrend", 0 };
static const char *const PLUNGE[] = { "plunge", "pl", "plg", "lineationplunge", "plungeangle", "lineplunge", "slickplunge", "striaplunge",
    "slipplunge", 0 };
static const char *const RAKE[] = { "rake", "pitch", "slickrake", "striarake", 0 };
static const char *const SENSE[] = { "sense", "slipsense", "kinematics", "kin", "movement", 0 };

int fault_find_cols(fault_cols *fc)
{
    int c;
    char s[CNAME];
    fc->trend = fc->plunge = fc->rake = fc->sense = -1;
    for (c = 0; c < ncols; c++) {
        squash(cols[c].name, s, sizeof s);
        if (fc->trend < 0 && cols[c].type == CT_NUM && one_of(s, TREND)) fc->trend = c;
        else if (fc->plunge < 0 && cols[c].type == CT_NUM && one_of(s, PLUNGE)) fc->plunge = c;
        else if (fc->rake < 0 && cols[c].type == CT_NUM && one_of(s, RAKE)) fc->rake = c;
        else if (fc->sense < 0 && one_of(s, SENSE)) fc->sense = c;
    }
    if (fc->trend < 0 || fc->plunge < 0) fc->trend = fc->plunge = -1;
    return fc->trend >= 0 || fc->rake >= 0;
}

int fault_sense_of(const char *t)
{
    char s[24];
    squash(t, s, sizeof s);
    if (!strncmp(s, "normal", 6)) return FS_NORMAL;
    if (!strncmp(s, "reverse", 7) || !strncmp(s, "inverse", 7) || !strncmp(s, "thrust", 6)) return FS_REVERSE;
    if (!strncmp(s, "dextral", 7) || !strncmp(s, "rightlateral", 12)) return FS_DEXTRAL;
    if (!strncmp(s, "sinistral", 9) || !strncmp(s, "leftlateral", 11)) return FS_SINISTRAL;
    while (*t == ' ') t++;                                /* one character (as typed: + and - survive) */
    if (t[0] && (!t[1] || t[1] == ' ')) switch (t[0]) {
        case 'n': case 'N': case '2': case '-': return FS_NORMAL;
        case 'r': case 'R': case 'i': case 'I': case '1': case '+': return FS_REVERSE;
        case 'd': case 'D': case '3': return FS_DEXTRAL;
        case 's': case 'S': case 'l': case 'L': case '4': return FS_SINISTRAL;
    }
    return FS_NONE;
}

/* a number cell as Q16.16 degrees (its decimals honoured), or NOVAL */
static s32 deg_cell(const row *w, int c)
{
    s32 v = w->x[c].v, p10 = 1;
    int k, dec = cols[c].dec;
    if (v == NOVAL) return NOVAL;
    for (k = 0; k < dec; k++) p10 *= 10;
    return divsh(v, p10, 16);                             /* (the full product: 359.99 in 2 decimals is past 32 bits << 16) */
}
static void neg(dvec *d) { d->e = -d->e; d->n = -d->n; d->u = -d->u; }
/* the right-hand-rule strike of a plane (unit, horizontal) from its upward normal: (-n, e)/h; a horizontal plane: north */
static void strike_of(const dvec *up, dvec *s)
{
    s->e = -up->n; s->n = up->e; s->u = 0;
    if (s->e == 0 && s->n == 0) { s->n = 1L << 30; return; }
    st_unit(s);
}

int fault_of(const row *w, const fault_cols *fc, fault_t *f)
{
    dvec up, st, dd;
    s32 a, b, c;
    if (w->kind != 0 || !data_valid(w) || !w->x || (fc->trend < 0 && fc->rake < 0)) return 0;
    f->pole = w->d;
    up = w->d; if (up.u < 0 || (up.u == 0 && (up.e < 0 || (up.e == 0 && up.n < 0)))) neg(&up);   /* the upward normal */
    if (fc->trend >= 0) {
        if ((a = deg_cell(w, fc->trend)) == NOVAL || (b = deg_cell(w, fc->plunge)) == NOVAL) return 0;
        st_line(a, b, &f->line);
    } else {                                              /* a rake from the strike (RHR): strike cos r + dip-down sin r */
        s32 cs, sn;
        if ((a = deg_cell(w, fc->rake)) == NOVAL) return 0;
        a %= FIX(180); if (a < 0) a += FIX(180);
        strike_of(&up, &st);
        st_cross(&st, &up, &dd);                          /* strike x up = down the dip */
        cordic_rot(a, &cs, &sn);
        f->line.e = mulsh(st.e, cs, 30) + mulsh(dd.e, sn, 30);
        f->line.n = mulsh(st.n, cs, 30) + mulsh(dd.n, sn, 30);
        f->line.u = mulsh(st.u, cs, 30) + mulsh(dd.u, sn, 30);
        st_unit(&f->line); st_lower(&f->line);
    }
    c = st_dot(&up, &f->line); if (c < 0) c = -c;
    f->off = FIX(90) - frac_acos(c);                      /* 90 - (the angle to the normal) */
    f->sense = fc->sense >= 0 && cols[fc->sense].type == CT_TEXT && w->x[fc->sense].s ? fault_sense_of(w->x[fc->sense].s) : FS_NONE;
    if (fc->sense >= 0 && cols[fc->sense].type == CT_NUM && w->x[fc->sense].v != NOVAL) {   /* a number column: 1..4 */
        long v = w->x[fc->sense].v;
        int k;
        for (k = 0; k < cols[fc->sense].dec; k++) v /= 10;
        f->sense = v >= 1 && v <= 4 ? (v == 1 ? FS_REVERSE : v == 2 ? FS_NORMAL : v == 3 ? FS_DEXTRAL : FS_SINISTRAL) : FS_NONE;
    }
    if (f->sense == FS_NONE) { f->slip = f->line; return 1; }
    /* the line put back on its plane, then pointed the way the hanging wall moved */
    f->slip.e = f->line.e - mulsh(up.e, st_dot(&up, &f->line), 30);
    f->slip.n = f->line.n - mulsh(up.n, st_dot(&up, &f->line), 30);
    f->slip.u = f->line.u - mulsh(up.u, st_dot(&up, &f->line), 30);
    if (f->slip.e == 0 && f->slip.n == 0 && f->slip.u == 0) { f->sense = FS_NONE; f->slip = f->line; return 1; }   /* (the line WAS the normal) */
    st_unit(&f->slip);
    switch (f->sense) {
    case FS_NORMAL: if (f->slip.u > 0) neg(&f->slip); break;
    case FS_REVERSE: if (f->slip.u < 0) neg(&f->slip); break;
    default:
        strike_of(&up, &st);
        if (f->sense == FS_DEXTRAL ? st_dot(&st, &f->slip) > 0 : st_dot(&st, &f->slip) < 0) neg(&f->slip);
    }
    return 1;
}

void fault_pt(const fault_t *f, dvec *p, dvec *t, dvec *b)
{
    dvec up = f->pole;
    if (up.u < 0 || (up.u == 0 && (up.e < 0 || (up.e == 0 && up.n < 0)))) neg(&up);
    p->e = up.e - f->slip.e; p->n = up.n - f->slip.n; p->u = up.u - f->slip.u;   /* (|up - slip| is sqrt 2: Q2.30 holds it) */
    t->e = up.e + f->slip.e; t->n = up.n + f->slip.n; t->u = up.u + f->slip.u;
    st_unit(p); st_unit(t);
    st_cross(&up, &f->slip, b); st_unit(b);
    st_lower(p); st_lower(t); st_lower(b);
}
