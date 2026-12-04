/* DATATEST.C -- the data model's own columns, natively (test/datatest.mjs builds and runs it): typed columns read
   from a field log, quoted fields, the round trip through a save, numbers and dates as typed, columns and rows
   added and removed. Prints a line per check; exits 1 if any failed. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "data.h"
#include "expr.h"
#include "edit.h"
#include "entry.h"
#include "select.h"
#include "doc.h"
#include "ssd.h"
#include "ocdata.h"
#include "layerops.h"
#include "geotool.h"
#include "statdata.h"
#include "net.h"
#include "lattice.h"
#include "report.h"

static int fails = 0;
/* a direction read as a plane (pole) or a line, near enough (tol in hundredths of a degree) to want */
static long dabs(s32 a, s32 b) { s32 d = deg_norm(a - b); if (d > FIX(180)) d = FIX(360) - d; return (long)d; }
static int plane_is(const dvec *p, long dd100, long dip100, long tol100)
{
    s32 dd, dip;
    st_to_plane(p, &dd, &dip);
    return dabs(dd, (s32)(dd100 * 16384L / 25)) <= tol100 * 16384L / 25 && dabs(dip, (s32)(dip100 * 16384L / 25)) <= tol100 * 16384L / 25;
}
static int line_is(const dvec *p, long tr100, long pl100, long tol100)
{
    s32 tr, pl;
    st_to_line(p, &tr, &pl);
    return dabs(tr, (s32)(tr100 * 16384L / 25)) <= tol100 * 16384L / 25 && dabs(pl, (s32)(pl100 * 16384L / 25)) <= tol100 * 16384L / 25;
}
static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }
static int cell_is(long r, int c, const char *want) { char t[64]; cell_text(t, sizeof t, &rows[r], c); return !strcmp(t, want); }
static int col_named(const char *name) { int c; for (c = 0; c < ncols; c++) if (!strcmp(cols[c].name, name)) return c; return -1; }
/* an attitude typed: understood as kind wk with whole degrees w1/w2 -- or refused, when w1 is -1 */
static int att_is(const char *s, int conv, int kind, int wk, long w1, long w2)
{
    int k;
    s32 a, b;
    if (!att_parse(s, conv, kind, &k, &a, &b)) return w1 < 0;
    return w1 >= 0 && k == wk && a == (s32)(w1 << 16) && b == (s32)(w2 << 16);
}

int main(int argc, char **argv)
{
    char m[200];
    s32 v;
    int c, cs, cd, cdt, cn;
    FILE *f;
    data_state a, b;
    const char *in = argc > 1 ? argv[1] : "log.csv", *out = argc > 2 ? argv[2] : "saved.csv";

    cnt_lattice = 0;                                     /* (the weighted counts below are checked on the square grid's nodes) */
    f = fopen(in, "w");
    fputs("type,dip_dir_or_trend,dip_or_plunge,label,station,depth,date,notes,empty\n", f);
    fputs("plane,045,30,a,ST1,12.5,2026-11-28,\"wet, mossy\",\n", f);
    fputs("line,200,40,b,ST2,7,28/11/2026,\"say \"\"hi\"\"\",\n", f);
    fputs("plane,120,60,c,ST3,-0.25,1.2.91,plain,\n", f);
    fclose(f);

    /* reading: four columns of the dataset's own (plus an empty one), typed by what is in them */
    check(data_load(in, -1, m) == 1, "a field log with extra columns reads");
    check(nrows == 3 && nplanes == 2 && nlines == 1, "three rows, two planes and a line");
    cs = col_named("station"); cd = col_named("depth"); cdt = col_named("date"); cn = col_named("notes");
    check(ncols == 5 && cs >= 0 && cd >= 0 && cdt >= 0 && cn >= 0, "station, depth, date, notes, empty become columns");
    check(cols[cs].type == CT_TEXT && cols[cd].type == CT_NUM && cols[cdt].type == CT_DATE && cols[cn].type == CT_TEXT, "typed: text, number, date, text");
    check(cols[cd].dec == 2 && rows[0].x[cd].v == 1250 && rows[1].x[cd].v == 700 && rows[2].x[cd].v == -25, "depth in the most precise value's decimals: 12.50 7.00 -0.25");
    check(rows[0].x[cdt].v == 20261128 && rows[1].x[cdt].v == 20261128 && rows[2].x[cdt].v == 19910201, "dates: ISO, day-first, two-digit year");
    check(cell_is(0, cn, "wet, mossy") && cell_is(1, cn, "say \"hi\""), "quoted fields: the comma and the doubled quote");
    check(cell_is(0, cd, "12.50") && cell_is(2, cd, "-0.25") && cell_is(1, cdt, "2026-11-28"), "shown: 12.50, -0.25, 2026-11-28");
    check(cols[col_named("empty")].type == CT_TEXT && cell_is(0, col_named("empty"), ""), "an empty column stays text, empty");
    check(!strcmp(rows[0].label, "a") && !strcmp(rows[2].label, "c"), "labels");

    /* the round trip */
    check(data_save(out, m) == 1, "saves");
    data_new();
    check(nrows == 0 && ncols == 0, "a new dataset: nothing");
    check(data_load(out, -1, m) == 1 && nrows == 3 && ncols == 5, "the saved file reads back: 3 rows, 5 columns");
    cd = col_named("depth"); cn = col_named("notes"); cdt = col_named("date");
    check(cols[cd].type == CT_NUM && rows[2].x[cd].v == -25 && cell_is(1, cn, "say \"hi\"") && rows[2].x[cdt].v == 19910201, "... with the same values and types");

    /* typing into cells */
    check(cell_put(&rows[0], cd, "3.456") && rows[0].x[cd].v == 346, "a number typed with more decimals: rounded (3.46)");
    check(!cell_put(&rows[0], cd, "deep") && rows[0].x[cd].v == 346, "text into a number column: refused, the value kept");
    check(cell_put(&rows[0], cd, "") && rows[0].x[cd].v == NOVAL && cell_is(0, cd, ""), "empty clears it");
    check(!cell_put(&rows[0], cdt, "2026-13-01") && cell_put(&rows[0], cdt, "1/2/2026") && rows[0].x[cdt].v == 20260201, "dates checked: no month 13; 1/2/2026 is 1 February");

    /* parsing on its own */
    check(parse_num("7500000.25", 2, &v) && v == 750000025L, "a UTM northing in hundredths fits");
    check(!parse_num("1e5", 0, &v) && !parse_num("", 0, &v) && !parse_num("3000000000", 0, &v), "not numbers: 1e5, nothing, too big");
    check(parse_num("12,5", 1, &v) && v == 125, "a decimal comma");
    check(num_decimals("-3.140") == 3 && num_decimals("12") == 0 && num_decimals("1.2.3") == -1, "decimals counted");
    {   /* thousands separators: the column kept as text and named, the dates beside it still dates */
        const char *tp = argc > 1 ? argv[1] : "TH.CSV";
        static char thp[300];
        data_state keep;
        char *sl;
        strcpy(thp, tp); sl = strrchr(thp, '/'); if (!sl) sl = strrchr(thp, '\\'); strcpy(sl ? sl + 1 : thp, "TH.CSV");
        if ((f = fopen(thp, "w")) != 0) {
            fputs("dipdir;dip;north;when;east\n120;35;7.123.456,78;28.11.1991;1.234\n130;40;7.200.000;29.11.1991;2,5\n", f);
            fclose(f);
        }
        data_take(&keep);
        check(data_load(thp, -1, m) == 1 && strstr(m, "north has thousands separators (7.123.456,78): text, not numbers") &&
              cols[col_named("north")].type == CT_TEXT && cols[col_named("when")].type == CT_DATE && cols[col_named("east")].type == CT_NUM,
              "thousands separators: the column named, kept as text; a date and plain numbers beside it read as before");
        data_give(&keep);
    }

    /* columns and rows, added and removed: every row keeps ncols cells */
    check(col_add(1, "set", CT_NUM, 0) && ncols == 6 && !strcmp(cols[1].name, "set") && rows[2].x[1].v == NOVAL, "a column added in the middle: empty in every row");
    check(cell_is(1, col_named("notes"), "say \"hi\""), "... the columns after it moved along");
    c = (int)data_insert(0, 1);
    check(c == 1 && nrows == 4 && rows[1].x && rows[1].x[col_named("notes")].s == 0 && rows[1].x[1].v == NOVAL, "a row inserted: its cells empty");
    data_delete(1);
    check(nrows == 3 && cell_is(1, col_named("notes"), "say \"hi\""), "... and deleted");
    col_delete(col_named("notes"));
    check(ncols == 5 && col_named("notes") < 0 && cell_is(0, col_named("station"), "ST1"), "a column deleted");
    while (ncols) col_delete(0);
    check(ncols == 0 && rows[0].x == 0 && cols == 0, "all columns gone: rows hold no cells");

    /* datasets taken and given: the columns go with them */
    data_load(in, -1, m);
    memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
    data_take(&a);
    check(ncols == 0 && nrows == 0 && a.ncols == 5 && a.nrows == 3, "taken: the columns go with the dataset");
    data_load(out, -1, m);
    data_take(&b);
    data_give(&a);
    check(ncols == 5 && nrows == 3 && cell_is(0, col_named("notes"), "wet, mossy"), "given back: the same columns");
    data_free(&b);
    check(b.rows == 0 && b.cols == 0, "a dataset freed");

    /* wuffle's own log: its strike is derived from the dip direction, so it isn't kept; its other columns are */
    f = fopen(in, "w");
    fputs("type,dip_dir_or_trend,dip_or_plunge,strike,timestamp,lat,lon\n", f);
    fputs("plane,045,30,315,2026-11-28T10:00:00Z,-30.0346,-51.2177\n", f);
    fclose(f);
    check(data_load(in, -1, m) == 1 && nrows == 1 && rows[0].a1 == (45L << 16), "a wuffle log reads");
    check(col_named("strike") < 0 && col_named("timestamp") >= 0 && cols[col_named("lat")].type == CT_NUM && cols[col_named("lat")].dec == 4, "its strike dropped (derived), timestamp and lat/lon kept");

    /* ---- undo and redo (edit.c) ---- */
    data_load(out, -1, m);                                   /* 3 rows: a b c; station depth date notes empty */
    cd = col_named("depth"); cn = col_named("notes"); cdt = col_named("date");
    check(!ed_undo(0) && !ed_undo_name()[0], "a file just read: nothing to undo");

    ed_begin("delete 2 rows"); ed_delete(0); ed_delete(0); ed_end();
    check(nrows == 1 && !strcmp(rows[0].label, "c") && !strcmp(ed_undo_name(), "delete 2 rows"), "two rows deleted as one step, named");
    check(ed_undo(m) && !strcmp(m, "delete 2 rows") && nrows == 3, "undone: three rows again");
    check(!strcmp(rows[0].label, "a") && !strcmp(rows[1].label, "b") && rows[1].kind == 1 && rows[0].a1 == (45L << 16), "... in their places, kinds and attitudes back");
    check(cell_is(0, cn, "wet, mossy") && rows[0].x[cd].v == 1250 && rows[1].x[cdt].v == 20261128 && cell_is(1, cn, "say \"hi\""), "... with their cells");
    check(nplanes == 2 && nlines == 1, "... and counted again");
    check(ed_redo(m) && nrows == 1 && !strcmp(rows[0].label, "c"), "redone");
    ed_undo(0);

    check(ed_cell(0, cd, "9.999") && rows[0].x[cd].v == 1000, "a cell edited (9.999 in hundredths: 10.00)");
    check(!ed_cell(0, cd, "deep") && !strcmp(ed_undo_name(), "edit cell"), "a refused edit isn't a step");
    check(ed_undo(0) && rows[0].x[cd].v == 1250, "undone: 12.50");
    check(ed_redo(0) && rows[0].x[cd].v == 1000, "redone: 10.00");
    ed_undo(0);

    ed_attitude(1, 0, 10L << 16, 80L << 16);
    check(rows[1].kind == 0 && nplanes == 3 && nlines == 0, "a line made a plane, 010/80");
    check(ed_undo(0) && rows[1].kind == 1 && rows[1].a1 == (200L << 16) && rows[1].a2 == (40L << 16) && nlines == 1, "undone: the line 200/40");

    ed_label(2, "renamed");
    check(ed_undo(0) && !strcmp(rows[2].label, "c"), "a label, undone");

    c = cn;
    ed_col_delete(c);
    check(col_named("notes") < 0 && ncols == 4, "a column deleted");
    check(ed_undo(0) && col_named("notes") == c && cell_is(0, c, "wet, mossy") && cell_is(1, c, "say \"hi\"") && cols[c].type == CT_TEXT, "undone: back in its place, every cell");
    ed_col_delete(cd);
    check(ed_undo(0) && col_named("depth") == cd && cols[cd].type == CT_NUM && cols[cd].dec == 2 && rows[2].x[cd].v == -25, "a number column too, decimals kept");

    check(ed_col_add(0, "set", CT_NUM, 0) && !strcmp(cols[0].name, "set") && ncols == 6, "a column added at the front");
    check(ed_undo(0) && ncols == 5 && strcmp(cols[0].name, "set"), "undone");
    ed_col_rename(col_named("station"), "stn");
    check(col_named("stn") >= 0 && ed_undo(0) && col_named("station") >= 0 && col_named("stn") < 0, "a column renamed, undone");

    c = (int)ed_insert(0, 1);
    check(c == 1 && nrows == 4 && ed_undo(0) && nrows == 3 && !strcmp(rows[1].label, "b"), "a row inserted, undone");

    ed_label(0, "x");
    ed_undo(0);
    ed_label(0, "y");
    check(!ed_redo(0) && !strcmp(rows[0].label, "y"), "a new change after an undo: nothing left to redo");
    ed_undo(0);

    for (c = 0; c < ED_STEPS + 5; c++) { sprintf(m, "%d", c); ed_label(0, m); }
    for (c = 0; ed_undo(0); c++) ;
    check(c == ED_STEPS && !strcmp(rows[0].label, "4"), "the history keeps the last 100 steps");

    memset(&a, 0, sizeof a);
    ed_label(0, "mine");
    data_take(&a);                                           /* another dataset, with its own history */
    data_load(in, -1, m);
    check(!ed_undo(0), "another dataset: its own (empty) history");
    data_new();
    data_give(&a);
    check(!strcmp(rows[0].label, "mine") && ed_undo(0) && strcmp(rows[0].label, "mine"), "given back: its history came along");

    /* ---- attitudes as typed (entry.c) ---- */
    check(att_is("045/30", CONV_DIPDIR, 0, 0, 45, 30) && att_is("045 30", CONV_DIPDIR, 0, 0, 45, 30) && att_is("045;30", CONV_DIPDIR, 0, 0, 45, 30), "045/30, 045 30, 045;30: dip direction/dip");
    check(att_is("045,30", CONV_DIPDIR, 0, 0, 45, 30), "045,30: a lone comma separates");
    check(att_is("045/30", CONV_RHR, 0, 0, 135, 30), "... or a right-hand-rule strike, by the dataset's convention");
    check(att_is("135/30SW", CONV_DIPDIR, 0, 0, 225, 30) && att_is("135/30NE", CONV_DIPDIR, 0, 0, 45, 30), "135/30SW, 135/30NE: the dip's quadrant picks the side");
    check(att_is("N45E 30SE", CONV_DIPDIR, 0, 0, 135, 30) && att_is("N45W 60NE", CONV_DIPDIR, 0, 0, 45, 60) && att_is("S30W/20NW", CONV_DIPDIR, 0, 0, 300, 20), "N45E 30SE, N45W 60NE, S30W/20NW: quadrant strikes");
    check(att_is("n45e 30se", CONV_DIPDIR, 0, 0, 135, 30), "... in any case");
    check(att_is("N45E 30", CONV_DIPDIR, 0, 0, 135, 30), "N45E 30: no dip quadrant, the right-hand rule");
    check(att_is("30->045", CONV_DIPDIR, 0, 1, 45, 30) && att_is("30>045", CONV_DIPDIR, 0, 1, 45, 30) && att_is("30\xE2\x86\x92" "045", CONV_DIPDIR, 0, 1, 45, 30), "30->045, 30>045, 30(arrow)045: plunge to trend, a line");
    check(att_is("200/40", CONV_DIPDIR, 1, 1, 200, 40) && att_is("S30E/20", CONV_DIPDIR, 1, 1, 150, 20), "lines: 200/40, a quadrant trend S30E/20");
    check(att_is("200/40", CONV_RHR, 1, 1, 200, 40), "a line's trend isn't a strike, whatever the convention");
    {   int k; s32 a, b, want;
        st_parse_deg("45.5", &want);
        check(att_parse("45,5/30", CONV_DIPDIR, 0, &k, &a, &b) && a == want && b == (30L << 16), "45,5/30: with a slash there, the comma is a decimal one"); }
    check(att_is("045/95", 0, 0, 0, -1, 0) && att_is("400/30", 0, 0, 0, -1, 0) && att_is("045", 0, 0, 0, -1, 0) && att_is("45/30/10", 0, 0, 0, -1, 0) && att_is("abc", 0, 0, 0, -1, 0), "refused: a dip over 90, over 360, one number, three, words");
    check(att_is("N0E 30E", 0, 0, 0, 90, 30) && att_is("N0E 30N", 0, 0, 0, -1, 0), "a quadrant along the strike says no side: refused");
    check(att_is("N95E 30SE", 0, 0, 0, -1, 0) && att_is("30SE/045", 0, 0, 0, -1, 0), "refused: a quadrant bearing past 90, a quadrant on the first number");

    /* ---- selections (select.c) ---- */
    data_load(out, -1, m);                    /* a: plane 45/30, depth 12.50 | b: line 200/40 | c: plane 120/60, notes "plain" */
    {   long k;
        dvec ax;
        canvas cv;
        int px, py, lx[4], ly[4];
        check(sel_expr("dip > 50", SEL_SET, &k, m) && k == 1 && (rows[2].flags & ROW_SEL), "dip > 50: c");
        check(sel_expr("type = line", SEL_SET, &k, m) && k == 1 && (rows[1].flags & ROW_SEL), "type = line: b");
        check(sel_expr("depth >= 12.5 or label = C", SEL_SET, &k, m) && k == 2 && (rows[0].flags & ROW_SEL) && (rows[2].flags & ROW_SEL), "a number column, or a label (any case)");
        check(sel_expr("not (dipdir >= 90 and dipdir < 180)", SEL_SET, &k, m) && k == 2 && !(rows[2].flags & ROW_SEL), "not ( ... and ... )");
        check(sel_expr("notes = \"wet, mossy\"", SEL_SET, &k, m) && k == 1 && (rows[0].flags & ROW_SEL), "a quoted text with a comma");
        check(sel_expr("empty = \"\"", SEL_SET, &k, m) && k == 3, "an empty column: = \"\" matches every row");
        check(sel_expr("date >= 2026-11-29", SEL_SET, &k, m) && k == 0 && sel_expr("date >= 2026-11-28", SEL_SET, &k, m) && k == 2, "dates compared as dates");
        sel_expr("type = line", SEL_SET, &k, m);
        check(sel_expr("dip > 50", SEL_ADD, &k, m) && k == 2 && sel_expr("type = plane", SEL_SUB, &k, m) && k == 1 && (rows[1].flags & ROW_SEL), "added to, then taken from");
        check(!sel_expr("dip >", SEL_SET, &k, m) && m[0] && !sel_expr("nosuch = 3", SEL_SET, &k, m) && strstr(m, "nosuch") && !sel_expr("depth = deep", SEL_SET, &k, m), "refused with a reason: no value, no column, not a number");
        check(sel_count() == 1, "... and a refused expression leaves the selection as it was");

        st_pole(45L << 16, 30L << 16, &ax);
        check(sel_cone(&ax, 1L << 16, SEL_SET) == 1 && (rows[0].flags & ROW_SEL), "a cone of 1 degree round a's own pole: a");
        ax.e = ax.n = 0; ax.u = FRAC_ONE;
        check(sel_band(&ax, 35L << 16, SEL_SET) == 1 && (rows[2].flags & ROW_SEL), "a band of 35 degrees along the horizontal: c's pole only (plunge 30)");

        memset(&cv, 0, sizeof cv); cv.cx = 200; cv.cy = 200; cv.r = 180;
        net_dot(&cv, &rows[0].d, &px, &py);
        lx[0] = px - 5; ly[0] = py - 5; lx[1] = px + 5; ly[1] = py - 5; lx[2] = px + 5; ly[2] = py + 5; lx[3] = px - 5; ly[3] = py + 5;
        check(sel_lasso(&cv, lx, ly, 4, SEL_SET) == 1 && (rows[0].flags & ROW_SEL), "a lasso round a's point: a");
        net_dot(&cv, &rows[2].d, &px, &py);
        check(sel_pick(&cv, px + 2, py - 1, 6, SEL_SET) == 2 && sel_count() == 1 && (rows[2].flags & ROW_SEL), "a click by c's point picks c");
        check(sel_pick(&cv, 0, 0, 6, SEL_ADD) == -1 && sel_count() == 1, "a click on nothing: nothing changes");
        sel_all(); check(sel_count() == 3, "all"); sel_invert(); check(sel_count() == 0, "inverted: none");

        /* what is done with a selection */
        sel_expr("type = plane", SEL_SET, &k, m);
        check(sel_delete() == 2 && nrows == 1 && rows[0].kind == 1 && !strcmp(ed_undo_name(), "delete 2 rows"), "the selected rows deleted, one step");
        check(ed_undo(0) && nrows == 3 && sel_count() == 2, "... undone: back, still selected");
        doc_clear();
        check(doc_add(out, -1, m) && nlayers == 1, "a document of one dataset");
        sel_expr("dip > 35", SEL_SET, &k, m);                /* b (40) and c (60) */
        check(sel_to_layer("steep") == 2 && nlayers == 2 && active == 1 && nrows == 2 && !strcmp(ds_name[1], "steep"), "the selection copied to a new layer, now active");
        check(ncols == 5 && !strcmp(rows[0].label, "b") && rows[1].a2 == (60L << 16) && cell_is(1, col_named("notes"), "plain") && cell_is(0, col_named("station"), "ST2"), "... with its columns and their values");
        doc_select(0);
        check(nrows == 3 && ncols == 5, "the first dataset untouched");
        doc_clear();
    }

    /* ---- the document (ssd.c) ---- */
    {   char doc[300];
        sprintf(doc, "%s.ssd", out);
        doc_clear();
        check(doc_add(out, -1, m) && doc_add(in, -1, m) && nlayers == 2, "a document of two datasets");
        layers[0].contour = 1; layers[0].stats = 1;
        layers[1].pcol = C_L1 + 3; layers[1].gcol = layers[1].pcol; layers[1].circles = 1; layers[1].visible = 0; layers[1].intext = 0;
        doc_select(1); data_conv = 1;
        proj = ST_EQUAL_ANGLE;
        check(ssd_save(doc, m) && !changed, "saved as a document");
        doc_clear(); proj = ST_EQUAL_AREA;
        check(ssd_load(doc, m) && nlayers == 2 && ndocs == 2, "opened again: two datasets");
        check(proj == ST_EQUAL_ANGLE, "... the projection");
        check(layers[0].contour == 1 && layers[0].stats == 1 && layers[0].visible && layers[0].circles == -1, "... the first layer's settings");
        check(layers[1].pcol == C_L1 + 3 && layers[1].gcol == layers[1].pcol && layers[1].circles == 1 && !layers[1].visible, "... the second's");
        check(layers[0].intext && !layers[1].intext, "... statistics in the net's text: the first's there, the second left out");
        doc_select(layers[0].ds);
        check(nrows == 3 && ncols == 5 && cell_is(0, col_named("notes"), "wet, mossy") && cell_is(2, col_named("depth"), "-0.25") && !data_conv, "... the first's rows and columns, its convention");
        check(!strcmp(ds_name[layers[0].ds], "saved.csv") && strstr(fname, "saved.csv") != 0, "... its name and where it came from");
        doc_select(layers[1].ds);
        check(nrows == 1 && data_conv == 1 && col_named("lat") >= 0 && cols[col_named("lat")].type == CT_NUM, "... the second's, convention strike");
        check(!ssd_load(out, m) && nlayers == 2, "a CSV isn't a document: refused, the document kept");
        doc_clear();
    }

    /* ---- GeoEAS ---- */
    f = fopen(in, "w");
    fputs("Quarry wall, station 14\n3\nDip direction\nDip\nSet\n045 30 1\n120 60 2\n", f);
    fclose(f);
    check(data_load(in, -1, m) && nrows == 2 && rows[1].a1 == (120L << 16) && col_named("Set") >= 0 && cols[col_named("Set")].type == CT_NUM, "GeoEAS: title, variables, names, rows");
    {   char names[MAXCOL][CNAME];
        check(data_header(in, names, MAXCOL) == 3 && !strcmp(names[2], "Set"), "... and its names offered for mapping"); }
    f = fopen(in, "w");
    fputs("az,inclination,where\n100,20,here\n", f);
    fclose(f);
    check(data_load(in, -1, m) && nrows == 1 && rows[0].a1 == (100L << 16) && rows[0].a2 == (20L << 16), "more header names: az, inclination");
    f = fopen(in, "w");
    fputs("A,B,C,D\nx,135,30,y\n", f);
    fclose(f);
    {   int map[6] = { 1, 2, -1, 0, 1, 0 };            /* B is a strike (right-hand rule), C the dip, A the label */
        check(data_load(in, -1, m) && nrows == 0 && skipped == 1, "columns it can't place: nothing read");
        check(data_load_map(in, -1, map, m) && nrows == 1 && rows[0].a1 == (225L << 16) && !strcmp(rows[0].label, "x") && col_named("D") >= 0, "... read again with the columns chosen by hand"); }

    /* oriented core: alpha/beta(/gamma) in a hole -> an attitude */
    {
        dvec p, q, l;
        int k, ok;
        check(oc_plane(FIX(225), FIX(45), FIX(60), FIX(320), OC_BOTTOM, &p) && plane_is(&p, 2500, 7003, 5), "core: hole 225/45, alpha 60 beta 320 -> 025.0/70.0 (structr)");
        check(oc_plane(FIX(225), FIX(45), FIX(45), FIX(220), OC_BOTTOM, &p) && plane_is(&p, 32943, 2799, 5), "core: hole 225/45, alpha 45 beta 220 -> 329.4/28.0 (structr)");
        check(oc_plane(FIX(225), FIX(45), FIX(90), FIX(17), OC_BOTTOM, &p) && plane_is(&p, 4500, 4500, 5), "core: alpha 90 -> the plane square to the hole, whatever beta");
        check(oc_plane(FIX(0), FIX(90), FIX(45), FIX(0), OC_BOTTOM, &p) && plane_is(&p, 0, 4500, 5), "core: a vertical hole, beta from North: alpha 45 beta 0 -> 000/45");
        check(oc_plane(FIX(0), FIX(90), FIX(45), FIX(90), OC_BOTTOM, &p) && plane_is(&p, 9000, 4500, 5), "core: ... beta 90 (clockwise looking down) -> 090/45");
        check(oc_line(FIX(0), FIX(90), FIX(45), FIX(0), FIX(0), OC_BOTTOM, &l) && line_is(&l, 0, 4500, 5), "core: gamma 0 -> the dip line, 000/45");
        check(oc_line(FIX(0), FIX(90), FIX(45), FIX(0), FIX(90), OC_BOTTOM, &l) && (line_is(&l, 27000, 0, 5) || line_is(&l, 9000, 0, 5)), "core: gamma 90 -> the strike, horizontal");
        check(oc_line(FIX(0), FIX(90), FIX(45), FIX(0), FIX(45), OC_BOTTOM, &l) && line_is(&l, 30526, 3000, 5), "core: gamma 45, clockwise from below -> 305.3/30, on the west side");
        check(oc_plane(FIX(225), FIX(45), FIX(60), FIX(140), OC_TOP, &q) && plane_is(&q, 2500, 7003, 5), "core: from the top line, beta - 180 -> the same plane");
        check(oc_plane(FIX(0), -FIX(30), FIX(90), FIX(0), OC_BOTTOM, &p) && plane_is(&p, 0, 6000, 5), "core: an upward hole 000/-30, alpha 90 -> 000/60");
        check(!oc_plane(FIX(225), FIX(45), FIX(95), FIX(0), OC_BOTTOM, &p) && !oc_plane(FIX(225), FIX(45), FIX(30), FIX(400), OC_BOTTOM, &p), "core: alpha 95 or beta 400: refused");
        for (ok = 1, k = 0; k < 36; k++) {               /* lines lie in their planes */
            s32 az = FIX(k * 37 % 360), pl = FIX(20 + k * 7 % 70), al = FIX(5 + k * 11 % 80), be = FIX(k * 53 % 360), ga = FIX(k * 29 % 180 - 90);
            if (!oc_plane(az, pl, al, be, OC_BOTTOM, &p) || !oc_line(az, pl, al, be, ga, OC_BOTTOM, &l)) ok = 0;
            else if (st_dot(&p, &l) > FRAC_ONE / 2000 || st_dot(&p, &l) < -FRAC_ONE / 2000) ok = 0;
        }
        check(ok, "core: 36 holes, every gamma line lies in its plane");
    }

    /* a core log and a survey: the log read as rows waiting for their attitudes, the converted planes a new layer */
    {
        oc_spec sp;
        s32 az, pl;
        long made;
        int la, lb, lg, lh, ld;
        doc_clear();
        f = fopen("survey.csv", "w");
        fputs("Hole,Depth,Azimuth,Dip\nDH1,0,225,-45\nDH1,100,225,-45\nDH2,0,0,-90\ndh3,0,0,-60\nDH3,100,90,-60\n", f);
        fclose(f);
        f = fopen("corelog.csv", "w");
        fputs("hole,depth,alpha,beta,gamma,notes\nDH1,10,60,320,,a\nDH1,50,45,220,20,b\nDH2,5,45,0,,c\nDH1,60,,100,,no alpha\nDH9,10,45,0,,no survey\n", f);
        fclose(f);
        check(sv_load("survey.csv", m) && sv_stations() == 5 && sv_holes() == 3 && sv_down_negative(), "survey: 5 stations, 3 holes, dips down negative");
        check(sv_at("DH1", 5000, &az, &pl) && dabs(az, FIX(225)) < 66 && dabs(pl, FIX(45)) < 66, "survey: DH1 at 50 m is 225/45");
        check(sv_at("DH3", 5000, &az, &pl) && dabs(az, FIX(45)) < 660 && dabs(pl, (s32)(6779L * 16384 / 25)) < 660, "survey: DH3 halfway, turning evenly: 045/67.8 (the name case-blind)");
        check(sv_at("DH3", 99999, &az, &pl) && dabs(az, FIX(90)) < 66 && !sv_at("DH9", 100, &az, &pl), "survey: below the last station it holds; DH9 isn't there");
        check(doc_add("corelog.csv", -1, m) && nrows == 5 && n == 0 && ncols == 6, "a core log reads: 5 rows, 6 columns of its own, no attitudes yet");
        la = col_named("alpha"); lb = col_named("beta"); lg = col_named("gamma"); lh = col_named("hole"); ld = col_named("depth");
        memset(&sp, 0, sizeof sp);
        sp.alpha = la; sp.beta = lb; sp.gamma = lg; sp.ref = OC_BOTTOM; sp.src = OC_SURVEY; sp.hole = lh; sp.depth = ld;
        made = oc_to_layer(&sp, "core planes", m);
        check(made == 3 && ndocs == 2 && nplanes == 3 && ncols == 6, "converted: 3 planes, a new layer of them with the log's columns");
        check(strstr(m, "from 5 rows") && strstr(m, "1 without alpha/beta") && strstr(m, "1 without the hole's direction"), "... and it says what it left out, of how many");
        check(plane_is(&rows[0].d, 2500, 7003, 5) && plane_is(&rows[1].d, 32943, 2799, 5) && plane_is(&rows[2].d, 0, 4500, 5), "... 025/70, 329.4/28.0, 000/45");
        check(cell_is(1, col_named("notes"), "b") && cell_is(2, col_named("hole"), "DH2"), "... each with its own notes and hole");
        doc_select(0);
        sp.lines = 1;
        made = oc_to_layer(&sp, "core lines", m);
        check(made == 1 && nlines == 1 && strstr(m, "without gamma"), "lines: only the row with a gamma, a third layer");
        doc_select(0);
        sp.lines = 0; sp.src = OC_CONST; sp.azi = FIX(225); sp.plunge = FIX(45);
        check(oc_to_layer(&sp, "straight", m) == 4 && plane_is(&rows[0].d, 2500, 7003, 5), "a straight hole typed once: every row with alpha/beta");
        doc_clear();
        sv_clear();
    }

    /* geometry, rotations, folds -- answers worked by hand */
    {
        dvec a, b, c, l, p, q;
        s32 r, off, half;
        long pts[3][3] = { { 50000000L, 750000000L, 100000L }, { 50010000L, 750000000L, 100000L }, { 50000000L, 750010000L, 100000L - 5774L } };
        geo_fold F;
        dvec poles[6];
        static const int th[6] = { -50, -45, -40, 40, 45, 50 };
        int k;
        st_line(0, 0, &a); st_line(FIX(90), 0, &b);
        check(dabs(geo_angle(&a, &b, 0), FIX(90)) < 20, "geometry: the angle between 000/00 and 090/00 is 90");
        st_pole(0, FIX(45), &p); st_pole(FIX(90), FIX(45), &q);
        check(geo_intersect(&p, &q, &l) && line_is(&l, 4500, 3526, 3), "geometry: planes 000/45 and 090/45 meet in 045/35.3");
        st_line(FIX(90), FIX(30), &b);
        check(geo_plane2(&a, &b, &p) && plane_is(&p, 9000, 3000, 3), "geometry: the plane through 000/00 and 090/30 is 090/30");
        st_pole(FIX(90), FIX(30), &p);
        check(geo_apparent(&p, FIX(45), &l) && line_is(&l, 4500, 2221, 3), "geometry: 090/30 in a section trending 045 dips 22.2 (tan 30 cos 45)");
        geo_rake_line(FIX(90), FIX(30), FIX(90), &l);
        check(line_is(&l, 9000, 3000, 3), "geometry: rake 90 is the dip line");
        geo_rake_line(FIX(90), FIX(30), 0, &l);
        check(line_is(&l, 0, 0, 3) || line_is(&l, 18000, 0, 3), "geometry: rake 0 is the strike (000, right-hand rule)");
        geo_rake_line(FIX(90), FIX(30), FIX(30), &l);
        r = geo_line_rake(FIX(90), FIX(30), &l, &off);
        check(dabs(r, FIX(30)) < 40 && off < 40, "geometry: rake 30 and back, in the plane");
        check(geo_three(pts, &p) && plane_is(&p, 0, 3000, 3), "geometry: three points in cm at UTM size, 57.74 m down in 100 m north -> 000/30");
        st_line(0, FIX(60), &a); st_line(FIX(120), FIX(60), &b); st_line(FIX(240), FIX(60), &c);
        check(geo_cone3(&a, &b, &c, &l, &half) && l.u < -FRAC_ONE + (FRAC_ONE >> 12) && dabs(half, FIX(30)) < 20, "geometry: the cone through three lines plunging 60 is vertical, 30 wide");
        st_line(0, 0, &a); st_line(0, FIX(90), &b);
        geo_rotate(&a, &b, FIX(90), &l);
        check((line_is(&l, 9000, 0, 3) || line_is(&l, 27000, 0, 3)) && l.e > 0, "rotation: North about the downward vertical, 90 right-handed -> East");
        st_line(FIX(90), FIX(30), &a); st_pole(FIX(90), FIX(30), &p);
        geo_untilt(&a, FIX(90), FIX(30), &l); geo_untilt(&p, FIX(90), FIX(30), &q);
        check(line_is(&l, 9000, 0, 3) && (q.u < -FRAC_ONE + (FRAC_ONE >> 12) || q.u > FRAC_ONE - (FRAC_ONE >> 12)), "rotation: untilting 090/30 lays its dip line flat and its pole vertical");
        st_line(FIX(90), FIX(20), &a); st_line(0, 0, &b);
        geo_level(&a, &a, &l); geo_level(&b, &a, &q);
        check((line_is(&l, 9000, 0, 3) || line_is(&l, 27000, 0, 3)) && (line_is(&q, 0, 0, 3) || line_is(&q, 18000, 0, 3)), "rotation: levelling an axis 090/20 -> 090/00, its square line stays");
        /* a fold: poles round the axis 090/20, limbs 45 either side of the bisector 270/70 */
        st_line(FIX(90), FIX(20), &a); st_line(FIX(270), FIX(70), &b); st_cross(&a, &b, &c); st_unit(&c);
        for (k = 0; k < 6; k++) {
            s32 co, si;
            cordic_rot(FIX(th[k]), &co, &si);
            poles[k].e = mulsh(co, b.e, 30) + mulsh(si, c.e, 30); poles[k].n = mulsh(co, b.n, 30) + mulsh(si, c.n, 30); poles[k].u = mulsh(co, b.u, 30) + mulsh(si, c.u, 30);
            st_unit(&poles[k]); st_lower(&poles[k]);
        }
        check(geo_fold_of(poles, 6, &F) && line_is(&F.axis, 9000, 2000, 5) && F.spread < FIX(1), "fold: the axis 090/20, the poles on their girdle");
        check(F.nlimb[0] == 3 && F.nlimb[1] == 3 && dabs(F.interlimb, FIX(90)) < FIX(1), "fold: two limbs of three, interlimb 90");
        check(!strcmp(F.tightness, "open") && !strcmp(F.attitude, "upright plunging") && (plane_is(&F.axial, 0, 9000, 20) || plane_is(&F.axial, 18000, 9000, 20)), "fold: open, upright plunging, axial plane vertical E-W (Fleuty)");
    }

    /* a vertical hole's blind zone at alpha 15: planes steeper than 75 */
    {
        long r;
        data_new();
        r = data_insert(-1, 0); data_set(r, 0, FIX(80));
        r = data_insert(r, 0); data_set(r, FIX(90), FIX(30));
        r = data_insert(r, 0); data_set(r, FIX(200), FIX(76));
        data_refresh();
        ov_clear();
        check(ov_blind(0, FIX(90), FIX(15)) == 2 && novl == 4, "blind zone: a vertical hole misses the planes steeper than 75 (2 of 3), drawn as 4 overlays");
        ov_clear();
        data_new();
    }

    /* a restoration in stages: untilted, then a declination; each a new layer, the history written down and saved */
    {
        rot_spec R;
        long r;
        s32 tr, pl;
        doc_clear();
        doc_new("beds");
        r = data_insert(-1, 0); data_set(r, FIX(90), FIX(30));
        r = data_insert(r, 1); data_set(r, FIX(90), FIX(30));
        data_refresh();
        memset(&R, 0, sizeof R); R.mode = ROT_UNTILT; R.dd = FIX(90); R.dip = FIX(30);
        check(rot_to_layer(&R, "untilted", m) == 2 && ndocs == 2 && rows[0].a2 < FIX(1) / 20, "rotation: untilted, a new layer: the bed flat");
        st_to_line(&rows[1].d, &tr, &pl);
        check(pl < FIX(1) / 20 && !strcmp(data_hist, "untilted by 090/30"), "... its dip line flat; the history says how");
        memset(&R, 0, sizeof R); R.mode = ROT_DECL; R.angle = FIX(10);
        check(rot_to_layer(&R, "true north", m) == 2 && !strcmp(data_hist, "untilted by 090/30; declination +10"), "... then a declination: the history grows");
        st_to_line(&rows[1].d, &tr, &pl);
        check(dabs(tr, FIX(100)) < 200 || dabs(tr, FIX(280)) < 200, "... the line turned clockwise: 100/00");
        check(ssd_save("hist.ssd", m) && ssd_load("hist.ssd", m) && ndocs == 3, "saved and opened again");
        doc_select(layers[2].ds);
        check(!strcmp(data_hist, "untilted by 090/30; declination +10"), "... the third layer still knows how it was made");
        doc_select(layers[0].ds);
        check(data_hist[0] == 0, "... and the first, that nothing was done to it");
        doc_clear();
    }

    /* the hinge surface: four fold axes in the plane 090/30 */
    {
        dvec ax[4], hs;
        s32 sp;
        static const int rk[4] = { 15, 60, 110, 160 };
        int k;
        for (k = 0; k < 4; k++) geo_rake_line(FIX(90), FIX(30), FIX(rk[k]), &ax[k]);
        check(geo_hinge_surface(ax, 4, &hs, &sp) && plane_is(&hs, 9000, 3000, 5) && sp < FIX(1) / 10, "fold: four axes in 090/30 -> that hinge surface, none off it");
    }

    /* the calculator, as typed */
    {
        const char *in[3];
        const char *want;
        overlay ov[4];
        int nov, badk;
        in[0] = "000/45"; in[1] = "090/45"; in[2] = "";
        check(geotool_run(2, in, 0, m, ov, &nov, &badk, &want) && strstr(m, "045/35") && nov == 3, "calculator: two planes meet in 045/35, three things to draw");
        in[0] = "090/30"; in[1] = "045";
        check(geotool_run(5, in, 0, m, ov, &nov, &badk, &want) && strstr(m, "22.2"), "calculator: an apparent dip of 22.2");
        in[0] = "500000 7500000 1000"; in[1] = "500100 7500000 1000"; in[2] = "500000 7500100 942.26";
        check(geotool_run(9, in, 0, m, ov, &nov, &badk, &want) && strstr(m, "000/30"), "calculator: three UTM points (metres, 2 decimals) -> 000/30");
        in[0] = "30->045"; in[1] = "banana";
        check(!geotool_run(0, in, 0, m, ov, &nov, &badk, &want) && badk == 1 && strstr(want, "line"), "calculator: nonsense in the second box: it says which, and what it wants");
    }

    /* weights: equal ones change nothing; one row weighted 3 counts as three; Terzaghi by the line's angle */
    {
        dvec d[4], d6[6], hole;
        s32 w[4], w6[6];
        st_fisher a, b, c;
        int k;
        static const int dd[4] = { 40, 52, 47, 35 }, dp[4] = { 30, 35, 28, 33 };
        for (k = 0; k < 4; k++) { st_pole(FIX(dd[k]), FIX(dp[k]), &d[k]); w[k] = FIX(2); }
        check(stat_fisher(d, 4, 0, &a) && stat_fisher(d, 4, w, &b) && dabs(a.kappa, b.kappa) < 10 && a.rbar == b.rbar, "weights: all 2 = all 1 (kappa and R bar as they were)");
        for (k = 0; k < 4; k++) { d6[k] = d[k]; w6[k] = FIX(1); }
        d6[4] = d[0]; d6[5] = d[0]; w6[4] = w6[5] = FIX(1);
        w[0] = FIX(3); w[1] = w[2] = w[3] = FIX(1);
        check(stat_fisher(d6, 6, 0, &a) && stat_fisher(d, 4, w, &c) && dabs(a.mean.e, c.mean.e) < 1024 && dabs(a.mean.n, c.mean.n) < 1024, "weights: one row weighted 3 = that row three times (the mean)");
        st_line(0, FIX(90), &hole);                      /* a vertical hole */
        st_pole(0, 0, &d[0]); st_pole(0, FIX(60), &d[1]); st_pole(0, FIX(89), &d[2]);
        check(dabs(stat_terzaghi(&d[0], &hole, FIX(10)), FIX(1)) < 20 && dabs(stat_terzaghi(&d[1], &hole, FIX(10)), FIX(2)) < 40
              && stat_terzaghi(&d[2], &hole, FIX(10)) == FIX(10), "Terzaghi: flat 1, dip 60 -> 2, nearly vertical capped at 10");
        check(fix_exp2(FIX(3)) == FIX(8) && dabs(fix_exp2(FIX(1) / 2), 92682L) < 3 && dabs(fix_exp2(-FIX(1)), FIX(1) / 2) < 2, "2^x: 8, root 2, a half");
    }

    /* the weight column: Terzaghi's made, the statistics weighted, saved and read back */
    {
        dvec hole;
        long r;
        char big[1000];
        doc_clear();
        doc_new("scan");
        r = data_insert(-1, 0); data_set(r, 0, 0);
        r = data_insert(r, 0); data_set(r, 0, FIX(60));
        r = data_insert(r, 0); data_set(r, FIX(90), FIX(89));
        r = data_insert(r, 1); data_set(r, FIX(10), FIX(20));
        data_refresh();
        st_line(0, FIX(90), &hole);
        check(stat_terzaghi_column(&hole, FIX(10), m) == 3 && data_wcol == col_named("terzaghi") && dw != 0, "Terzaghi: a column, and it weights the statistics");
        check(cell_is(0, data_wcol, "1.000") && cell_is(1, data_wcol, "2.000") && cell_is(2, data_wcol, "10.000") && cell_is(3, data_wcol, "1.000"), "... 1, 2, capped 10; a line 1");
        stat_report_more(big, "\n");
        check(strstr(big, "weighted by \"terzaghi\"") && strstr(big, "kappa") && strstr(big, "Bingham"), "the report says it is weighted, and gives Fisher and Bingham");
        check(ssd_save("w.ssd", m) && ssd_load("w.ssd", m) && data_wcol >= 0 && !strcmp(cols[data_wcol].name, "terzaghi") && dw, "saved and read back: still weighted by terzaghi");
        col_add(0, "first", CT_TEXT, 0);
        check(!strcmp(cols[data_wcol].name, "terzaghi"), "a column added before it: the weights follow");
        col_delete(data_wcol); data_refresh();
        check(data_wcol == -1 && dw == 0, "its column deleted: unweighted");
        check(!stat_weight_by("first", m) && stat_weight_by("", m), "a text column can't weigh; none can");
        doc_clear();
    }

    /* weighted contours: all weights alike = unweighted, to the count; a heavy row counts heavier near it */
    {
        static long c0[G * G];
        long r = -1, i, same = 1, near0, near1, tot0 = 0, tot1 = 0;
        int k, node;
        doc_clear();
        doc_new("wc");
        col_add(0, "w", CT_NUM, 1);
        for (k = 0; k < 24; k++) {
            r = data_insert(r, 0);
            data_set(r, FIX((k * 37) % 360), FIX(20 + (k * 13) % 65));
            cell_put(&rows[r], 0, "2");
        }
        data_refresh();
        data_count(1, 0, 0, 0);
        memcpy(c0, counts, sizeof c0);
        stat_weight_by("w", m);
        data_count(1, 0, 0, 0);
        for (i = 0; i < G * G; i++) if (counts[i] != c0[i]) same = 0;
        check(dw != 0 && same, "weighted contours: every weight 2 counts exactly as unweighted");
        cell_put(&rows[0], 0, "20");                      /* row 0 ten times the others */
        data_refresh();
        data_count(1, 0, 0, 0);
        {   s32 x, y;                                     /* the node nearest row 0's pole */
            st_project(&rows[0].d, 0, &x, &y);
            node = (int)(((s32)FRAC_ONE - y + (FRAC_ONE / (G - 1))) / (2 * (FRAC_ONE / (G - 1)))) * G
                 + (int)((x + (s32)FRAC_ONE + (FRAC_ONE / (G - 1))) / (2 * (FRAC_ONE / (G - 1))));
        }
        near0 = c0[node]; near1 = counts[node];
        for (i = 0; i < G * G; i++) { if (c0[i] > 0) tot0 += c0[i]; if (counts[i] > 0) tot1 += counts[i]; }
        check(near1 > near0 && tot1 < tot0 * 2 && tot1 > tot0 / 2, "... one row weighted 10: more counted near it, the weights still total n");
        doc_clear();
    }

    /* set spacing on a scanline trending 090: set 1's poles along it (2 m apart), set 2's at 60 degrees (4 m apart
       on the line: 2 m normal) */
    {
        long r = -1;
        int k;
        char big[1200], t[16];
        dvec sl;
        doc_clear();
        doc_new("scan");
        col_add(0, "set", CT_NUM, 0); col_add(1, "distance", CT_NUM, 1);
        for (k = 0; k < 5; k++) { r = data_insert(r, 0); data_set(r, FIX(90), FIX(90)); cell_put(&rows[r], 0, "1"); sprintf(t, "%d.0", 2 * k); cell_put(&rows[r], 1, t); }
        for (k = 0; k < 4; k++) { r = data_insert(r, 0); data_set(r, FIX(30), FIX(90)); cell_put(&rows[r], 0, "2"); sprintf(t, "%d.0", 1 + 4 * k); cell_put(&rows[r], 1, t); }
        r = data_insert(r, 0); data_set(r, FIX(200), FIX(10)); cell_put(&rows[r], 0, "0"); cell_put(&rows[r], 1, "3.3");
        data_refresh();
        st_line(FIX(90), 0, &sl);
        check(stat_set_spacing("set", "distance", &sl, big, "\n"), "set spacing: made");
        {   char *l1 = strstr(big, "\n 1 "), *l2 = strstr(big, "\n 2 ");
            check(l1 && l2 && strstr(l1, "2.00") && strstr(l2, "4.00") && strstr(l2, "2.00") && !strstr(big, "\n 0 "),
                  "... set 1: 2.00 apart; set 2: 4.00 on the line, 2.00 normal; set 0 left out");
        }
        check(!stat_set_spacing("set", "nonesuch", &sl, big, "\n"), "... without a distance column: refused");
        doc_clear();
    }

    /* sets: two families found, a column of them, drawn, split into layers */
    {
        long r = -1;
        int k, lay;
        char big[1400];
        static const int jit[6] = { 0, 3, -2, 5, -4, 1 };
        doc_clear();
        doc_new("joints");
        col_add(0, "station", CT_TEXT, 0);
        for (k = 0; k < 30; k++) {                       /* 18 steep, dipping east; 12 gentle, dipping north */
            r = data_insert(r, 0);
            if (k < 18) data_set(r, FIX(90 + jit[k % 6]), FIX(80 + jit[(k + 2) % 6] / 2));
            else data_set(r, FIX(360 + jit[k % 6]) % FIX(360), FIX(30 + jit[(k + 3) % 6]));
            cell_put(&rows[r], 0, k % 2 ? "A" : "B");
        }
        data_refresh();
        ov_clear();
        k = stat_find_sets(0, 0, big, "\n");
        check(k == 2 && strstr(big, "BIC") && strstr(big, "2*"), "sets by EM: BIC finds the two families");
        check(col_named("set") >= 0 && cell_is(0, col_named("set"), "1") && cell_is(29, col_named("set"), "2"), "... each row's set in a column, the larger family 1");
        check(strstr(big, "090/80") || strstr(big, "091/80") || strstr(big, "089/80"), "... set 1's mean plane about 090/80");
        check(stat_find_sets(1, 2, big, "\n") == 2 && cell_is(0, col_named("set"), "1") && cell_is(29, col_named("set"), "2"), "k-means at 2 agrees");
        check(stat_find_sets(0, 7, big, "\n") == -1, "seven sets: refused (six at most)");
        check(stat_compare_groups("set", "1", "2", big, "\n") && strstr(big, "same mean direction?") && strstr(big, "different at 1%"),
              "compare set 1 with set 2: their means differ at 1%");
        check(!stat_compare_groups("set", "1", "9", big, "\n") && strstr(big, "three each at least"), "... with an empty group: refused");
        lay = nlayers;
        check(stat_split_by("set", m) == 2 && nlayers == lay + 2 && !layers[0].visible && nrows == 18, "split by set: two layers, the source hidden, set 1's 18 rows active");
        check(stat_split_by("nonesuch", m) == -1, "split by a column that isn't there: refused");
        doc_select(0);
        check(stat_split_by("station", m) == 2 && nrows == 15, "split by a text column: A and B");
        doc_clear();
    }

    /* ---- the special values (GCS 1): a number cell holds inf and -inf; nan (NOVAL) is an empty one ---- */
    {
        expr_prog g;
        char e[120];
        int cg, ng = 0, nl = 0, nn = 0;
        f = fopen(in, "w");
        fputs("type,dip_dir_or_trend,dip_or_plunge,grade,w\n", f);
        fputs("plane,045,30,1.5,2\n", f);
        fputs("plane,050,35,inf,\n", f);
        fputs("plane,055,40,,Inf\n", f);
        fputs("plane,060,45,-Infinity,1\n", f);
        fputs("plane,065,50,NaN,1\n", f);
        fclose(f);
        check(data_load(in, -1, m) == 1 && nrows == 5 && (cg = col_named("grade")) >= 0 && cols[cg].type == CT_NUM && cols[cg].dec == 1,
              "special values: a column of numbers with inf, -Infinity and NaN in it reads as numbers (1 decimal)");
        cg = col_named("grade");
        check(rows[1].x[cg].v == VINF && rows[3].x[cg].v == VNINF && rows[2].x[cg].v == NOVAL && rows[4].x[cg].v == NOVAL,
              "... inf and -inf held as such; NaN and the empty cell both empty (NOVAL is NaN)");
        check(cell_is(1, cg, "inf") && cell_is(3, cg, "-inf") && cell_is(2, cg, "") && cell_is(4, cg, ""), "... shown inf, -inf, and blank");
        check(data_save(out, m) == 1 && data_load(out, -1, m) == 1 && nrows == 5 && rows[1].x[col_named("grade")].v == VINF
              && rows[3].x[col_named("grade")].v == VNINF && rows[2].x[col_named("grade")].v == NOVAL, "... saved and read back: the same");
        cg = col_named("grade");
        check(cell_put(&rows[0], cg, "-inf") && rows[0].x[cg].v == VNINF && cell_put(&rows[0], cg, "nan") && rows[0].x[cg].v == NOVAL
              && cell_put(&rows[0], cg, "1.5") && rows[0].x[cg].v == 15, "... typed into a cell: -inf, nan (empty), a number again");
        check(!cell_put(&rows[0], cg, "214748364.7") && !cell_put(&rows[0], cg, "-214748364.7") && cell_put(&rows[0], cg, "214748363.9") && rows[0].x[cg].v == 2147483639L
              && cell_put(&rows[0], cg, "1.5"), "... the finite range stops short of the infinities");
        check(VNINF == -VINF && CELL_FINITE(0x7FFFFFFEL) && CELL_FINITE(-0x7FFFFFFEL) && !CELL_FINITE(VINF) && !CELL_FINITE(VNINF)
              && !CELL_FINITE(NOVAL) && NOVAL < VNINF && NOVAL == -0x7FFFFFFFL - 1,
              "... symmetric: -inf is inf negated, the finite range +-0x7FFFFFFE, NaN (NOVAL) the s32 with no negative");
        check(cell_put(&rows[0], cg, "-214748363.9") && rows[0].x[cg].v == -2147483639L && cell_put(&rows[0], cg, "1.5"),
              "... a negative number as large as the largest positive reads too");
        /* selection, as IEEE: nan unordered (only != holds), the infinities at the ends */
        ng = nl = nn = 0;
        if (expr_compile("grade > 1", &g, e)) for (c = 0; c < nrows; c++) ng += expr_test(&g, &rows[c]);
        if (expr_compile("grade < 1", &g, e)) for (c = 0; c < nrows; c++) nl += expr_test(&g, &rows[c]);
        if (expr_compile("grade != 1.5", &g, e)) for (c = 0; c < nrows; c++) nn += expr_test(&g, &rows[c]);
        check(ng == 2 && nl == 1 && nn == 4, "select: grade > 1 finds 1.5 and inf, < 1 finds -inf, != 1.5 finds the rest (the empty ones too)");
        ng = 0;
        if (expr_compile("grade = inf", &g, e)) for (c = 0; c < nrows; c++) ng += expr_test(&g, &rows[c]);
        check(ng == 1 && !expr_compile("grade = nan", &g, e) && strstr(e, "nan equals nothing"), "... grade = inf finds one; grade = nan refused, saying how to find the empty ones");
        /* the weights: inf as an empty cell (unweighted) */
        data_wcol = col_named("w"); data_refresh();
        check(dw && dw[1] == FIX(1) && dw[2] == FIX(1) && dw[0] == FIX(2), "weights: an empty cell and an inf one weigh 1, as unweighted");
        data_wcol = -1; data_refresh();
        /* attitudes never hold the infinities */
        f = fopen(in, "w");
        fputs("type,dip_dir_or_trend,dip_or_plunge\nplane,inf,30\nplane,045,30\n", f);
        fclose(f);
        check(data_load(in, -1, m) != 1 || nrows < 2 || !data_valid(&rows[0]), "an attitude of inf: refused (no measurement)");
        doc_clear();
    }

    {   /* Kalsbeek counting: each lattice node's count the poles in the 1% hexagon about it on the equal-area net, the far
           end of a near-horizontal pole past the rim on the other side -- held to the same rule in floating point here;
           and on the lattice (uniform on the net) the counts average 1% of the poles, the wrap at the rim included */
        long r = -1, k, i, nn, off = 0, worst = 0;
        double mean = 0;
        unsigned long s = 12345;
        char t[64];
        doc_clear();
        doc_new("ka");
        for (k = 0; k < 400; k++) {                       /* uniform poles: dip direction uniform, sin(plunge) uniform */
            double u, a;
            s = s * 1103515245UL + 12345UL; a = (double)((s >> 8) & 0xFFFF) / 65536.0 * 360.0;
            s = s * 1103515245UL + 12345UL; u = (double)((s >> 8) & 0xFFFF) / 65536.0;
            r = data_insert(r, 0);
            data_set(r, (s32)(a * 65536.0), (s32)((90.0 - asin(u) * 57.29577951308232) * 65536.0));
        }
        data_refresh();
        cnt_lattice = LAT_DEFAULT;                        /* (a new document's counting: the lattice) */
        data_count(6, 0, 0, 0);
        nn = cnt_grid ? lat_count() : 0;
        for (k = 0; k < nn; k++) {
            dvec d;
            double nx, ny, ref = 0, side = 0.10996361107912678, h = side * 0.8660254037844386;
            lat_dir(k, &d);
            {   double e = d.e / 1073741824.0, no = d.n / 1073741824.0, c = -d.u / 1073741824.0;
                if (c < 0) { e = -e; no = -no; c = -c; }
                nx = e / sqrt(1 + c); ny = no / sqrt(1 + c); }
            for (i = 0; i < n; i++) {
                double e = dv[i].e / 1073741824.0, no = dv[i].n / 1073741824.0, c = -dv[i].u / 1073741824.0, px, py;
                int end;
                if (c < 0) { e = -e; no = -no; c = -c; }
                for (end = 0; end < 2; end++) {
                    if (end) { if (c >= 0.25) break; px = -e / sqrt(1 - c); py = -no / sqrt(1 - c); }
                    else { px = e / sqrt(1 + c); py = no / sqrt(1 + c); }
                    if (fabs(py - ny) <= h && 1.7320508075688772 * fabs(px - nx) + fabs(py - ny) <= 1.7320508075688772 * side) ref++;
                }
            }
            if (counts[k] != (long)ref) { off++; if (labs(counts[k] - (long)ref) > worst) worst = labs(counts[k] - (long)ref); }
            mean += counts[k];
        }
        mean = nn ? mean / nn : 0;
        check(nn > 0 && off * 200 <= nn && worst <= 1, "Kalsbeek: every lattice node's count the hexagon's, to a pole on its edge (floating point's own count)");
        if (off * 200 > nn || worst > 1) printf("        %ld of %ld nodes differ, by %ld at most\n", off, nn, worst);
        check(fabs(mean - 4.0) < 0.12, "Kalsbeek: the counts average 1% of 400 poles -- the rim's hexagons wrapped, none lost");
        if (fabs(mean - 4.0) >= 0.12) printf("        mean %.3f\n", mean);
        contour = 6;
        check(report_contour(t) && !strcmp(t, "Kalsbeek counting (hexagons of 1%)") && net_level(6, 0) == FIX(1) && net_level(6, 3) == FIX(8),
              "Kalsbeek: named in the report; its levels 1 2 4 8 %, as 1% counting's");
        contour = 0;
        doc_clear();
    }

    {   /* a horizontal line and a vertical plane keep their way round: CORDIC's sin 0 was -5 LSBs, which put 030/00
           above the horizon, and the lower hemisphere turned it to 210/00 (and 000/90 to 180/90) */
        int t, badl = 0, badp = 0;
        s32 c, s;
        for (t = 0; t < 360; t++) {
            dvec d;
            s32 a, b;
            st_line((s32)t << 16, 0, &d); st_to_line(&d, &a, &b);
            if (((a + 32768) >> 16) % 360 != t || b != 0) badl++;
            st_line((s32)((t + 180) % 360) << 16, 0, &d); st_to_plane(&d, &a, &b);   /* (a vertical plane's pole) */
            if (((a + 32768) >> 16) % 360 != t || b != FIX(90)) badp++;
        }
        check(!badl, "every whole trend at plunge 00 comes back as it went (not its other end)");
        check(!badp, "every vertical plane comes back with its own dip direction");
        cordic_rot(0, &c, &s); check(c == FRAC_ONE && s == 0, "cos 0 and sin 0 exact");
        cordic_rot(FIX(90), &c, &s); check(c == 0 && s == FRAC_ONE, "cos 90 and sin 90 exact");
        cordic_rot(FIX(180), &c, &s); check(c == -FRAC_ONE && s == 0, "cos 180 and sin 180 exact");
        cordic_rot(FIX(270), &c, &s); check(c == 0 && s == -FRAC_ONE, "cos 270 and sin 270 exact");
        check(cordic_atan2(0, (s32)(-0x7FFFFFFFL - 1)) == FIX(180) && cordic_atan2((s32)(-0x7FFFFFFFL - 1), -1) == -FIX(90),
              "atan2 with an input of -2^31: right (its negation would overflow)");
    }

    printf("%s\n", fails ? "SOME FAILED" : "all passed");
    return fails ? 1 : 0;
}
