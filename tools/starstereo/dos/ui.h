/*
 * UI.H -- StarStereo's menus and dialogs, in the manner of the day: a menu
 * bar with pull-downs and submenus (F10 or Alt + its letter), grey boxes with
 * double frames and shadows, a status line naming the keys. Everything draws
 * into a framebuffer over a copy of the screen underneath (`base`).
 */
#ifndef UI_H
#define UI_H

#include "gfx.h"

enum {
    CMD_NONE, CMD_OPEN, CMD_SAVE, CMD_SAVEAS, CMD_NEW, CMD_PCX, CMD_EXIT,
    CMD_TABLE, CMD_INSROW, CMD_DELROW, CMD_CURMODE, CMD_CURADD,
    CMD_POINTS, CMD_CIRCLES, CMD_STATS, CMD_SCR12, CMD_SCRX,
    CMD_SCHMIDT, CMD_WULFF, CMD_COFF, CMD_CKAMB, CMD_CPCT,
    CMD_OFPLANES, CMD_OFLINES, CMD_REPORT, CMD_KEYS, CMD_ABOUT, CMD_UNDO, CMD_REDO,
    CMD_SELALL, CMD_SELNONE, CMD_SELINV, CMD_SELEXPR, CMD_SELDEL, CMD_CORE,
    CMD_FOLD, CMD_BLIND, CMD_ROTATE, CMD_CLEAROV, CMD_WEIGHTS, CMD_CONE, CMD_SETS, CMD_CMDLINE, CMD_KENT, CMD_BINGHAM, CMD_G0, CMD_G1, CMD_G2, CMD_G3, CMD_G4, CMD_G5, CMD_G6, CMD_G7, CMD_G8, CMD_G9, CMD_FAULTS, CMD_CDIH, CMD_SLIP, CMD_PTAX, CMD_STRESS, CMD_TEND, CMD_MOHR, CMD_PHASES, CMD_KIN, CMD_ROSE, CMD_HIST, CMD_UNC, CMD_SAVEREP, CMD_CMOD, CMD_CKER, CMD_CKAL, CMD_CFILL, CMD_CSPH, CMD_RUNSCR, CMD_REPTPL
};

void ui_menubar(gfx *g, int open);                     /* the bar, with menu `open` highlighted (-1 none) */
int  ui_menu(gfx *g, const gfx *base, int start);     /* runs the menus from menu `start`; the command chosen, or 0 */
int  ui_menu_of(int letter);                           /* the menu Alt + this letter opens, or -1 */
void ui_status(gfx *g, const char *s);                 /* the bottom line; key names in red */
void ui_box(gfx *g, int x, int y, int w, int h, const char *title);   /* in pixels */
int  ui_ask(gfx *g, const gfx *base, const char *title, const char *text, const char *buttons);  /* "Yes|No|Cancel": the button's first letter, lower case; 0 on Esc */
int  ui_input(gfx *g, const gfx *base, const char *title, const char *prompt, char *buf, int max);
void ui_textbox(gfx *g, const gfx *base, const char *title, const char *text);
void ui_progress(gfx *g, const char *title, int done, int total);
void ui_splash(gfx *g, const gfx *base);
void ui_restore(gfx *g, const gfx *base);
void ui_damage(int x0, int y0, int x1, int y1);       /* this was drawn over */
void ui_begin(void);                                   /* damage: from nothing */
void ui_heal(gfx *g, const gfx *base);                 /* the damage, back from the frame underneath */
void ui_flush(gfx *g);                                 /* the damage, to the screen */
void ui_end(gfx *g, const gfx *base);                  /* healed, sent, forgotten */
int  ui_checked(int cmd);                              /* in app: is this item on (a toggle, or the chosen one of a group) */
const char *ui_command_of(int cmd);                    /* in app: the item as a command line (the menus show it), or 0 */
/* the command line, on the status line: 1 Enter (buf what was typed, maybe nothing), 0 Esc. Up/Down: hist[0..nhist) */
int  ui_cmdline(gfx *g, const gfx *base, char *buf, int max, char (*hist)[80], int nhist);

/* the file browser (BROWSE.C): a file, picked or typed. save: a new name is fine, and an old one is asked about */
int  browse(gfx *g, const gfx *base, const char *title, char *path, int save);

/* a GCS script's parameters as a form (GCS.H): 1 Run (each field checked), 0 Esc */
#include "gcs.h"
int  ui_form(gfx *g, const gfx *base, const char *title, gcs_field *f, int n);

#endif
