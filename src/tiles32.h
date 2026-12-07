/* DOS TAK 32-bit - map tiles */
#ifndef TILES32_H
#define TILES32_H
#include "gfx.h"
#define LAYER_HYDRO 4
typedef struct { PIX px[65536]; unsigned char *alpha; } TILE;   /* alpha only for the hydro overlay */
extern char tileUrl[200];
const char *layer_label(int l);
const TILE *tile_get(int layer, int z, int x, int y, int request);
int  tiles_poll(void);
void tiles_status(char *out);
void tiles_reset(void);
void tiles_clear_queue(void);
long bulk_count(double n, double s, double w, double e, int z0, int z1);
void bulk_start(int layer, int hydro, double n, double s, double w, double e, int z0, int z1);
void bulk_start_list(int layer, int hydro, int *list, long n);   /* z,x,y triples, malloc'd */
void bulk_cancel(void);
int  bulk_running(void);
void bulk_progress(long *done, long *total, long *fails);
#endif
