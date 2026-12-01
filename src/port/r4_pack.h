#ifndef RAGE_R4_PACK_H
#define RAGE_R4_PACK_H
#include "hd_download.h"
int R4PackInstall(const char *disc,HdDownloadProgress progress,void *context,char *error,size_t capacity);
int R4PackInstalled(HdPackState *state,char *error,size_t capacity);
#endif
