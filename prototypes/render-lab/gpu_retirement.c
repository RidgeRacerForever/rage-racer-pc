// Exercise the same completion ownership as the race without a disc or window.
#include <SDL3/SDL.h>
#include <stdio.h>

extern void *RenderLabRetainCommands(SDL_GPUCommandBuffer *);
extern bool RenderLabCommandsFinished(void *);
extern void RenderLabRetireCommands(void *,bool);
extern unsigned RenderLabBackingCount(SDL_GPUTexture *);
extern bool RenderLabWatchDisplay(SDL_GPUCommandBuffer *,unsigned,int,uint64_t);

static bool CheckDrawableRegistration(SDL_GPUDevice *device) {
    SDL_Window *window = SDL_CreateWindow("Metal regression",64,64,SDL_WINDOW_HIDDEN);
    bool claimed = window && SDL_ClaimWindowForGPUDevice(device,window);
    SDL_GPUCommandBuffer *cmd = claimed ? SDL_AcquireGPUCommandBuffer(device) : NULL;
    SDL_GPUTexture *drawable = NULL;
    bool ok = cmd && !RenderLabWatchDisplay(cmd,0,0,1) &&
              SDL_AcquireGPUSwapchainTexture(cmd,window,&drawable,NULL,NULL) &&
              drawable && RenderLabWatchDisplay(cmd,1,0,1);
    if (cmd) {
        if (drawable) {
            ok = SDL_SubmitGPUCommandBuffer(cmd) && ok;
            SDL_WaitForGPUIdle(device);
        } else {
            SDL_CancelGPUCommandBuffer(cmd);
        }
    }
    if (claimed) SDL_ReleaseWindowFromGPUDevice(device,window);
    if (window) SDL_DestroyWindow(window);
    fprintf(stderr,"Hidden Metal drawable registration: %s\n",ok ? "pass" : "fail");
    return ok;
}

int main(void) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    SDL_GPUDevice *device=SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL,false,"metal");
    if (!device) { SDL_Quit(); return 1; }
    SDL_GPUTextureCreateInfo target={
        .type=SDL_GPU_TEXTURETYPE_2D,.format=SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .width=4,.height=4,.layer_count_or_depth=1,.num_levels=1,.usage=SDL_GPU_TEXTUREUSAGE_SAMPLER};
    SDL_GPUTransferBufferCreateInfo upload={.size=64,.usage=SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD};
    SDL_GPUTexture *texture=SDL_CreateGPUTexture(device,&target);
    SDL_GPUTransferBuffer *buffer=SDL_CreateGPUTransferBuffer(device,&upload);
    void *pixels=buffer ? SDL_MapGPUTransferBuffer(device,buffer,false) : NULL;
    bool ok=texture && pixels;
    if (pixels) {
        SDL_memset(pixels,255,64);
        SDL_UnmapGPUTransferBuffer(device,buffer);
    }
    unsigned count=0;
    for (unsigned i=0;ok && i<256;++i) {
        SDL_GPUCommandBuffer *cmd=SDL_AcquireGPUCommandBuffer(device);
        SDL_GPUCopyPass *copy=cmd ? SDL_BeginGPUCopyPass(cmd) : NULL;
        if (!copy) {
            if (cmd) SDL_CancelGPUCommandBuffer(cmd);
            ok=false;
            break;
        }
        SDL_GPUTextureTransferInfo from={.transfer_buffer=buffer};
        SDL_GPUTextureRegion to={.texture=texture,.w=4,.h=4,.d=1};
        SDL_UploadToGPUTexture(copy,&from,&to,true);
        SDL_EndGPUCopyPass(copy);
        void *pending=RenderLabRetainCommands(cmd);
        ok=SDL_SubmitGPUCommandBuffer(cmd);
        while (ok && !RenderLabCommandsFinished(pending)) SDL_DelayNS(100000);
        RenderLabRetireCommands(pending,false);
        count=RenderLabBackingCount(texture);
        // SDL retires the previous command on the next submit, so two
        // backing textures suffice for this single outstanding upload.
        ok=ok && count<=2;
    }
    fprintf(stderr,"Metal upload retirement: %u backing textures, %s\n",count,ok?"pass":"fail");
    ok = CheckDrawableRegistration(device) && ok;
    if (buffer) SDL_ReleaseGPUTransferBuffer(device,buffer);
    if (texture) SDL_ReleaseGPUTexture(device,texture);
    SDL_DestroyGPUDevice(device);
    SDL_Quit();
    return ok ? 0 : 1;
}
