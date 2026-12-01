// Private experiment linked only into the Filament executables. Compile against the
// pinned SDL implementation so the texture layout cannot silently drift out of sync.
#define MetalDriver RenderLabUnusedMetalDriver
#include "../../external/psyz/external/SDL/src/gpu/metal/SDL_gpu_metal.m"
#ifndef SDL_GPU_METAL
#error This experiment requires SDL's Metal backend
#endif
intptr_t RenderLabRetainMetalTexture(SDL_GPUTexture *texture) {
    MetalTextureContainer *container = (MetalTextureContainer *)texture;
    return (intptr_t)CFBridgingRetain(container->activeTexture->handle);
}

void *RenderLabMetalCommands(SDL_GPUCommandBuffer *cmd) {
    return (__bridge void *)((MetalCommandBuffer *)cmd)->handle;
}

unsigned RenderLabBackingCount(SDL_GPUTexture *texture) {
    return texture ? ((MetalTextureContainer*)texture)->textureCount : 0;
}

void *RenderLabRetainCommands(SDL_GPUCommandBuffer *cmd) {
    return (void*)CFBridgingRetain(((MetalCommandBuffer*)cmd)->handle);
}

bool RenderLabCommandsFinished(void *handle) {
    id<MTLCommandBuffer> cmd=(__bridge id<MTLCommandBuffer>)handle;
    return cmd.status==MTLCommandBufferStatusCompleted || cmd.status==MTLCommandBufferStatusError;
}

void RenderLabRetireCommands(void *handle,bool wait) {
    id<MTLCommandBuffer> cmd=CFBridgingRelease(handle);
    if(wait) [cmd waitUntilCompleted];
    if(cmd.status==MTLCommandBufferStatusError)
        fprintf(stderr,"Metal HUD submission failed: %s\n",cmd.error.localizedDescription.UTF8String);
}

void RenderLabTracePools(SDL_GPUCommandBuffer *cmd,SDL_GPUTexture *vram,SDL_GPUTexture *target) {
    MetalRenderer *renderer=((MetalCommandBuffer*)cmd)->renderer;
    fprintf(stderr,"filament-pools allocated_mb=%.1f queued=%u free=%u uniforms=%u vram_copies=%u targets=%u\n",
            (double)renderer->device.currentAllocatedSize/(1024.0*1024.0),
            renderer->submittedCommandBufferCount,renderer->availableCommandBufferCount,
            renderer->uniformBufferPoolCount,RenderLabBackingCount(vram),RenderLabBackingCount(target));
}

void RenderLabTraceCompletion(SDL_GPUCommandBuffer *cmd, unsigned frame, int scene, int point) {
    MetalCommandBuffer *buffer = (MetalCommandBuffer *)cmd;
    [buffer->handle addCompletedHandler:^(id<MTLCommandBuffer> completed) {
        const double gpuEnd = completed.GPUEndTime;
        fprintf(stderr, "benchmark-frame frame=%u scene=%d point=%d end_ns=%llu hud_gpu_ms=%.3f gpu_end_ns=%llu\n",
                frame, scene, point, (unsigned long long)SDL_GetTicksNS(),
                (gpuEnd - completed.GPUStartTime) * 1000.0,
                (unsigned long long)(gpuEnd * 1e9));
    }];
}

// SDL has already acquired the drawable by the time the overlay pass runs.
// Timestamp the recording on the host and the actual scanout in its callback.
bool RenderLabWatchDisplay(SDL_GPUCommandBuffer *cmd, unsigned frame, int point,
                           uint64_t session) {
    MetalCommandBuffer *buffer = (MetalCommandBuffer *)cmd;
    if (!buffer->windowDataCount) return false;
    id<CAMetalDrawable> drawable = buffer->windowDatas[0]->drawable;
    if (!drawable) return false;
    CFTimeInterval recorded = CACurrentMediaTime();
    [drawable addPresentedHandler:^(id<MTLDrawable> shown) {
        static SDL_SpinLock lock;
        static uint64_t currentSession;
        static CFTimeInterval lastPresentation, lastRecording;
        static unsigned intervals, over25ms;
        static double longest;
        CFTimeInterval now = shown.presentedTime;
        if (!(now > 0)) return;
        SDL_LockSpinlock(&lock);
        if (session < currentSession || now <= lastPresentation) {
            SDL_UnlockSpinlock(&lock);
            return;
        }
        bool first = currentSession != session;
        if (first) {
            currentSession = session;
            intervals = over25ms = 0;
            longest = 0;
        }
        double interval = first ? 0 : (now-lastPresentation)*1000;
        double hostInterval = first ? 0 : (recorded-lastRecording)*1000;
        lastPresentation = now;
        lastRecording = recorded;
        if (!first) {
            ++intervals;
            if (interval > 25) ++over25ms;
            if (interval > longest) longest = interval;
        }
        bool report = intervals == 600;
        double windowMax = longest;
        unsigned windowSlow = over25ms;
        if (report) {
            intervals = over25ms = 0;
            longest = 0;
        }
        SDL_UnlockSpinlock(&lock);
        if (first)
            fprintf(stderr,"filament-display-start frame=%u point=%d\n",frame,point);
        if (interval > 35)
            fprintf(stderr,"filament-display-stall frame=%u point=%d interval_ms=%.2f host_interval_ms=%.2f record_to_screen_ms=%.2f\n",
                    frame,point,interval,hostInterval,(now-recorded)*1000);
        if (report)
            fprintf(stderr,"filament-display frames=600 point=%d over_25ms=%u worst_ms=%.2f\n",
                    point,windowSlow,windowMax);
    }];
    return true;
}
