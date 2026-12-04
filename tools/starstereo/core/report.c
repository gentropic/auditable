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
#include "gcs.h"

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
/* the contourings' references, by method (contour: 1 Kamb, 2 1%, 3 dihedra, 4 modified Kamb, 5 kernel, 6 Kalsbeek) -- the net is
   in the report (its figure, the header's line), so the method it is contoured by is cited like an account's */
static const char *const CONT_REFS[7][3] = { { 0 }, { "kamb59", 0 }, { 0 }, { "angelier77", 0 }, { "kamb59", "vollmer95", 0 }, { "diggle85", 0 }, { "kalsbeek63", 0 } };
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
    { "kalsbeek63", "Kalsbeek, F. 1963. A hexagonal net for the counting-out and testing of fabric diagrams. Neues Jahrbuch fur Mineralogie, Monatshefte 1963, 173-176." },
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

/* ---- the writing: Markdown (MDRTF.H's), plain text a reader reads as it is; RTF is made from it. Every report is made
   by a template (GCS.H gcs_template, a .GCT): the user's, or the one below. These are its formatting functions --
   md(), head(), code(), figure() in a template (GCS_SS.C) -- each a piece of Markdown, in memory, lines ending \n
   (made \r\n when the report is written) ---- */
typedef struct { char *s; size_t n, cap; } mbuf;
static void mput(mbuf *b, const char *s, size_t k)
{
    if (b->n + k + 1 > b->cap) { char *t; b->cap = (b->n + k + 1) * 2; if (!(t = (char *)realloc(b->s, b->cap))) return; b->s = t; }
    memcpy(b->s + b->n, s, k); b->n += k; b->s[b->n] = 0;
}
static void mc(mbuf *b, char c) { mput(b, &c, 1); }
static void mstart(mbuf *b) { b->s = 0; b->n = b->cap = 0; mput(b, "", 0); }
/* text that is meant as text: Markdown's marks in it taken literally (\ before them), a line break kept as one */
static void mtext(mbuf *b, const char *s)
{
    int start = 1;
    for (; *s; s++) {
        if (*s == '\r') continue;
        if (*s == '\n') { mput(b, s[1] ? "\\\n" : "\n", s[1] ? 2 : 1); start = 1; continue; }
        if (start) {                                     /* (a line's beginning: what would start a list, a heading, a quote) */
            const char *d = s;
            while (*d >= '0' && *d <= '9') d++;
            if (d > s && (*d == '.' || *d == ')')) { mput(b, s, (size_t)(d - s)); mc(b, '\\'); s = d; mc(b, *s); start = 0; continue; }
            if (*s == '-' || *s == '+' || *s == '=' || *s == '>') mc(b, '\\');
            start = 0;
        }
        if (strchr("\\`*_[]<#", *s)) mc(b, '\\');
        mc(b, *s);
    }
}
char *report_md(const char *s) { mbuf b; mstart(&b); mtext(&b, s); return b.s; }
char *report_head(int level, const char *s)              /* a heading: underlined (= and -), or ### for a third level */
{
    mbuf b;
    size_t k;
    mstart(&b);
    if (level >= 3) { mput(&b, "### ", 4); mtext(&b, s); mc(&b, '\n'); return b.s; }
    mtext(&b, s); mc(&b, '\n');
    for (k = strlen(s); k; k--) mc(&b, level == 1 ? '=' : '-');
    mc(&b, '\n');
    return b.s;
}
char *report_code(const char *s)                         /* an account: a code block, its lines as they are */
{
    mbuf b;
    const char *e;
    int blanks = 0;
    mstart(&b);
    while (*s == '\r' || *s == '\n') s++;
    while (*s) {
        e = strchr(s, '\n');
        if (!e) e = s + strlen(s);
        {   const char *q = s; while (q < e && (*q == ' ' || *q == '\r')) q++;
            if (q == e) blanks++;
            else {
                for (; blanks; blanks--) mc(&b, '\n');  /* (a blank inside the block: kept; at its end: dropped) */
                mput(&b, "    ", 4);
                mput(&b, s, (size_t)(e - s - (e > s && e[-1] == '\r')));
                mc(&b, '\n');
            } }
        s = *e ? e + 1 : e;
    }
    return b.s;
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
int report_fig_file(const char *p)                       /* one of this report's figure files (the template's box lets it by) */
{
    size_t k;
    if (!report_writing || !figdir) return 0;
    k = strlen(figdir);
    return !strncmp(p, figdir, k) && !strncmp(p + k, "~FIG", 4);
}
int report_figure_md(int n, char *out)                   /* figure n's picture line (out: 120), or "" */
{
    char p[260], name[48], msg[120];
    int kind, ri, ok, k0 = fig_kind, r0 = fig_res;
    out[0] = 0;
    if (!figdir || !report_figure(n, &kind, &ri, name)) return 0;
    fig_path(p, n);
    fig_kind = kind; fig_res = ri;
    ok = net_export(p, EXP_WMF, fname[0] ? base_of(fname) : "(untitled)", msg);
    fig_kind = k0; fig_res = r0;
    if (!ok) return 0;
    if (n > nfigs) nfigs = n;
    sprintf(out, "![Figure %d: %.60s](~FIG%d.WMF)\n", n, name, n);
    return 1;
}
int report_figures_after(int ri, int *list, int max)     /* the figures that go under result ri's account */
{
    int n, kind, r, k = 0;
    char name[48];
    for (n = 2; report_figure(n, &kind, &r, name) && k < max; n++)
        if ((kind == 2 && r == ri) || (kind == 3 && res_same_title(results[ri].title, "Stress"))) list[k++] = n;
    return k;
}
int report_refs(const char **out)                        /* the references of the methods in the report (its order) */
{
    int i, j, k, o, used[NREFS], ord[MAXRES], nord = res_report_order(ord), n = 0;
    for (k = 0; k < NREFS; k++) used[k] = 0;
    for (o = 0; o < nord; o++) for (i = ord[o], j = 0; j < NMETH; j++) if (res_same_title(results[i].title, METHODS[j].title))
        for (k = 0; k < 6 && METHODS[j].refs[k]; k++) { int r; for (r = 0; r < NREFS; r++) if (!strcmp(REFS[r].key, METHODS[j].refs[k])) used[r] = 1; }
    if (contour > 0 && contour < 6)
        for (k = 0; CONT_REFS[contour][k]; k++) { int r; for (r = 0; r < NREFS; r++) if (!strcmp(REFS[r].key, CONT_REFS[contour][k])) used[r] = 1; }
    for (k = 0; k < NREFS; k++) if (used[k]) out[n++] = REFS[k].text;
    return n;
}
const char *report_contour(char *t)                      /* the net's contouring, as the net's key names it; 0: none */
{
    static const char *const CN[7] = { "", "Kamb's method, a 3-sigma cone", "1% counting", "right dihedra", "modified Kamb (Vollmer's)", "kernel density", "Kalsbeek counting (hexagons of 1%)" };
    if (contour <= 0 || contour >= 7) return 0;
    if (contour == 5) { char kk[16]; fdec(kk, cnt_kappa, 16, 0); sprintf(t, "kernel density, kappa %s", kk); }
    else strcpy(t, CN[contour]);
    return t;
}
const char *report_date(char *t)                         /* when it is written (STARSTEREO_DATE: a fixed one); 0: no clock */
{
    time_t now = time(0);
    struct tm *tm = localtime(&now);
    if (getenv("STARSTEREO_DATE")) { sprintf(t, "%.20s", getenv("STARSTEREO_DATE")); return t; }
    if (!tm) return 0;
    sprintf(t, "%04d-%02d-%02d %02d:%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min);
    return t;
}
const char *report_file(void) { return fname[0] ? base_of(fname) : "(untitled)"; }

/* ---- the report StarStereo writes when no other template is asked for: itself a template (report template FILE
   writes it out, a start for your own) ---- */
const char REPORT_GCT[] =
    ".gcs 1\n"
    ".# REPORT.GCT -- the report StarStereo writes when no other template is asked for. Its text lines are the\n"
    ".# report, Markdown; a line starting with a dot is GCS (Chapter 12: Reports, Chapter 14: Scripts).\n"
    "{head(1, \"Report\")}\n"
    "- {md(report.file)}\n"
    "- {md(\"computed by \" & report.who)}\n"
    ".if report.date <> \"\" then\n"
    "- {md(\"written \" & report.date)}\n"
    ".end if\n"
    ".data = \"the data: \" & report.rows & \" rows (\" & report.planes & \" planes, \" & report.lines & \" lines), \" _\n"
    ".     & \"fingerprint \" & report.fingerprint & \" (CRC-32 of each row's kind and attitude)\"\n"
    "- {md(data)}\n"
    "- {md(report.projection & \" net, lower hemisphere; planes as dip direction/dip, lines as trend/plunge\")}\n"
    ".if report.contour <> \"\" then\n"
    "- {md(\"contoured by \" & report.contour)}\n"
    ".end if\n"
    ".if not report.layered and report.history <> \"\" then\n"
    "- {md(\"made from its source: \" & left(report.history, 150))}\n"
    ".end if\n"
    "\n"
    ".figure 1\n"
    ".# each result, in the layers' order -- under its layer's name when there are several\n"
    ".last = -2\n"
    ".for each r in results()\n"
    ".  if report.layered and r.ds <> last then\n"
    ".    last = r.ds\n"
    "{head(2, r.layer)}\n"
    ".    if r.history <> \"\" then\n"
    "*Made from its source: {left(r.history, 150)}.*\n"
    "\n"
    ".    end if\n"
    ".  end if\n"
    ".  level = 2\n"
    ".  if report.layered then level = 3\n"
    "{head(level, r.title)}\n"
    ".  if r.stale then\n"
    "*Computed on other data: {r.rows} rows, fingerprint {r.fingerprint} -- not the data as it is now; run it again.*\n"
    "\n"
    ".  end if\n"
    ".  if r.script <> \"\" then\n"
    "*Made by the script {md(r.script)}.*\n"
    "\n"
    ".  end if\n"
    "{code(r.text)}\n"
    ".  for each n in r.figures\n"
    ".    figure n\n"
    ".  next\n"
    ".  if r.notes <> \"\" then\n"
    "**Notes:** {md(r.notes)}\n"
    "\n"
    ".  end if\n"
    ".next\n"
    ".refs = references()\n"
    ".if len(refs) > 0 then\n"
    "{head(2, \"References\")}\n"
    ".  for each ref in refs\n"
    "- {md(ref)}\n"
    ".  next\n"
    "\n"
    ".end if\n"
    "Every number above was computed by the program from the data with this fingerprint: the same data, the same program, the same numbers (the random draws start from fixed seeds).\n"
    ".if report.left_out > 0 then\n"
    ".  s = \"s\"\n"
    ".  if report.left_out == 1 then s = \"\"\n"
    "\n"
    "{md(\"(\" & report.left_out & \" result\" & s & \" left out of this report.)\")}\n"
    ".end if\n";

int report_writing = 0;                                  /* a template making a report (its functions work now) */
const char *report_who = "";
char report_error[1200];                                 /* the template's error, whole (msg has its first line) */

int report_write_with(const char *path, int rtf, const char *who, const char *tpl, int form, char *msg)
{
    int i, ok = 1, r;
    FILE *f;
    char *text = (char *)REPORT_GCT, *doc = 0, *p, dir[260];
    for (i = 0; i < nres && !results[i].text; i++) ;
    if (i == nres) { strcpy(msg, "nothing computed yet: open data, or run an analysis"); return 0; }
    {   int ord[MAXRES]; if (!res_report_order(ord)) { strcpy(msg, "every result is left out of the report: put one back in"); return 0; } }
    if (tpl) {                                           /* a template of the user's */
        long len;
        FILE *t = file_open(tpl, "rb");
        if (!t) { sprintf(msg, "can't open the template %.80s", tpl); return 0; }
        fseek(t, 0, SEEK_END); len = ftell(t); fseek(t, 0, SEEK_SET);
        if (!(text = (char *)malloc((size_t)len + 1))) { fclose(t); strcpy(msg, "no memory for the template"); return 0; }
        len = (long)fread(text, 1, (size_t)len, t); text[len] = 0;
        fclose(t);
    }
    {   const char *b = path, *q;
        for (q = path; *q; q++) if (*q == '/' || *q == '\\' || *q == ':') b = q + 1;
        sprintf(dir, "%.*s", (int)(b - path) < 250 ? (int)(b - path) : 250, path); }
    figdir = rtf ? dir : 0; nfigs = 0;
    report_writing = 1; report_who = who; report_error[0] = 0;
    r = gcs_template(text, tpl ? tpl : "REPORT.GCT", 0, 0, form, &doc, report_error, sizeof report_error);
    report_writing = 0;
    if (r == 2) { strcpy(msg, "the report is not written"); report_error[0] = 0; figdir = 0; if (tpl) free(text); return 0; }   /* (its form cancelled) */
    if (tpl) free(text);
    if (r) {
        char *nl = strchr(report_error, '\n');
        sprintf(msg, "%.110s", report_error);
        if (nl && nl - report_error < 110) msg[nl - report_error] = 0;
        for (i = 1; i <= nfigs; i++) { char fp[260]; fig_path(fp, i); file_remove(fp); }
        figdir = 0;
        return 0;
    }
    if (!(f = file_open(path, "wb"))) { free(doc); sprintf(msg, "can't write %.100s", path); figdir = 0; return 0; }
    if (!rtf) { for (p = doc; *p; p++) { if (*p == '\r') continue; if (*p == '\n') fputc('\r', f); fputc(*p, f); } }
    else {                                               /* RTF: the Markdown, written aside, converted (MDRTF.C) */
        FILE *w = tmpfile();
        if (!w) { fclose(f); free(doc); sprintf(msg, "can't write %.50s (no room for the Markdown it's made from)", path); figdir = 0; return 0; }
        for (p = doc; *p; p++) { if (*p == '\r') continue; if (*p == '\n') fputc('\r', w); fputc(*p, w); }
        rewind(w);
        ok = md_to_rtf(w, f, dir);
        fclose(w);
        for (i = 1; i <= nfigs; i++) { char fp[260]; fig_path(fp, i); file_remove(fp); }   /* (the RTF holds them now) */
    }
    figdir = 0;
    free(doc);
    if (fclose(f) || !ok) { sprintf(msg, "couldn't write %.100s", path); return 0; }
    sprintf(msg, "the report is in %.100s", path);
    return 1;
}
char report_tpl[260];                                    /* the template reports are made by ("": StarStereo's own) */
int report_write(const char *path, int rtf, const char *who, char *msg) { return report_write_with(path, rtf, who, report_tpl[0] ? report_tpl : 0, 1, msg); }   /* (the menus: someone there, a template's form if it has one) */
int report_tpl_check(const char *p, char *msg)          /* a template that can be used: there, and .gcs 1 its first line */
{
    FILE *f = file_open(p, "rb");
    char l[64];
    size_t k;
    if (!f) { sprintf(msg, "can't open the template %.80s", p); return 0; }
    k = fread(l, 1, sizeof l - 1, f); l[k] = 0;
    fclose(f);
    {   char *q = l;
        if ((unsigned char)q[0] == 0xEF && (unsigned char)q[1] == 0xBB) q += 3;
        while (*q == ' ' || *q == '\r' || *q == '\n') q++;
        if (strncmp(q, ".gcs 1", 6) && strncmp(q, ".GCS 1", 6)) { sprintf(msg, "%.80s: a template's first line is .gcs 1", p); return 0; } }
    return 1;
}
