/* DOS TAK - settings forms shared by the text and graphics screens */
#ifndef FORMS_H
#define FORMS_H
#include "core.h"
enum { F_TEXT, F_INT, F_DBL, F_BOOL, F_CHOICE, F_LABEL };
typedef struct { const char *label; int type; void *p; int n; const char *const *choices; } FIELD;
#define MAXFIELDS 64
void field_text(const FIELD *f, char *out);
void field_set_text(FIELD *f, const char *s);
void field_cycle(FIELD *f, int dir);
int  forms_settings(FIELD *f);
void forms_settings_apply(const CONFIG *old);
int  forms_radio(FIELD *f);
void forms_radio_apply(const CONFIG *old);
#ifdef DOSTAK32
int  forms_map(FIELD *f);
void forms_map_apply(const CONFIG *old);
#endif
extern const char *COMS[];
extern int formsText;
#endif
