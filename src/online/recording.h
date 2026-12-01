#ifndef RAGE_ONLINE_RECORDING_H
#define RAGE_ONLINE_RECORDING_H
#include <stddef.h>
#include <stdint.h>
void OnlineRecordingOpen(void);
void OnlineRecordingClose(void);
void OnlineRecordingAppend(uint32_t tick,const uint8_t *frame,size_t size);
int OnlineRecordingReady(void);
int OnlineRecordingRewind(void);
int OnlineRecordingRead(uint32_t *tick,uint8_t *frame,size_t capacity);
#endif
