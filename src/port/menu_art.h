#ifndef RAGE_MENU_ART_H
#define RAGE_MENU_ART_H
#include <stdint.h>
/* Own artwork only: independent wireframe and the accepted 12 position assets. */
const uint8_t *MenuArtPixels(int id,int *x,int *y,int *w,int *h,int *stride);
#endif
