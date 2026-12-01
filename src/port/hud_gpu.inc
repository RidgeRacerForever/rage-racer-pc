/* Present bundled own sprites after 3D processing, with one atlas upload per
 * device lifetime. Counter updates only change quads, never PNGs or textures. */
static int PrepareRaceArt(SDL_GPUDevice *device,SDL_GPUTextureFormat format){
 if(!EnsurePipeline(device,format))return 0;
 if(s_raceArtTexture)return 1;
 SDL_Surface *image=HudArtLoad();if(!image){fprintf(stderr,"rage-port: bundled HUD decode failed: %s\n",SDL_GetError());return 0;}
 OverlaySurface surface={.pixels=image->pixels,.w=image->w,.h=image->h};
 int ok=UploadTo(device,&s_raceArtTexture,&s_raceArtW,&s_raceArtH,&surface);SDL_DestroySurface(image);return ok;
}
static void DrawRaceArt(SDL_GPUCommandBuffer *command,SDL_GPURenderPass *pass,int width,int height,const HudRaceState *state){
 if(!s_raceArtTexture||width<1||height<1)return;
 float aspect=ModernPresentationAspect();int vw=width,vh=height;
 if((float)width/height>aspect)vw=(int)(height*aspect);else vh=(int)(width/aspect);
 if(vw<1||vh<1)return;
 float logicalWidth=720.0f*vw/vh;HudArtDraw draws[HUD_DRAW_CAPACITY];int count=HudBuildLayout(state,logicalWidth,draws,HUD_DRAW_CAPACITY);
 SDL_GPUViewport viewport={(width-vw)*.5f,(height-vh)*.5f,(float)vw,(float)vh,0,1};SDL_SetGPUViewport(pass,&viewport);
 SDL_Rect scissor={(width-vw)/2,(height-vh)/2,vw,vh};SDL_SetGPUScissor(pass,&scissor);
 SDL_BindGPUGraphicsPipeline(pass,s_pipeline);SDL_GPUTextureSamplerBinding binding={s_raceArtTexture,s_sampler};SDL_BindGPUFragmentSamplers(pass,0,&binding,1);
 for(int i=0;i<count;i++){
  const HudArtDraw *d=&draws[i];const HudArtRegion *r=HudArtGet(d->art);float a=d->alpha;
  OverlayQuad q={{2*d->x/logicalWidth-1,1-d->y/360,2*(d->x+d->w)/logicalWidth-1,1-(d->y+d->h)/360},
   {(float)r->x/s_raceArtW,(float)r->y/s_raceArtH,(float)(r->x+r->w)/s_raceArtW,(float)(r->y+r->h)/s_raceArtH},
   {((d->color>>16)&255)*a/255,((d->color>>8)&255)*a/255,(d->color&255)*a/255,a}};
  SDL_PushGPUVertexUniformData(command,0,&q,sizeof(q));SDL_DrawGPUPrimitives(pass,6,1,0,0);
 }
}
void PortRaceHudRenderTarget(SDL_GPUDevice *device,SDL_GPUCommandBuffer *command,SDL_GPUTexture *target,int width,int height){
 HudRaceState state;if(!PortRaceHudRead(&state)||!state.visible||!PrepareRaceArt(device,SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM))return;
 SDL_GPUColorTargetInfo color={0};color.texture=target;color.load_op=SDL_GPU_LOADOP_LOAD;color.store_op=SDL_GPU_STOREOP_STORE;
 SDL_GPURenderPass *pass=SDL_BeginGPURenderPass(command,&color,1,NULL);if(pass){DrawRaceArt(command,pass,width,height,&state);SDL_EndGPURenderPass(pass);}
}
