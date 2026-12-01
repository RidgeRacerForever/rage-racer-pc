// First integration path. CPU readback also provides a reference for shared-texture interop.
extern bool RenderLabFrame(const RenderWorld*,const RagePortConfig*,int,int,int,int,uint8_t*,void*,void*,void*);
extern void RenderLabReset(void);
extern void RenderLabDetachTargets(void);
static SDL_GPUTransferBuffer *s_labTransfer;
static const RenderWorld *s_labWorld;
extern void RenderLabTraceCompletion(SDL_GPUCommandBuffer*,unsigned,int,int);
extern bool RenderLabWatchDisplay(SDL_GPUCommandBuffer*,unsigned,int,uint64_t);
extern void RenderLabTracePools(SDL_GPUCommandBuffer*,SDL_GPUTexture*,SDL_GPUTexture*);
extern void* RenderLabRetainCommands(SDL_GPUCommandBuffer*);
extern bool RenderLabCommandsFinished(void*);
extern void RenderLabRetireCommands(void*,bool);
static void *s_labPending;
static bool LabPipelined(void) {
    return !getenv("RR_LAB_SYNC_HANDOFF") &&
           !getenv("RR_LAB_CPU_TRANSFER") && s_device &&
           !strcmp(SDL_GetGPUDeviceDriver(s_device),"metal");
}
bool RenderLabWaitForReaders(void) { return SDL_WaitForGPUIdle(s_device); }
static void LabReleasePending(bool wait) {
    if (!s_labPending) return;
    RenderLabRetireCommands(s_labPending,wait);
    s_labPending=NULL;
}
static bool UploadLabWorld(SDL_GPUCommandBuffer *cmd) {
    if (!getenv("RR_LAB_CPU_TRANSFER") && !strcmp(SDL_GetGPUDeviceDriver(s_device),"metal")) {
        static unsigned poolFrames;
        if (s_profileTiming && (++poolFrames % 120)==0)
            RenderLabTracePools(cmd,s_ownedSampledVram,s_target);
        /* The HUD loads these same color targets after Filament finishes.
         * Wait for the previous SDL command buffer before reusing them. */
        Uint64 start=s_profileTiming ? SDL_GetTicksNS() : 0;
        bool pipelined=LabPipelined();
        if (!pipelined && !RenderLabWaitForReaders()) return false;
        if (s_profileTiming) {
            double waitMs=(SDL_GetTicksNS()-start)/1000000.0;
            if (waitMs>20.0)
                fprintf(stderr,"filament-stall frame=%llu sdl_idle_ms=%.2f\n",
                        (unsigned long long)s_labWorld->frame,waitMs);
        }
        return RenderLabFrame(s_labWorld,&s_config,s_targetW,s_targetH,s_mirrorTargetW,s_mirrorTargetH,
                              NULL,s_target,s_mirrorTarget,pipelined ? cmd : NULL);
    }
    if (!s_labTransfer) {

        SDL_GPUTransferBufferCreateInfo info = {
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
            .size = 4u*((Uint32)s_targetW*s_targetH+(Uint32)s_mirrorTargetW*s_mirrorTargetH)
        };
        s_labTransfer = SDL_CreateGPUTransferBuffer(s_device,&info);
    }
    if (!s_labTransfer) return false;
    uint8_t *pixels = SDL_MapGPUTransferBuffer(s_device,s_labTransfer,true);
    if (!pixels) return false;
    bool ok = RenderLabFrame(s_labWorld,&s_config,s_targetW,s_targetH,s_mirrorTargetW,s_mirrorTargetH,pixels,NULL,NULL,NULL);
    SDL_UnmapGPUTransferBuffer(s_device,s_labTransfer);
    if (!ok) return false;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) return false;
    SDL_GPUTextureTransferInfo src = {.transfer_buffer=s_labTransfer};
    SDL_GPUTextureRegion dst = {.texture=s_target,.w=s_targetW,.h=s_targetH,.d=1};
    SDL_UploadToGPUTexture(copy,&src,&dst,true);
    if (s_labWorld->hasMirrorCamera && s_labWorld->mirrorActive) {
        src.offset = (Uint32)s_targetW*s_targetH*4u;
        dst.texture = s_mirrorTarget;
        dst.w = s_mirrorTargetW;
        dst.h = s_mirrorTargetH;
        SDL_UploadToGPUTexture(copy,&src,&dst,true);
    }
    SDL_EndGPUCopyPass(copy);
    return true;
}
