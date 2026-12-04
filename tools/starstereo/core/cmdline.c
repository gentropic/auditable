/*
 * CMDLINE.C -- the words of the command language, and the verbs every
 * edition shares. STAR19 (1991) had the command line first, after AutoCAD's;
 * StarStereo 93's DOS engine took it over whole, so a script written for the
 * field runs on the desk too. Each edition adds its own verbs after these.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cmdline.h"
#include "data.h"
#include "net.h"
#ifndef FIELD_EDITION
#include "doc.h"
#include "lattice.h"
#endif
#include "export.h"

int cl_strict = 0;
int cl_refused = 0;
#define NO(t) (strcpy(msg, t), cl_refused = 1)          /* a line refused: the reason in msg */

static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int cl_is(const char *w, const char *name)
{
    size_t k = strlen(w), i;
    if (!k || k > strlen(name) || (cl_strict && k != strlen(name))) return 0;
    for (i = 0; i < k; i++) if (low((unsigned char)w[i]) != name[i]) return 0;
    return 1;
}

char *cl_word(char **p)
{
    char *s = *p, *w, *o;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s || *s == '#') { *p = s + strlen(s); return 0; }
    if (*s == '"') {                                     /* quoted: to the closing quote, "" a quote inside */
        w = o = ++s;
        while (*s && !(*s == '"' && s[1] != '"')) { if (*s == '"') s++; *o++ = *s++; }
        if (*s) s++;
        *o = 0;
        if (*s == ' ' || *s == '\t') s++;
        *p = s;
        return w;
    }
    w = s;
    while (*s && *s != ' ' && *s != '\t' && *s != '#') s++;
    if (*s == '#') *s = 0;                               /* (a comment straight after a word) */
    else if (*s) *s++ = 0;
    *p = s;
    return w;
}
char *cl_rest(char **p)
{
    char *s = *p, *e;
    int q = 0;
    while (*s == ' ' || *s == '\t') s++;
    for (e = s; *e && (q || *e != '#'); e++) if (*e == '"') q = !q;   /* to a # outside quotes */
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
    *e = 0;
    *p = e;
    return *s ? s : 0;
}

void cl_auto_circles(void) { if (show_gc < 0 || show_gc == 2) show_gc = nplanes && nplanes <= 60 ? 2 : -1; }

int cl_onoff(const char *w, int *v, int autov)
{
    if (!w) return 0;
    if (cl_is(w, "on")) *v = 1; else if (cl_is(w, "off")) *v = 0; else if (autov && cl_is(w, "auto")) { *v = -1; cl_auto_circles(); } else return 0;
    return 1;
}

#ifndef FIELD_EDITION
int cl_pipe_dot(const char *s)
{
    if (s[0] == '.') return 1;
    if (s[0] == 'o' && s[1] == 'k' && (!s[2] || s[2] == '\n' || s[2] == '\r')) return 1;
    return !strncmp(s, "error:", 6);
}
#endif
const char *cl_base(void)
{
    const char *b = strrchr(fname, '\\');
    if (!b) b = strrchr(fname, ':');
    return fname[0] ? (b ? b + 1 : fname) : nplanes + nlines ? "(untitled)" : "(no data)";
}

/* "045/30" (or 45,30) into a row; "30->090" is a line whatever came before (plunge, then trend) */
static int add_one(const char *t, int kind)
{
    char a[16], *sl;
    s32 a1, a2;
    long r;
    strncpy(a, t, sizeof a - 1); a[sizeof a - 1] = 0;
    if ((sl = strstr(a, "->")) != 0) {
        *sl = 0;
        if (!st_parse_deg(a, &a2) || !st_parse_deg(sl + 2, &a1)) return 0;
        kind = 1;
    } else {
        sl = strchr(a, '/'); if (!sl) sl = strchr(a, ',');
        if (!sl) return 0;
        *sl = 0;
        if (!st_parse_deg(a, &a1) || !st_parse_deg(sl + 1, &a2)) return 0;
    }
    r = data_insert(nrows - 1, kind);
    if (r < 0) return 0;
    data_set(r, a1, a2);
    return 1;
}

int cl_common(const char *w, char **p, char *msg)
{
    static const char *const V[] = { "add", "del", "save", "net", "poles", "circles", "stats", "contour", "eps", "pdf", "dxf", "hpgl",
#ifndef FIELD_EDITION
        "wmf",                                           /* (a Windows metafile: not in 1.9's EXPORT module) */
        "pdfa",                                          /* (an archival PDF -- after pdf, so pdf and pd stay the plain one) */
#endif
        "gcs", 0 };
    char *a;
    int k;
    for (k = 0; V[k] && !cl_is(w, V[k]); k++) ;
    if (!V[k]) return CL_NO;                             /* (the line untouched: the edition reads it) */
    a = cl_word(p);
    if (cl_is(w, "gcs")) {                               /* the version line: whole verbs from here on */
        if (!a || strcmp(a, "1")) { sprintf(msg, "this program speaks GCS 1, not \"%.10s\"", a ? a : ""); cl_refused = 1; return CL_DONE; }
        cl_strict = 1;
        return CL_DONE;
    }
    if (cl_is(w, "add")) {
        int kind = 0, k = 0, bad = 0;
        while (a) { if (cl_is(a, "l")) kind = 1; else if (cl_is(a, "p")) kind = 0; else if (add_one(a, kind)) k++; else bad++; a = cl_word(p); }
        data_refresh(); changed = 1; cl_auto_circles();
        sprintf(msg, "%d added: %ld planes, %ld lines", k, nplanes, nlines);
        if (bad) { sprintf(msg + strlen(msg), "; %d not an attitude (045/30, 30->090)", bad); cl_refused = 1; }
        return CL_DRAW;
    }
    if (cl_is(w, "del")) {
        long r = a ? atol(a) : 0;
        if (r < 1 || r > nrows) { NO("del N: a row of the list"); return CL_DONE; }
        data_delete(r - 1); data_refresh(); changed = 1;
        sprintf(msg, "row %ld deleted", r);
        return CL_DRAW;
    }
    if (cl_is(w, "save")) {
        if (!a) a = fname;
        if (!*a) { NO("save FILE"); return CL_DONE; }
#ifndef FIELD_EDITION
        {   char *x = cl_word(p);                        /* save FILE excel: ';' and decimal commas, for a pt-BR/EU spreadsheet */
            if (x && cl_is(x, "excel")) { if (!data_save_eu(a, msg)) cl_refused = 1; return CL_DRAW; } }
#endif
        if (!data_save(a, msg)) cl_refused = 1;
        return CL_DRAW;
    }
    if (cl_is(w, "net")) {
        if (a && cl_is(a, "wulff")) proj = ST_EQUAL_ANGLE; else if (a && cl_is(a, "schmidt")) proj = ST_EQUAL_AREA;
        else { NO("net schmidt | net wulff"); return CL_DONE; }
        cdirty = 1; return CL_DRAW;
    }
    if (cl_is(w, "poles")) { if (!cl_onoff(a, &show_data, 0)) NO("poles on|off"); return CL_DRAW; }
    if (cl_is(w, "circles")) { if (!cl_onoff(a, &show_gc, 1)) NO("circles on|off|auto"); return CL_DRAW; }
    if (cl_is(w, "stats")) { if (!cl_onoff(a, &show_stats, 0)) NO("stats on|off"); return CL_DRAW; }
    if (cl_is(w, "contour")) {
        if (a && cl_is(a, "kamb")) contour = 1; else if (a && (cl_is(a, "1%") || cl_is(a, "1"))) contour = 2;
#ifndef FIELD_EDITION
        else if (a && cl_is(a, "dihedra")) contour = 3;  /* (the faults' right dihedra: FAULT.H) */
        else if (a && cl_is(a, "modified")) contour = 4; /* (modified Kamb, Vollmer 1995) */
        else if (a && cl_is(a, "kernel")) contour = 5;   /* (kernel density, kappa cross-validated) */
        else if (a && cl_is(a, "kalsbeek")) contour = 6; /* (Kalsbeek 1963: hexagons of 1% on the equal-area net) */
        else if (a && cl_is(a, "levels")) {              /* contour levels L1 L2 L3 L4 | default */
            s32 v[4];
            int k;
            char *b = cl_word(p);
            if (b && cl_is(b, "default")) { cnt_custom = 0; return CL_DRAW; }
            for (k = 0; k < 4 && b; k++, b = cl_word(p)) if (!st_parse_deg(b, &v[k]) || v[k] <= 0) break;
            if (k < 4) { NO("contour levels L1 L2 L3 L4 (rising: sigma, per cent, or times uniform) | default"); return CL_DONE; }
            for (k = 1; k < 4; k++) if (v[k] <= v[k - 1]) { NO("contour levels: each above the one before"); return CL_DONE; }
            for (k = 0; k < 4; k++) cnt_lv[k] = v[k];
            cnt_custom = 1;
            return CL_DRAW;
        }
        else if (a && cl_is(a, "filled")) {              /* contour filled on | off */
            if (!cl_onoff(cl_word(p), &cnt_fill, 0)) NO("contour filled on | off");
            return CL_DRAW;
        }
        else if (a && cl_is(a, "grid")) {               /* contour grid lattice [NODES] | square: where the counts are made */
            char *b = cl_word(p), *c2 = b ? cl_word(p) : 0;
            if (b && cl_is(b, "square") && !c2) cnt_lattice = 0;
            else if (b && cl_is(b, "lattice") && (!c2 || (atol(c2) >= LAT_MIN && atol(c2) <= LAT_MAX))) cnt_lattice = c2 ? (int)atol(c2) : LAT_DEFAULT;
            else { NO("contour grid lattice [500..16000 nodes] | square"); return CL_DONE; }
            cdirty = 1; doc_counts_stale(); return CL_DRAW;
        }
#endif
        else if (a && cl_is(a, "off")) contour = 0;
#ifndef FIELD_EDITION
        else { NO("contour kamb | modified | kernel | 1% | kalsbeek | dihedra | off; contour levels ... | filled on|off | grid lattice|square"); return CL_DONE; }
#else
        else { NO("contour kamb | 1% | off"); return CL_DONE; }
#endif
        cdirty = 1; return CL_DRAW;
    }
#ifndef FIELD_EDITION
    if (cl_is(w, "eps") || cl_is(w, "pdf") || cl_is(w, "pdfa") || cl_is(w, "dxf") || cl_is(w, "hpgl") || cl_is(w, "wmf")) {
        int f = cl_is(w, "eps") ? EXP_EPS : (cl_is(w, "pdfa") && strlen(w) == 4) ? EXP_PDFA : cl_is(w, "pdf") ? EXP_PDF : cl_is(w, "dxf") ? EXP_DXF : cl_is(w, "wmf") ? EXP_WMF : EXP_HPGL;
#else
    if (cl_is(w, "eps") || cl_is(w, "pdf") || cl_is(w, "dxf") || cl_is(w, "hpgl")) {
        int f = cl_is(w, "eps") ? EXP_EPS : cl_is(w, "pdf") ? EXP_PDF : cl_is(w, "dxf") ? EXP_DXF : EXP_HPGL;
#endif
        if (!a) { sprintf(msg, "%s FILE", w); cl_refused = 1; return CL_DONE; }
        if (!net_export(a, f, cl_base(), msg)) cl_refused = 1;
        return CL_DONE;
    }
    return CL_NO;
}
