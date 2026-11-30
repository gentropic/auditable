/* RESULT.C -- results as things in the document (RESULT.H) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "result.h"
#include "report.h"
#include "doc.h"

result results[MAXRES];
int nres = 0;
int res_made = -1;
char res_script[120];
void (*res_hook)(int what, int uid) = 0;
static int next_uid = 1;

static char *dup(const char *s) { char *d; if (!s || !*s) return 0; d = (char *)malloc(strlen(s) + 1); if (d) strcpy(d, s); return d; }

int res_same_title(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) { char x = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a, y = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b; if (x != y) return 0; }
    return *a == *b;
}

unsigned long res_fingerprint(int ds)
{
    unsigned long fp;
    int keep = active, other = ds >= 0 && ds < ndocs && ds != active;
    if (other) doc_select(ds);
    fp = report_fingerprint();
    if (other) doc_select(keep);
    return fp;
}
int res_stale(int i)
{
    long rws;
    int keep = active, other = results[i].ds >= 0 && results[i].ds < ndocs && results[i].ds != active;
    unsigned long fp;
    if (results[i].ds >= ndocs) return 1;                /* (its dataset gone) */
    if (other) doc_select(results[i].ds);
    fp = report_fingerprint(); rws = nrows;
    if (other) doc_select(keep);
    return fp != results[i].fp || rws != results[i].rows;
}

int res_new(int kind, const char *title)
{
    result *r;
    if (nres == MAXRES) return -1;
    r = &results[nres];
    memset(r, 0, sizeof *r);
    r->kind = kind;
    r->uid = next_uid++;
    r->ds = ndocs ? active : -1;
    strncpy(r->title, title, sizeof r->title - 1);
    strncpy(r->name, title, sizeof r->name - 1);
    r->fp = report_fingerprint(); r->rows = nrows;
    return nres++;
}
void res_text(int i, const char *text)
{
    free(results[i].text); results[i].text = dup(text);
    strcpy(results[i].script, res_script);              /* (made by a script, or by hand: the stamp follows the account) */
    if (res_hook) res_hook(1, results[i].uid);
}
void res_notes(int i, const char *notes) { free(results[i].notes); results[i].notes = dup(notes); }
void res_free_pay(int i)
{
    if (results[i].kind == RK_KIN && results[i].pay) kin_free((kin_result *)results[i].pay);
    free(results[i].pay); results[i].pay = 0;
}
void res_remove(int i)
{
    if (i < 0 || i >= nres) return;
    if (res_hook) res_hook(0, results[i].uid);
    res_free_pay(i); free(results[i].text); free(results[i].notes);
    memmove(&results[i], &results[i + 1], (size_t)(nres - i - 1) * sizeof results[0]);
    nres--;
}
void res_clear(void) { while (nres) res_remove(nres - 1); }
void res_dataset_gone(int ds)
{
    int i;
    for (i = nres - 1; i >= 0; i--) if (results[i].ds == ds) res_remove(i);
    for (i = 0; i < nres; i++) if (results[i].ds > ds) results[i].ds--;
}
void res_detached(int ds) { int i; for (i = 0; i < nres; i++) if (results[i].ds == ds) results[i].ds = -1; }

static int same_spec(int kind, const void *a, const void *b)
{
    if (kind == RK_KIN) { const kin_spec *x = (const kin_spec *)a, *y = (const kin_spec *)b; return x->dd == y->dd && x->dip == y->dip && x->phi == y->phi && x->lat == y->lat && x->nolim == y->nolim &&
                                (x->tlat > 0 ? x->tlat : 30L << 16) == (y->tlat > 0 ? y->tlat : 30L << 16); }
    if (kind == RK_ROSE || kind == RK_HIST) { const rose_spec *x = (const rose_spec *)a, *y = (const rose_spec *)b;
        return x->what == y->what && x->bidir == y->bidir && x->area == y->area && x->weighted == y->weighted && x->width == y->width &&
               x->offset == y->offset && x->kernel == y->kernel && x->fill == y->fill; }
    if (kind == RK_UNC) { const unc_spec *x = (const unc_spec *)a, *y = (const unc_spec *)b; return x->saz == y->saz && x->sdip == y->sdip && x->draws == y->draws; }
    return 0;
}
int res_into = -1;
int res_for(int kind, const void *spec, const char *title)
{
    int i, ds = ndocs ? active : -1;
    if (res_into >= 0 && res_into < nres && results[res_into].kind == kind) {   /* (STAR93's Apply: that result, its settings changed) */
        i = res_into; res_into = -1;
        res_free_pay(i);
        results[i].fp = report_fingerprint(); results[i].rows = nrows;
        if (kind == RK_KIN) results[i].spec.kin = *(const kin_spec *)spec;
        else if (kind == RK_UNC) results[i].spec.unc = *(const unc_spec *)spec;
        else results[i].spec.rose = *(const rose_spec *)spec;
        return i;
    }
    res_into = -1;
    for (i = 0; i < nres; i++) if (results[i].kind == kind && results[i].ds == ds && same_spec(kind, &results[i].spec, spec)) {
        res_free_pay(i);
        results[i].fp = report_fingerprint(); results[i].rows = nrows;
        return i;
    }
    if ((i = res_new(kind, title)) < 0) return -1;
    if (kind == RK_KIN) results[i].spec.kin = *(const kin_spec *)spec;
    else if (kind == RK_UNC) results[i].spec.unc = *(const unc_spec *)spec;
    else results[i].spec.rose = *(const rose_spec *)spec;
    return i;
}
int res_latest(int kind) { int i; for (i = nres - 1; i >= 0; i--) if (results[i].kind == kind) return i; return -1; }
int res_shown(int kind, int from) { int i; for (i = from < 0 ? 0 : from; i < nres; i++) if (results[i].kind == kind && results[i].shown && results[i].pay) return i; return -1; }
int res_charts_many = 0;
void res_show_only(int i)
{
    int k, chart = results[i].kind == RK_ROSE || results[i].kind == RK_HIST;
    if (chart && res_charts_many) { results[i].shown = 1; return; }   /* (STAR93: each chart its own tab) */
    for (k = 0; k < nres; k++) {
        int kchart = results[k].kind == RK_ROSE || results[k].kind == RK_HIST;
        if (k != i && (chart ? kchart : results[k].kind == results[i].kind)) results[k].shown = 0;
    }
    results[i].shown = 1;
}
void res_hide_charts(void) { int i; for (i = 0; i < nres; i++) if (results[i].kind == RK_ROSE || results[i].kind == RK_HIST) results[i].shown = 0; }
int res_report_order(int *out)
{
    int k = 0, i, j, nt, seen[MAXRES];
    for (i = 0; i < nres; i++) seen[i] = 0;
    if (nlayers) {
        tree_row t[MAXDS + MAXGRP];
        nt = doc_tree(t, MAXDS + MAXGRP);
        for (j = 0; j < nt; j++) if (!t[j].isgroup)
            for (i = 0; i < nres; i++) if (!seen[i] && results[i].ds == layers[t[j].index].ds) { seen[i] = 1; if (results[i].text && !results[i].omit) out[k++] = i; }
    }
    for (i = 0; i < nres; i++) if (!seen[i] && results[i].text && !results[i].omit) out[k++] = i;   /* (no dataset: STAR30's, or a layer gone) */
    return k;
}
int res_accounts(void) { int i, k = 0; for (i = 0; i < nres; i++) if (results[i].text) k++; return k; }
int res_chart(void) { int i; for (i = 0; i < nres; i++) if ((results[i].kind == RK_ROSE || results[i].kind == RK_HIST) && results[i].shown && results[i].pay) return i; return -1; }

void report_add(const char *title, const char *text)
{
    char t[40];
    int i, ds = ndocs ? active : -1;
    strncpy(t, title, sizeof t - 1); t[sizeof t - 1] = 0;
    if (!strncmp(t, "Report", 6)) strcpy(t, "Statistics");   /* (STAR93's "Report - StarStereo 93", STAR30's "Report") */
    if (res_same_title(t, "Results") || res_same_title(t, "Figures")) return;   /* (the lists of them are not accounts) */
    for (i = 0; i < nres; i++)                           /* its own result's account (a slope, a rose -- any of them): there */
        if (results[i].ds == ds && res_same_title(results[i].title, t) && results[i].text && !strcmp(results[i].text, text)) return;
    for (i = nres - 1; i >= 0; i--) {
        if (results[i].ds != ds || !res_same_title(results[i].title, t)) continue;
        if (results[i].kind == RK_TEXT) {                /* the latest of this account replaces the one before */
            res_text(i, text);
            results[i].fp = report_fingerprint(); results[i].rows = nrows;
            return;
        }
        break;
    }
    if ((i = res_new(RK_TEXT, t)) >= 0) res_text(i, text);
}
