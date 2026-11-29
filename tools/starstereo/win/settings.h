/* SETTINGS.H -- STAR93.INI (see SETTINGS.C) */
#ifndef SETTINGS_H
#define SETTINGS_H

#define NRECENT 4

void ini_open(void);                     /* where the INI is: %APPDATA%\StarStereo, or the Windows directory */
const char *ini_file(void);
int  ini_int(const char *key, int def);
void ini_set_int(const char *key, int v);
void ini_str(const char *key, char *out, int size);
void ini_set_str(const char *key, const char *v);
void ini_recent(int k, char *out, int size);   /* the k-th most recent file ("" if none) */
void ini_recent_add(const char *path);

#endif
