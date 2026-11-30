/* REPORT.C -- the report of everything computed (REPORT.H) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "report.h"
#include "net.h"
#include "doc.h"
#include "result.h"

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
typedef struct { const char *key, *text; } citation;
static const citation REFS[] = {
    { "allmendinger17", "Allmendinger, R.W., Siron, C.R., Scott, C.P. 2017. Structural data collection with mobile devices: accuracy, redundancy, and best practices. Journal of Structural Geology 102, 98-112." },
    { "angelier77", "Angelier, J., Mechler, P. 1977. Sur une methode graphique de recherche des contraintes principales egalement utilisable en tectonique et en seismologie: la methode des diedres droits. Bulletin de la Societe Geologique de France 19, 1309-1318." },
    { "bott59", "Bott, M.H.P. 1959. The mechanics of oblique slip faulting. Geological Magazine 96, 109-117." },
    { "boxmuller58", "Box, G.E.P., Muller, M.E. 1958. A note on the generation of random normal deviates. Annals of Mathematical Statistics 29, 610-611." },
    { "byerlee78", "Byerlee, J. 1978. Friction of rocks. Pure and Applied Geophysics 116, 615-626." },
    { "delvaux03", "Delvaux, D., Sperner, B. 2003. New aspects of tectonic stress inversion with reference to the TENSOR program. Geological Society, London, Special Publications 212, 75-100." },
    { "dlr77", "Dempster, A.P., Laird, N.M., Rubin, D.B. 1977. Maximum likelihood from incomplete data via the EM algorithm. Journal of the Royal Statistical Society B 39, 1-38." },
    { "ferrill99", "Ferrill, D.A., and others 1999. Stressed rock strains groundwater at Yucca Mountain, Nevada. GSA Today 9(5), 1-8." },
    { "fisher53", "Fisher, R.A. 1953. Dispersion on a sphere. Proceedings of the Royal Society of London A 217, 295-305." },
    { "fle87", "Fisher, N.I., Lewis, T., Embleton, B.J.J. 1987. Statistical Analysis of Spherical Data. Cambridge University Press." },
    { "goodman76", "Goodman, R.E. 1976. Methods of Geological Engineering in Discontinuous Rocks. West Publishing, St Paul." },
    { "hoek81", "Hoek, E., Bray, J.W. 1981. Rock Slope Engineering, 3rd edition. Institution of Mining and Metallurgy, London." },
    { "kent82", "Kent, J.T. 1982. The Fisher-Bingham distribution on the sphere. Journal of the Royal Statistical Society B 44, 71-80." },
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
    { "wallace51", "Wallace, R.E. 1951. Geometry of shearing stress and relation to faulting. Journal of Geology 59, 118-130." },
    { "woodcock77", "Woodcock, N.H. 1977. Specification of fabric shapes using an eigenvalue method. Geological Society of America Bulletin 88, 1231-1236." },
    { "wyllie04", "Wyllie, D.C., Mah, C.W. 2004. Rock Slope Engineering, 4th edition. Spon Press, London." },
    { "yamaji00", "Yamaji, A. 2000. The multiple inverse method: a new technique to separate stresses from heterogeneous fault-slip data. Journal of Structural Geology 22, 441-452." },
    { "zar99", "Zar, J.H. 1999. Biostatistical Analysis, 4th edition. Prentice Hall, Upper Saddle River." },
};
#define NMETH ((int)(sizeof METHODS / sizeof METHODS[0]))
#define NREFS ((int)(sizeof REFS / sizeof REFS[0]))

/* ---- the writing: text or RTF, through two small calls ---- */
typedef struct { FILE *f; int rtf; } wr;
static void w_raw(wr *w, const char *s) { fputs(s, w->f); }
static void w_text(wr *w, const char *s)                 /* a run of text: CR LF to the line ends; RTF's \ { } escaped */
{
    for (; *s; s++) {
        if (*s == '\r') continue;
        if (*s == '\n') { fputs(w->rtf ? "\\line\n" : "\r\n", w->f); continue; }
        if (w->rtf && (*s == '\\' || *s == '{' || *s == '}')) fputc('\\', w->f);
        fputc(*s, w->f);
    }
}
static void w_par(wr *w) { fputs(w->rtf ? "\\par\n" : "\r\n", w->f); }
static void w_head(wr *w, const char *s)                 /* a heading: bold in RTF, underlined in text */
{
    if (w->rtf) { fputs("{\\b ", w->f); w_text(w, s); fputs("}\\par\n", w->f); return; }
    w_text(w, s); fputs("\r\n", w->f);
    { size_t k; for (k = strlen(s); k; k--) fputc('-', w->f); } fputs("\r\n", w->f);
}

int report_write(const char *path, int rtf, const char *who, char *msg)
{
    wr w;
    char t[200];
    int i, j, k, used[NREFS];
    unsigned long fp = report_fingerprint();
    time_t now = time(0);
    struct tm *tm = localtime(&now);
    int ord[MAXRES], nord = res_report_order(ord), o, lastds = -2;
    for (i = 0; i < nres && !results[i].text; i++) ;
    if (i == nres) { strcpy(msg, "nothing computed yet: run an analysis first"); return 0; }
    if (!nord) { strcpy(msg, "every result is left out of the report: put one back in"); return 0; }
    if (!(w.f = fopen(path, "wb"))) { sprintf(msg, "can't write %s", path); return 0; }
    w.rtf = rtf;
    if (rtf) w_raw(&w, "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fmodern Courier New;}{\\f1\\fswiss Arial;}}\\f0\\fs18\n");
    if (rtf) w_raw(&w, "{\\f1\\fs28\\b ");
    w_text(&w, "Report"); if (rtf) w_raw(&w, "}\\par\n"); else w_text(&w, "\n======\n");
    sprintf(t, "%s\ncomputed by %s\n", fname[0] ? base_of(fname) : "(untitled)", who); w_text(&w, t);
    if (getenv("STARSTEREO_DATE")) { sprintf(t, "written %.20s\n", getenv("STARSTEREO_DATE")); w_text(&w, t); }   /* (a fixed date: a reproducible report -- the manual's sample, tests) */
    else if (tm) { sprintf(t, "written %04d-%02d-%02d %02d:%02d\n", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min); w_text(&w, t); }
    sprintf(t, "the data: %ld rows (%ld planes, %ld lines), fingerprint %08lX (CRC-32 of each row's kind and attitude)\n", nrows, nplanes, nlines, fp);
    w_text(&w, t);
    sprintf(t, "%s net, lower hemisphere; planes as dip direction/dip, lines as trend/plunge\n", proj == ST_EQUAL_ANGLE ? "equal-angle (Wulff)" : "equal-area (Schmidt)");
    w_text(&w, t);
    w_par(&w);
    for (o = 0; o < nord; o++) {                         /* (the tree's order: each layer's results under its name) */
        const result *r = &results[i = ord[o]];
        if (nlayers > 1 && r->ds != lastds) {
            lastds = r->ds;
            if (rtf) w_raw(&w, "{\\f1\\fs24\\b ");
            w_text(&w, r->ds >= 0 && r->ds < ndocs ? ds_name[r->ds] : "(no dataset)");
            if (rtf) w_raw(&w, "}\\par\n"); else w_text(&w, "\n");
            w_par(&w);
        }
        w_head(&w, r->title);
        if (res_stale(i)) {
            sprintf(t, "[computed on other data: %ld rows, fingerprint %08lX -- not the data as it is now; run it again]\n", r->rows, r->fp);
            w_text(&w, t);
        }
        w_text(&w, r->text);
        if (r->notes) { w_par(&w); w_text(&w, "Notes: "); w_text(&w, r->notes); w_text(&w, "\n"); }
        w_par(&w);
    }
    for (k = 0; k < NREFS; k++) used[k] = 0;             /* the methods' references, for the accounts given */
    for (o = 0; o < nord; o++) for (i = ord[o], j = 0; j < NMETH; j++) if (res_same_title(results[i].title, METHODS[j].title))
        for (k = 0; k < 6 && METHODS[j].refs[k]; k++) { int r; for (r = 0; r < NREFS; r++) if (!strcmp(REFS[r].key, METHODS[j].refs[k])) used[r] = 1; }
    for (k = 0; k < NREFS && !used[k]; k++) ;
    if (k < NREFS) {
        w_head(&w, "References");
        for (k = 0; k < NREFS; k++) if (used[k]) { w_text(&w, REFS[k].text); w_par(&w); }
    }
    w_par(&w);
    w_text(&w, "Every number above was computed by the program from the data with this fingerprint: the same data, the same program, the same numbers (the random draws start from fixed seeds).\n");
    {   int left = 0;
        for (i = 0; i < nres; i++) if (results[i].text && results[i].omit) left++;
        if (left) { sprintf(t, "(%d result%s left out of this report.)\n", left, left == 1 ? "" : "s"); w_text(&w, t); } }
    if (rtf) w_raw(&w, "}\n");
    k = !ferror(w.f);
    fclose(w.f);
    if (!k) { sprintf(msg, "couldn't write %s", path); return 0; }
    sprintf(msg, "the report is in %s", path);
    return 1;
}
