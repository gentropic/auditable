/*
 * GEOTOOL.C -- the geometry calculator behind both editions' menus: ten
 * questions of the desk, asked with typed attitudes (the same forms as the
 * table takes), answered in words, and the construction to draw.
 */
#include <stdio.h>
#include <string.h>
#include "geotool.h"
#include "entry.h"
#include "data.h"

const geotool_op GEOTOOL[NGEOTOOL] = {
    { "Angle between two lines", { "A line:", "Another:", 0 } },
    { "Angle between two planes", { "A plane:", "Another:", 0 } },
    { "Line where two planes meet", { "A plane:", "Another:", 0 } },
    { "Plane through two lines", { "A line:", "Another:", 0 } },
    { "True dip from two apparent dips", { "An apparent dip (line):", "Another:", 0 } },
    { "Apparent dip in a section", { "The plane:", "The section's trend:", 0 } },
    { "Line from a rake", { "The plane:", "Rake from the strike:", 0 } },
    { "Rake of a line in a plane", { "The plane:", "The line:", 0 } },
    { "Cone through three lines", { "A line:", "Another:", "And another:" } },
    { "Three points: the plane", { "East North Height:", "East North Height:", "East North Height:" } },
};

static int dir_of(const char *s, int conv, int kind, dvec *v)
{
    int k;
    s32 a1, a2;
    if (!att_parse(s, conv, kind, &k, &a1, &a2) || k != kind) return 0;
    if (k) st_line(a1, a2, v); else st_pole(a1, a2, v);
    return 1;
}
static int point_of(const char *s, long p[3])
{
    char t[96], *f[4];
    s32 v;
    int k;
    strncpy(t, s, sizeof t - 1); t[sizeof t - 1] = 0;
    if (data_split(t, f, 4) != 3) return 0;
    for (k = 0; k < 3; k++) { if (!parse_num(f[k], 2, &v)) return 0; p[k] = v; }
    return 1;
}
static void keep(overlay *ov, int *nov, int kind, const dvec *v, s32 half, const char *label)
{
    overlay *o = &ov[*nov];
    if (*nov >= 4) return;
    o->kind = (char)kind; o->d = *v; o->half = half; o->col = C_AXIS; o->dash = 0;
    strncpy(o->label, label, sizeof o->label - 1); o->label[sizeof o->label - 1] = 0;
    (*nov)++;
}

#define NEED(k, ok, w) do { if (!(ok)) { *bad = (k); *want = (w); return 0; } } while (0)
int geotool_run(int op, const char *const in[3], int conv, char *t, overlay ov[4], int *nov, int *bad, const char **want)
{
    static const char LINE[] = "a line (30->045)", PLANE[] = "a plane (045/30)", PT[] = "east north height";
    dvec a, b, c, r;
    s32 x, off, dd, dip;
    char s1[16], s2[16];
    int pl = op == 1 || op == 2 || op == 5 || op == 6 || op == 7;   /* the first input a plane? */
    *nov = 0; t[0] = 0;
    if (op < 9) NEED(0, dir_of(in[0], conv, pl ? 0 : 1, &a), pl ? PLANE : LINE);
    switch (op) {
    case 0: case 1:
        NEED(1, dir_of(in[1], conv, op ? 0 : 1, &b), op ? PLANE : LINE);
        x = geo_angle(&a, &b, 1); fval(s1, x); fval(s2, FIX(180) - x);
        sprintf(t, "The angle: %s (and %s the other way).", s1, s2);
        keep(ov, nov, op ? OV_PLANE : OV_LINE, &a, 0, "A"); keep(ov, nov, op ? OV_PLANE : OV_LINE, &b, 0, "B");
        break;
    case 2: case 3: case 4:
        NEED(1, dir_of(in[1], conv, op == 2 ? 0 : 1, &b), op == 2 ? PLANE : LINE);
        if (!(op == 2 ? geo_intersect(&a, &b, &r) : geo_plane2(&a, &b, &r))) { strcpy(t, "They are the same: no single answer."); break; }
        fatt(s1, &r, op != 2);
        sprintf(t, op == 2 ? "They meet in the line %s." : op == 3 ? "The plane through them: %s." : "The true dip: %s.", s1);
        if (op == 2) { keep(ov, nov, OV_PLANE, &a, 0, ""); keep(ov, nov, OV_PLANE, &b, 0, ""); keep(ov, nov, OV_LINE, &r, 0, "line"); }
        else { keep(ov, nov, OV_LINE, &a, 0, "1"); keep(ov, nov, OV_LINE, &b, 0, "2"); keep(ov, nov, OV_PLANE, &r, 0, ""); }
        break;
    case 5:
        NEED(1, st_parse_deg(in[1], &x), "a trend (045)");
        if (!geo_apparent(&a, deg_norm(x), &r)) { strcpy(t, "The section is the plane itself."); break; }
        { s32 tr, p; st_to_line(&r, &tr, &p); fval(s2, p); }
        fatt(s1, &r, 0);
        sprintf(t, "The apparent dip: %s (the line %s).", s2, s1);
        keep(ov, nov, OV_PLANE, &a, 0, ""); keep(ov, nov, OV_LINE, &r, 0, "apparent");
        break;
    case 6:
        NEED(1, st_parse_deg(in[1], &x) && x >= 0 && x <= FIX(180), "a rake, 0 to 180");
        st_to_plane(&a, &dd, &dip);
        geo_rake_line(dd, dip, x, &r);
        fatt(s1, &r, 0);
        sprintf(t, "The line: %s.", s1);
        keep(ov, nov, OV_PLANE, &a, 0, ""); keep(ov, nov, OV_LINE, &r, 0, "rake");
        break;
    case 7:
        NEED(1, dir_of(in[1], conv, 1, &b), LINE);
        st_to_plane(&a, &dd, &dip);
        x = geo_line_rake(dd, dip, &b, &off);
        fval(s1, x); fval(s2, off);
        if (off > FIX(2)) sprintf(t, "The rake: %s from the strike (right-hand rule) -- but the line is %s off the plane.", s1, s2);
        else sprintf(t, "The rake: %s from the strike (right-hand rule).", s1);
        keep(ov, nov, OV_PLANE, &a, 0, ""); keep(ov, nov, OV_LINE, &b, 0, "line");
        break;
    case 8:
        NEED(1, dir_of(in[1], conv, 1, &b), LINE);
        NEED(2, dir_of(in[2], conv, 1, &c), LINE);
        if (!geo_cone3(&a, &b, &c, &r, &x)) { strcpy(t, "Those three lie on a great circle, or two are the same."); break; }
        { dvec w = r; st_lower(&w); fatt(s1, &w, 0); }
        fval(s2, x);
        sprintf(t, "The cone's axis: %s, half-angle %s.", s1, s2);
        keep(ov, nov, OV_SMALL, &r, x, ""); keep(ov, nov, OV_LINE, &r, 0, "axis");
        break;
    default: {
        long p[3][3];
        NEED(0, point_of(in[0], p[0]), PT);
        NEED(1, point_of(in[1], p[1]), PT);
        NEED(2, point_of(in[2], p[2]), PT);
        if (!geo_three(p, &r)) { strcpy(t, "The three points are in a line."); break; }
        fatt(s1, &r, 1);
        sprintf(t, "The plane through them: %s.", s1);
        keep(ov, nov, OV_PLANE, &r, 0, "");
        break;
    }
    }
    return 1;
}
