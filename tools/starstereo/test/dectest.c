/* DECTEST.C -- core/dec.c driven by lines on stdin ("op a [b]"), one answer a line on stdout: a number as
   [-]DIGITSeEXP (its coefficient without trailing zeros), inf, -inf or nan; then !OVERFLOW / !DIVZERO / !DOMAIN when
   the operation raised that flag (its value is still the standard's); ERR:BIG has no value. dectest.mjs
   feeds it Python's cases (dectest.py) and compares. Text ops: text, print, fmt N. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dec.h"

static void out(int s, const dec *r)
{
    static const char *const E[] = { "", "OVERFLOW", "DIVZERO", "DOMAIN", "BIG" };
    char d[24];
    if (s == DEC_BIG) { printf("ERR:BIG\n"); return; }           /* (the one code with no value) */
    if (dec_isnan(r)) printf("nan");
    else if (dec_isinf(r)) printf("%s", r->neg ? "-inf" : "inf");
    else if (dec_is_zero(r)) printf("0");
    else {
        if (r->hi) sprintf(d, "%lu%08lu", (unsigned long)r->hi, (unsigned long)r->lo); else sprintf(d, "%lu", (unsigned long)r->lo);
        printf("%s%se%d", r->neg ? "-" : "", d, r->e);
    }
    if (s) printf("!%s", E[s]);                                  /* value!FLAG: the value the standard gives, and its flag */
    printf("\n");
}
static int num(const char *t, dec *r) { int u, s = dec_parse(t, &u, r); if (!u || t[u]) { printf("BADINPUT %s\n", t); return 0; } return s == DEC_OK; }

int main(void)
{
    char line[400], op[16], a[200], b[200];
    dec x, y, r;
    while (fgets(line, sizeof line, stdin)) {
        int n = sscanf(line, "%15s %199s %199s", op, a, b), s = 0;
        if (n < 2) continue;
        if (!strcmp(op, "parse")) { int u; s = dec_parse(a, &u, &r); out(s, &r); continue; }
        if (!num(a, &x)) { if (!strcmp(op, "parse")) continue; printf("ERR:OVERFLOW\n"); continue; }
        if (n > 2 && strcmp(op, "fmt") && strcmp(op, "round") && !num(b, &y)) { printf("ERR:OVERFLOW\n"); continue; }
        if (!strcmp(op, "add")) s = dec_add(&x, &y, &r);
        else if (!strcmp(op, "sub")) s = dec_sub(&x, &y, &r);
        else if (!strcmp(op, "mul")) s = dec_mul(&x, &y, &r);
        else if (!strcmp(op, "div")) s = dec_div(&x, &y, &r);
        else if (!strcmp(op, "mod")) s = dec_mod(&x, &y, &r);
        else if (!strcmp(op, "idiv")) s = dec_idiv(&x, &y, &r);
        else if (!strcmp(op, "pow")) s = dec_pow(&x, &y, &r);
        else if (!strcmp(op, "sqrt")) s = dec_sqrt(&x, &r);
        else if (!strcmp(op, "exp")) s = dec_exp(&x, &r);
        else if (!strcmp(op, "ln")) s = dec_ln(&x, &r);
        else if (!strcmp(op, "log10")) s = dec_log10(&x, &r);
        else if (!strcmp(op, "sin")) s = dec_sin(&x, &r);
        else if (!strcmp(op, "cos")) s = dec_cos(&x, &r);
        else if (!strcmp(op, "tan")) s = dec_tan(&x, &r);
        else if (!strcmp(op, "asin")) s = dec_asin(&x, &r);
        else if (!strcmp(op, "acos")) s = dec_acos(&x, &r);
        else if (!strcmp(op, "atan2")) s = dec_atan2(&x, &y, &r);
        else if (!strcmp(op, "floor")) s = dec_floor(&x, &r);
        else if (!strcmp(op, "ceil")) s = dec_ceil(&x, &r);
        else if (!strcmp(op, "round")) s = dec_round(&x, atoi(b), &r);
        else if (!strcmp(op, "cmp")) { printf("%d\n", dec_cmp(&x, &y)); continue; }
        else if (!strcmp(op, "text")) { char t[DEC_TEXT]; dec_text(&x, t); printf("%s\n", t); continue; }
        else if (!strcmp(op, "print")) { char t[DEC_TEXT]; dec_print(&x, t); printf("%s\n", t); continue; }
        else if (!strcmp(op, "fmt")) { char t[500]; if (!dec_fmt(&x, atoi(b), t, sizeof t)) strcpy(t, "NOROOM"); printf("%s\n", t); continue; }
        else if (!strcmp(op, "fix")) { s32 v; s = dec_to_fix(&x, 16, &v); if (s) printf("ERR:%s\n", s == DEC_OVERFLOW ? "OVERFLOW" : "DOMAIN"); else { dec_from_fix(&r, v, 16, 4); out(0, &r); } continue; }
        else { printf("BADOP %s\n", op); continue; }
        out(s, &r);
    }
    return 0;
}
