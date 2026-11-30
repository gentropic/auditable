/* REPORT.C -- the report of everything computed (REPORT.H) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "fileio.h"
#include "report.h"
#include "net.h"
#include "doc.h"
#include "result.h"
#include "mdrtf.h"
#include "export.h"
#include "fault.h"

/* CRC-32 (the zip polynomial), by a small table built once */
static unsigned long crc_tab[256];
static int crc_ready = 0;
static unsigned long crc(unsigned long c, const unsigned char *p, int k)
{
    int i, j;
    if (!crc_ready) {
        for (i = 0; i < 256; i++) { unsigned long v = (unsigned long)i; for (j = 0; j < 8; j++) v = v & 1 ? 0xEDB88320UL ^ (v >> 1) : v >> 1; crc_tab[i] = v; }
        crc_ready = 1;
    }
    for (i = 0; i < k; i++) c = crc_tab[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c;
}
unsigned long report_fingerprint(void)
{
    unsigned long c = 0xFFFFFFFFUL;
    long i;
    for (i = 0; i < nrows; i++) {                        /* kind and attitude, byte by byte (the same on any machine) */
        unsigned char b[9];
        unsigned long a1 = (unsigned long)rows[i].a1, a2 = (unsigned long)rows[i].a2;
        int k;
        b[0] = (unsigned char)rows[i].kind;
        for (k = 0; k < 4; k++) { b[1 + k] = (unsigned char)(a1 >> (8 * k)); b[5 + k] = (unsigned char)(a2 >> (8 * k)); }
        c = crc(c, b, 9);
    }
    return c ^ 0xFFFFFFFFUL;
}

static const char *base_of(const char *p) { const char *s = strrchr(p, '\\'); return s ? s + 1 : p; }
/* the methods each account rests on, by its title */
typedef struct { const char *title; const char *refs[6]; } method;
static const method METHODS[] = {
    { "Statistics", { "fisher53", "woodcock77", "vollmer90", "lisle85", "fle87", "kent82" } },
    { "Sets", { "dlr77", "schwarz78", "fle87", 0 } },
    { "Faults", { "marrett90", "angelier77", 0 } },
    { "Stress", { "wallace51", "bott59", "michael84", "delvaux03", 0 } },
    { "Phases", { "yamaji00", "michael84", "delvaux03", 0 } },
    { "Tendency", { "morris96", "ferrill99", "byerlee78", 0 } },
    { "Kinematic analysis", { "markland72", "hoek81", "goodman76", "wyllie04", 0 } },
    { "Rose diagram", { "mardia00", "zar99", 0 } },
    { "Histogram", { 0 } },
    { "Uncertainty", { "allmendinger17", "boxmuller58", 0 } },
    { "Spacing", { "priest76", "terzaghi65", 0 } },
    { "Compare", { "fle87", 0 } },
};
/* the contourings' references, by method (contour: 1 Kamb, 2 1%, 3 dihedra, 4 modified Kamb, 5 kernel) -- the net is
   in the report (its figure, the header's line), so the method it is contoured by is cited like an account's */
static const char *const CONT_REFS[6][3] = { { 0 }, { "kamb59", 0 }, { 0 }, { "angelier77", 0 }, { "kamb59", "vollmer95", 0 }, { "diggle85", 0 } };
typedef struct { const char *key, *text; } citation;
static const citation REFS[] = {
    { "allmendinger17", "Allmendinger, R.W., Siron, C.R., Scott, C.P. 2017. Structural data collection with mobile devices: accuracy, redundancy, and best practices. Journal of Structural Geology 102, 98-112." },
    { "angelier77", "Angelier, J., Mechler, P. 1977. Sur une methode graphique de recherche des contraintes principales egalement utilisable en tectonique et en seismologie: la methode des diedres droits. Bulletin de la Societe Geologique de France 19, 1309-1318." },
    { "bott59", "Bott, M.H.P. 1959. The mechanics of oblique slip faulting. Geological Magazine 96, 109-117." },
    { "boxmuller58", "Box, G.E.P., Muller, M.E. 1958. A note on the generation of random normal deviates. Annals of Mathematical Statistics 29, 610-611." },
    { "byerlee78", "Byerlee, J. 1978. Friction of rocks. Pure and Applied Geophysics 116, 615-626." },
    { "delvaux03", "Delvaux, D., Sperner, B. 2003. New aspects of tectonic stress inversion with reference to the TENSOR program. Geological Society, London, Special Publications 212, 75-100." },
    { "diggle85", "Diggle, P.J., Fisher, N.I. 1985. SPHERE: a contouring program for spherical data. Computers & Geosciences 11, 725-766." },
    { "dlr77","Dempster, A.P., Laird, N.M., Rubin, D.B. 1977. Maximum likelihood from incomplete data via the EM algorithm. Journal of the Royal Statistical Society B 39, 1-38." },
    { "ferrill99", "Ferrill, D.A., and others 1999. Stressed rock strains groundwater at Yucca Mountain, Nevada. GSA Today 9(5), 1-8." },
    { "fisher53", "Fisher, R.A. 1953. Dispersion on a sphere. Proceedings of the Royal Society of London A 217, 295-305." },
    { "fle87", "Fisher, N.I., Lewis, T., Embleton, B.J.J. 1987. Statistical Analysis of Spherical Data. Cambridge University Press." },
    { "goodman76", "Goodman, R.E. 1976. Methods of Geological Engineering in Discontinuous Rocks. West Publishing, St Paul." },
    { "hoek81", "Hoek, E., Bray, J.W. 1981. Rock Slope Engineering, 3rd edition. Institution of Mining and Metallurgy, London." },
    { "kamb59", "Kamb, W.B. 1959. Ice petrofabric observations from Blue Glacier, Washington, in relation to theory and experiment. Journal of Geophysical Research 64, 1891-1909." },
    { "kent82","Kent, J.T. 1982. The Fisher-Bingham distribution on the sphere. Journal of the Royal Statistical Society B 44, 71-80." },
    { "lisle85", "Lisle, R.J. 1985. The use of the orientation tensor for the description and statistical testing of fabrics. Journal of Structural Geology 7, 115-117." },
    { "mardia00", "Mardia, K.V., Jupp, P.E. 2000. Directional Statistics. Wiley, Chichester." },
    { "markland72", "Markland, J.T. 1972. A useful technique for estimating the stability of rock slopes when the rigid wedge sliding type of failure is expected. Imperial College Rock Mechanics Research Report 19." },
    { "marrett90", "Marrett, R., Allmendinger, R.W. 1990. Kinematic analysis of fault-slip data. Journal of Structural Geology 12, 973-986." },
    { "michael84", "Michael, A.J. 1984. Determination of stress from slip data: faults and folds. Journal of Geophysical Research 89, 11517-11526." },
    { "morris96", "Morris, A., Ferrill, D.A., Henderson, D.B. 1996. Slip-tendency analysis and fault reactivation. Geology 24, 275-278." },
    { "priest76", "Priest, S.D., Hudson, J.A. 1976. Discontinuity spacings in rock. International Journal of Rock Mechanics and Mining Sciences 13, 135-148." },
    { "schwarz78", "Schwarz, G. 1978. Estimating the dimension of a model. Annals of Statistics 6, 461-464." },
    { "terzaghi65", "Terzaghi, R.D. 1965. Sources of error in joint surveys. Geotechnique 15, 287-304." },
    { "vollmer90", "Vollmer, F.W. 1990. An application of eigenvalue methods to structural domain analysis. Geological Society of America Bulletin 102, 786-791." },
    { "vollmer95", "Vollmer, F.W. 1995. C program for automatic contouring of spherical orientation data using a modified Kamb method. Computers & Geosciences 21, 31-49." },
    { "wallace51","Wallace, R.E. 1951. Geometry of shearing stress and relation to faulting. Journal of Geology 59, 118-130." },
    { "woodcock77", "Woodcock, N.H. 1977. Specification of fabric shapes using an eigenvalue method. Geological Society of America Bulletin 88, 1231-1236." },
    { "wyllie04", "Wyllie, D.C., Mah, C.W. 2004. Rock Slope Engineering, 4th edition. Spon Press, London." },
    { "yamaji00", "Yamaji, A. 2000. The multiple inverse method: a new technique to separate stresses from heterogeneous fault-slip data. Journal of Structural Geology 22, 441-452." },
    { "zar99", "Zar, J.H. 1999. Biostatistical Analysis, 4th edition. Prentice Hall, Upper Saddle River." },
};
#define NMETH ((int)(sizeof METHODS / sizeof METHODS[0]))
#define NREFS ((int)(sizeof REFS / sizeof REFS[0]))

/* ---- the writing: Markdown (MDRTF.H's), plain text a reader reads as it is; RTF is made from it ---- */
static FILE *wf;
static void w_raw(const char *s) { for (; *s; s++) { if (*s == '\r') continue; if (*s == '\n') fputc('\r', wf); fputc(*s, wf); } }
/* text that is meant as text: Markdown's marks in it taken literally (\ before them), a line break kept as one */
static void w_text(const char *s)
{
    int start = 1;
    for (; *s; s++) {
        if (*s == '\r') continue;
        if (*s == '\n') { if (s[1]) fputs("\\\r\n", wf); else fputs("\r\n", wf); start = 1; continue; }
        if (start) {                                     /* (a line's beginning: what would start a list, a heading, a quote) */
            const char *d = s;
            while (*d >= '0' && *d <= '9') d++;
            if (d > s && (*d == '.' || *d == ')')) { fwrite(s, 1, (size_t)(d - s), wf); fputc('\\', wf); s = d; fputc(*s, wf); start = 0; continue; }
            if (*s == '-' || *s == '+' || *s == '=' || *s == '>') fputc('\\', wf);
            start = 0;
        }
        if (strchr("\\`*_[]<#", *s)) fputc('\\', wf);
        fputc(*s, wf);
    }
}
static void w_line(const char *s) { w_text(s); w_raw("\n"); }
static void w_head(int level, const char *s)            /* a heading: underlined (= and -), or ### for a third level */
{
    size_t k;
    if (level >= 3) { w_raw("### "); w_line(s); w_raw("\n"); return; }
    w_line(s);
    for (k = strlen(s); k; k--) fputc(level == 1 ? '=' : '-', wf);
    w_raw("\n\n");
}
static void w_code(const char *s)                        /* an account: a code block, its lines as they are */
{
    const char *e;
    int blanks = 0;
    while (*s == '\r' || *s == '\n') s++;
    while (*s) {
        e = strchr(s, '\n');
        if (!e) e = s + strlen(s);
        {   const char *q = s; while (q < e && (*q == ' ' || *q == '\r')) q++;
            if (q == e) blanks++;
            else {
                for (; blanks; blanks--) w_raw("\n");    /* (a blank inside the block: kept; at its end: dropped) */
                w_raw("    ");
                fwrite(s, 1, (size_t)(e - s - (e > s && e[-1] == '\r')), wf);
                w_raw("\n");
            } }
        s = *e ? e + 1 : e;
    }
    w_raw("\n");
}

int report_figure(int n, int *kind, int *ri, char *name)
{
    int i, k = 1;
    if (n == 1) { *kind = 1; *ri = -1; strcpy(name, "the net"); return 1; }
    for (i = 0; i < nres; i++) if ((results[i].kind == RK_ROSE || results[i].kind == RK_HIST) && results[i].pay)
        if (++k == n) { *kind = 2; *ri = i; strcpy(name, results[i].name); return 1; }
    if (fault_have && ++k == n) { *kind = 3; *ri = -1; strcpy(name, "the Mohr diagram"); return 1; }
    return 0;
}

/* ---- the figures of an RTF report: each drawn as a metafile beside it (~FIGn.WMF), a picture line in the Markdown;
   the files gone again once the RTF holds them ---- */
static const char *figdir;                               /* where they go (the report's folder); 0: a text report, none */
static int nfigs;
static void fig_path(char *p, int n) { sprintf(p, "%.240s~FIG%d.WMF", figdir, n); }
static void w_figure(int n)
{
    char p[260], name[48], msg[120], t[120];
    int kind, ri, ok, k0 = fig_kind, r0 = fig_res;
    if (!figdir || !report_figure(n, &kind, &ri, name)) return;
    fig_path(p, n);
    fig_kind = kind; fig_res = ri;
    ok = net_export(p, EXP_WMF, fname[0] ? base_of(fname) : "(untitled)", msg);
    fig_kind = k0; fig_res = r0;
    if (!ok) return;
    if (n > nfigs) nfigs = n;
    sprintf(t, "![Figure %d: %.60s](~FIG%d.WMF)\n\n", n, name, n);
    w_raw(t);
}
static void figures_after(int ri)                        /* the figures that go under result ri's account */
{
    int n, kind, r;
    char name[48];
    if (!figdir) return;
    for (n = 2; report_figure(n, &kind, &r, name); n++)
        if ((kind == 2 && r == ri) || (kind == 3 && res_same_title(results[ri].title, "Stress"))) w_figure(n);
}

static int write_md(const char *who)
{
    char t[200];
    int i, j, k, used[NREFS];
    unsigned long fp = report_fingerprint();
    time_t now = time(0);
    struct tm *tm = localtime(&now);
    int ord[MAXRES], nord = res_report_order(ord), o, lastds = -2, sub = nlayers > 1;
    w_head(1, "Report");
    w_raw("- "); w_line(fname[0] ? base_of(fname) : "(untitled)");
    sprintf(t, "computed by %s", who); w_raw("- "); w_line(t);
    if (getenv("STARSTEREO_DATE")) { sprintf(t, "written %.20s", getenv("STARSTEREO_DATE")); w_raw("- "); w_line(t); }   /* (a fixed date: a reproducible report -- the manual's sample, tests) */
    else if (tm) { sprintf(t, "written %04d-%02d-%02d %02d:%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min); w_raw("- "); w_line(t); }
    sprintf(t, "the data: %ld rows (%ld planes, %ld lines), fingerprint %08lX (CRC-32 of each row's kind and attitude)", nrows, nplanes, nlines, fp);
    w_raw("- "); w_line(t);
    sprintf(t, "%s net, lower hemisphere; planes as dip direction/dip, lines as trend/plunge", proj == ST_EQUAL_ANGLE ? "equal-angle (Wulff)" : "equal-area (Schmidt)");
    w_raw("- "); w_line(t);
    if (contour > 0 && contour < 6) {                    /* (the method, as the net's key names it) */
        static const char *const CN[6] = { "", "Kamb's method, a 3-sigma cone", "1% counting", "right dihedra", "modified Kamb (Vollmer's)", "kernel density" };
        if (contour == 5) { char kk[16]; fdec(kk, cnt_kappa, 16, 0); sprintf(t, "contoured by kernel density, kappa %s", kk); }
        else sprintf(t, "contoured by %s", CN[contour]);
        w_raw("- "); w_line(t);
    }
    if (!sub && data_hist[0]) { sprintf(t, "made from its source: %.150s", data_hist); w_raw("- "); w_line(t); }   /* (the active dataset's) */
    w_raw("\n");
    w_figure(1);                                         /* (RTF: the net, as it is drawn now) */
    for (o = 0; o < nord; o++) {                         /* (the tree's order: each layer's results under its name) */
        const result *r = &results[i = ord[o]];
        if (sub && r->ds != lastds) {
            lastds = r->ds;
            w_head(2, r->ds >= 0 && r->ds < ndocs ? ds_name[r->ds] : "(no dataset)");
            if (doc_history(r->ds)[0]) { sprintf(t, "*Made from its source: %.150s.*\n\n", doc_history(r->ds)); w_raw(t); }
        }
        w_head(sub ? 3 : 2, r->title);
        if (res_stale(i)) {
            sprintf(t, "*Computed on other data: %ld rows, fingerprint %08lX -- not the data as it is now; run it again.*\n\n", r->rows, r->fp);
            w_raw(t);
        }
        if (r->script[0]) { w_raw("*Made by the script "); w_text(r->script); w_raw(".*\n\n"); }   /* (with the values it was given) */
        w_code(r->text);
        figures_after(i);
        if (r->notes) { w_raw("**Notes:** "); w_line(r->notes); w_raw("\n"); }
    }
    for (k = 0; k < NREFS; k++) used[k] = 0;             /* the methods' references, for the accounts given */
    for (o = 0; o < nord; o++) for (i = ord[o], j = 0; j < NMETH; j++) if (res_same_title(results[i].title, METHODS[j].title))
        for (k = 0; k < 6 && METHODS[j].refs[k]; k++) { int r; for (r = 0; r < NREFS; r++) if (!strcmp(REFS[r].key, METHODS[j].refs[k])) used[r] = 1; }
    if (contour > 0 && contour < 6)
        for (k = 0; CONT_REFS[contour][k]; k++) { int r; for (r = 0; r < NREFS; r++) if (!strcmp(REFS[r].key, CONT_REFS[contour][k])) used[r] = 1; }
    for (k = 0; k < NREFS && !used[k]; k++) ;
    if (k < NREFS) {
        w_head(2, "References");
        for (k = 0; k < NREFS; k++) if (used[k]) { w_raw("- "); w_line(REFS[k].text); }
        w_raw("\n");
    }
    w_line("Every number above was computed by the program from the data with this fingerprint: the same data, the same program, the same numbers (the random draws start from fixed seeds).");
    {   int left = 0;
        for (i = 0; i < nres; i++) if (results[i].text && results[i].omit) left++;
        if (left) { sprintf(t, "(%d result%s left out of this report.)", left, left == 1 ? "" : "s"); w_raw("\n"); w_line(t); } }
    return !ferror(wf);
}

int report_write(const char *path, int rtf, const char *who, char *msg)
{
    int i, ok;
    FILE *f;
    for (i = 0; i < nres && !results[i].text; i++) ;
    if (i == nres) { strcpy(msg, "nothing computed yet: run an analysis first"); return 0; }
    {   int ord[MAXRES]; if (!res_report_order(ord)) { strcpy(msg, "every result is left out of the report: put one back in"); return 0; } }
    if (!(f = file_open(path, "wb"))) { sprintf(msg, "can't write %.100s", path); return 0; }
    figdir = 0; nfigs = 0;
    if (!rtf) { wf = f; ok = write_md(who); }
    else {                                               /* RTF: the Markdown, written aside, converted (MDRTF.C) */
        char dir[260];
        const char *b = path, *p;
        for (p = path; *p; p++) if (*p == '/' || *p == '\\' || *p == ':') b = p + 1;
        sprintf(dir, "%.*s", (int)(b - path) < 250 ? (int)(b - path) : 250, path);
        if (!(wf = tmpfile())) { fclose(f); sprintf(msg, "can't write %.50s (no room for the Markdown it's made from)", path); return 0; }
        figdir = dir;
        ok = write_md(who);
        rewind(wf);
        ok = ok && md_to_rtf(wf, f, dir);
        fclose(wf);
        for (i = 1; i <= nfigs; i++) { char p[260]; fig_path(p, i); file_remove(p); }   /* (the RTF holds them now) */
        figdir = 0;
    }
    if (fclose(f) || !ok) { sprintf(msg, "couldn't write %.100s", path); return 0; }
    sprintf(msg, "the report is in %.100s", path);
    return 1;
}
