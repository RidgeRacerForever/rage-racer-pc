#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc,char **argv) {
    if(argc!=3)return 1;
    if(!strcmp(argv[1],"write")||!strcmp(argv[1],"write-music-region")||!strcmp(argv[1],"write-atlas")||!strcmp(argv[1],"write-sky")||!strcmp(argv[1],"write-transparent-sky")) {
        int transparent=!strcmp(argv[1],"write-transparent-sky");
        int atlas=!strcmp(argv[1],"write-atlas")||!strcmp(argv[1],"write-sky")||transparent;
        int music=!strcmp(argv[1],"write-music-region");
        SDL_Surface *surface=SDL_CreateSurface(music?736:atlas?1024:448,music?80:atlas?1024:64,SDL_PIXELFORMAT_RGBA32);
        if(!surface)return 2;
        for(int y=0;y<surface->h;y++)for(int x=0;x<surface->w;x++) {
            uint8_t *p=(uint8_t *)surface->pixels+y*surface->pitch+x*4;
            p[0]=(x&1)?255:0;p[1]=(x&1)?0:255;p[2]=0;p[3]=255;
            if(transparent)memset(p,0,4);
        }
        int ok=SDL_SavePNG(surface,argv[2]);
        SDL_DestroySurface(surface);
        return ok?0:3;
    }
    int music=!strcmp(argv[1],"check-music");
    if(strcmp(argv[1],"check")&&!music)return 4;
    FILE *file=fopen(argv[2],"rb");
    int width,height,max;
    if(!file)return 5;
    if(fscanf(file,"P6 %d %d %d",&width,&height,&max)!=3||
       width!=1280||height!=960||max!=255||fgetc(file)!='\n') {
        fclose(file);return 6;
    }
    unsigned char row[1280*3];
    if (!strcmp(argv[1], "check")) {
        /* The native menu owns its text now. Retired ui.title overrides must
         * neither replace its labels nor suppress the selected row. */
        if (fseek(file, 330L*width*3, SEEK_CUR) || fread(row,1,sizeof(row),file)!=sizeof(row)) {
            fclose(file); return 7;
        }
        fclose(file);
        int ink=0, selected=0;
        for (int x=110; x<496; ++x) {
            const unsigned char *p=row+x*3;
            ink += p[0]>170 && p[1]>160 && p[2]>150;
            selected += p[0]>100 && p[0]>p[1]*3/2 && p[1]>20;
        }
        if (ink<5 || selected<150) {
            fprintf(stderr,"Native menu label/selection missing: ink=%d selected=%d\n",ink,selected);
            return 8;
        }
        return 0;
    }
    /* Round-screen caption: 184x20 source texels, at 4x presentation. */
    if(fseek(file,360L*width*3,SEEK_CUR)||fread(row,1,sizeof(row),file)!=sizeof(row)){fclose(file);return 7;}
    fclose(file);
    for(int x=272;x<1008;x++){
        const unsigned char *p=row+x*3;
        if(p[(x&1)?0:1]<240||p[(x&1)?1:0]>15||p[2]>15){
            fprintf(stderr,"HD Music Select detail lost at x=%d: %u,%u,%u\n",x,p[0],p[1],p[2]);return 8;
        }
    }
    return 0;
}
