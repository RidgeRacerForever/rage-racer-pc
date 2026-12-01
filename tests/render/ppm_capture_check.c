#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static unsigned char *ReadPPM(const char *path, unsigned *width, unsigned *height) {
    FILE *file = fopen(path, "rb");
    char magic[16], dimensions[64], maximum[16];
    unsigned char *pixels = NULL;
    size_t size;
    if (!file || !fgets(magic, sizeof(magic), file) ||
        !fgets(dimensions, sizeof(dimensions), file) ||
        !fgets(maximum, sizeof(maximum), file) || strcmp(magic, "P6\n") ||
        strcmp(maximum, "255\n") || sscanf(dimensions, "%u %u", width, height) != 2 ||
        !*width || !*height || *width > SIZE_MAX / (3u * *height)) goto fail;
    size = (size_t)*width * *height * 3u;
    pixels = malloc(size);
    if (!pixels || fread(pixels, 1, size, file) != size || fgetc(file) != EOF) goto fail;
    fclose(file);
    return pixels;
fail:
    if (file) fclose(file);
    free(pixels);
    return NULL;
}
static int SkyRollGradient(const unsigned char *pixels, unsigned width, unsigned height) {
    if (width != 1706 || height != 960) return 0;
    unsigned black = 0;
    for (size_t i = 0; i < (size_t)width * height; ++i) {
        const unsigned char *p = pixels + i * 3;
        black += p[0] < 4 && p[1] < 4 && p[2] < 4;
    }
    fprintf(stderr, "rolled sky gradient uncovered black pixels=%u\n", black);
    return black == 0;
}
static int Waterfall(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned bright = 0;
    if (width != 320 || height != 240) return 0;
    for (unsigned y = 60; y < 135; ++y) for (unsigned x = 35; x < 210; ++x) {
        const unsigned char *pixel = pixels + ((size_t)y * width + x) * 3u;
        bright += pixel[0] > 150 && pixel[1] > 150 && pixel[2] > 120;
    }
    if (bright < 3000) fprintf(stderr, "classic waterfall disappeared: %u pixels\n", bright);
    return bright >= 3000;
}
/* The central sheet must cover the cliff, as in the retail painter order. */
static int NativeWaterfall(const unsigned char *pixels,unsigned width,unsigned height) {
    if(width!=1706||height!=960)return 0;
    /* The chase camera can shift the sheet horizontally. Search for one
     * contiguous 35-pixel strip on the central cascade at the same height. */
    enum { stripWidth = 35, left = 480, right = 665 };
    unsigned columns[right - left] = {0};
    unsigned covered = 0, best = 0;
    for (unsigned x = left; x < right; ++x) {
        for (unsigned y = 350; y < 620; ++y) {
            const unsigned char *p = pixels + ((size_t)y * width + x) * 3u;
            columns[x - left] += p[0] > 140 && p[1] > 140 && p[2] > 100;
        }
        covered += columns[x - left];
        if (x - left >= stripWidth) covered -= columns[x - left - stripWidth];
        if (covered > best) best = covered;
    }
    fprintf(stderr, "native waterfall sheet visible pixels=%u\n", best);
    return best > 7000;
}
static int Pegase(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned left = 0, right = 0;
    if (width != 426 || height != 240) return 0;
    for (unsigned y = 181; y < 205; ++y) for (unsigned x = 191; x < 232; ++x) {
        const unsigned char *pixel = pixels + ((size_t)y * width + x) * 3u;
        unsigned *count = x < 212 ? &left : &right;
        *count += pixel[0] < 80 && pixel[1] < 80 && pixel[2] < 80;
    }
    if (left < 350 || right < 350 || abs((int)left - (int)right) > 100)
        fprintf(stderr, "Age Pegase cabin asymmetric: left=%u right=%u\n", left, right);
    return left >= 350 && right >= 350 && abs((int)left - (int)right) <= 100;
}
static int Boot(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned nonBlack = 0, cyan = 0, white = 0;
    if (width != 320 || height != 240) return 0;
    for (size_t i = 0; i < (size_t)width * height; ++i) {
        const unsigned char *p = pixels + i * 3u;
        nonBlack += p[0] || p[1] || p[2];
        cyan += p[1] > 70 && p[2] > 60 && p[0] < 20;
        white += p[0] > 220 && p[1] > 220 && p[2] > 220;
    }
    if (nonBlack < 8000 || cyan < 3000 || white < 500)
        fprintf(stderr, "copyright frame missing: non_black=%u cyan=%u white=%u\n", nonBlack, cyan, white);
    return nonBlack >= 8000 && cyan >= 3000 && white >= 500;
}
static int Trophy(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned bright = 0;
    if (width != 320 || height != 480) return 0;
    for (unsigned y = 52; y < 116; ++y) for (unsigned x = 32; x < 80; ++x) {
        const unsigned char *p = pixels + ((size_t)y * width + x) * 3u;
        bright += p[0] > 180 && p[1] > 180 && p[2] > 180;
    }
    if (bright < 500) fprintf(stderr, "Trophy View selector wrong texture page: %u\n", bright);
    return bright >= 500;
}
static int Prologue(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned nonBlack = 0, brightText = 0, colored = 0, lower = 0;
    if (width != 320 || height != 240) return 0;
    for (size_t i = 0; i < (size_t)width * height; ++i) {
        const unsigned char *p = pixels + i * 3u;
        unsigned minimum = p[0], maximum = p[0];
        if (p[1] < minimum) minimum = p[1];
        if (p[2] < minimum) minimum = p[2];
        if (p[1] > maximum) maximum = p[1];
        if (p[2] > maximum) maximum = p[2];
        nonBlack += maximum != 0;
        brightText += minimum > 180;
        colored += maximum > 40 && maximum - minimum > 20;
        lower += i >= 320u * 120u && maximum != 0;
    }
    if (nonBlack < 15000 || brightText < 300 || colored < 6000 || lower < 8000)
        fprintf(stderr, "prologue missing text/cars/track: non_black=%u bright=%u colored=%u lower=%u\n", nonBlack, brightText, colored, lower);
    return nonBlack >= 15000 && brightText >= 300 && colored >= 6000 && lower >= 8000;
}
static int Title(const char *firstPath, const char *secondPath) {
    unsigned firstWidth, firstHeight, secondWidth, secondHeight;
    unsigned char *first = ReadPPM(firstPath, &firstWidth, &firstHeight);
    unsigned char *second = ReadPPM(secondPath, &secondWidth, &secondHeight);
    int ok = first && second && firstWidth == 320 && firstHeight == 240 &&
        secondWidth == 320 && secondHeight == 240;
    /* Compare artwork, excluding the native menu's animated selection. The
     * wordmark moved from y=160 to y=183 and is shaded to 48/128. */
    for (unsigned y = 8; ok && y < 234; ++y) {
        if ((y >= 60 && y < 183) || (y >= 207 && y < 218)) continue;
        ok = !memcmp(first + y * 320u * 3u, second + y * 320u * 3u, 320u * 3u);
    }
    if (ok) {
        const unsigned char *ink = first + (198u * 320u + 135u) * 3u;
        const unsigned char *gap = first + (198u * 320u + 138u) * 3u;
        ok = (ink[0] >= 30 || ink[1] >= 30 || ink[2] >= 30) &&
             gap[0] <= 20 && gap[1] <= 20 && gap[2] <= 20;
    }
    if (!ok) fprintf(stderr, "title artwork differs or logo UV is shifted\n");
    free(second); free(first);
    return ok;
}
static int SkyDigest(int count, char **paths, uint32_t expected) {
    uint32_t digest = 2166136261u;
    for (int i = 0; i < count; ++i) {
        FILE *file = fopen(paths[i], "rb");
        int value;
        if (!file) return 0;
        while ((value = fgetc(file)) != EOF) digest = (digest ^ (unsigned char)value) * 16777619u;
        fclose(file);
    }
    if (count < 23 || digest != expected)
        fprintf(stderr, "sky digest differs: frames=%d digest=%08x expected=%08x\n", count, digest, expected);
    return count >= 23 && digest == expected;
}
static int NonEmpty(const char *path, unsigned expectedWidth, unsigned expectedHeight) {
    unsigned width, height, nonBlack = 0;
    unsigned char *pixels = ReadPPM(path, &width, &height);
    if (!pixels) return 0;
    for (size_t i = 0; i < (size_t)width * height * 3u; ++i) nonBlack += pixels[i] != 0;
    free(pixels);
    if (width != expectedWidth || height != expectedHeight || nonBlack < 100)
        fprintf(stderr, "invalid/empty capture: %ux%u non_black=%u\n", width, height, nonBlack);
    return width == expectedWidth && height == expectedHeight && nonBlack >= 100;
}
static int GrandPrix(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned nearWhite = 0, road = 0, bright = 0, darkCar = 0;
    unsigned long lowerSum = 0;
    if (width != 320 || height != 240) return 0;
    for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x) {
        const unsigned char *p = pixels + ((size_t)y * width + x) * 3u;
        unsigned min = p[0], max = p[0], average = ((unsigned)p[0] + p[1] + p[2]) / 3u;
        if (p[1] < min) min = p[1];
        if (p[2] < min) min = p[2];
        if (p[1] > max) max = p[1];
        if (p[2] > max) max = p[2];
        bright += min > 180;
        if (y >= 120) { nearWhite += min > 220; road += average > 20 && average < 180 && max - min < 20; lowerSum += p[0] + p[1] + p[2]; }
        if (y >= 80 && y < 205 && x >= 35 && x < 240) darkCar += max < 70;
    }
    double mean = (double)lowerSum / (3.0 * 320.0 * 120.0);
    if (nearWhite > 2000 || road < 20000 || bright < 500 || mean <= 20 || mean >= 100 || darkCar < 12000)
        fprintf(stderr, "Grand Prix image invalid: white=%u road=%u bright=%u mean=%.1f car=%u\n", nearWhite, road, bright, mean, darkCar);
    return nearWhite <= 2000 && road >= 20000 && bright >= 500 && mean > 20 && mean < 100 && darkCar >= 12000;
}
static int RaceStart(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned needle = 0, blueRoad = 0, mirrorRoad = 0, blueSky = 0, overpass = 0;
    int secondGlyphMatchesThird = 1;
    if (width != 320 || height != 240) return 0;
    for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x) {
        const unsigned char *p = pixels + ((size_t)y * width + x) * 3u;
        if (y >= 155 && y < 215 && x >= 250 && x < 300)
            needle += p[0] > 100 && p[0] > p[1] + 60 && p[0] > p[2] + 60;
        if (y >= 140 && y < 165 && x >= 60 && x < 260)
            blueRoad += p[0] < 8 && p[1] < 8 && p[2] > 35;
        if (y >= 18 && y < 54 && x >= 86 && x < 234)
            mirrorRoad += p[0] > 25 && abs((int)p[0] - (int)p[1]) < 12 && abs((int)p[0] - (int)p[2]) < 12;
        if (y >= 55 && y < 105 && x >= 100 && x < 220)
            blueSky += p[0] >= 20 && p[0] <= 80 && p[1] >= 50 && p[1] <= 125 && p[2] >= 100 && p[2] <= 190;
        if (y >= 90 && y < 126 && x < 140)
            overpass += p[0] >= 70 && p[0] <= 190 && p[1] >= 65 && p[1] <= 180 && p[2] >= 45 && p[2] <= 140 && p[0] >= p[2] + 15;
    }
    for (unsigned y = 148; y < 156 && secondGlyphMatchesThird; ++y) for (unsigned offset = 0; offset < 8; ++offset) {
        const unsigned char *second = pixels + ((size_t)y * width + 272 + offset) * 3u;
        const unsigned char *third = pixels + ((size_t)y * width + 280 + offset) * 3u;
        int secondOn = second[0] > 120 && second[1] > 80 && second[2] < 120;
        int thirdOn = third[0] > 120 && third[1] > 80 && third[2] < 120;
        if (secondOn != thirdOn) secondGlyphMatchesThird = 0;
    }
    if (secondGlyphMatchesThird || needle < 330 || blueRoad >= 128 || mirrorRoad < 3000 || blueSky < 2000 || overpass < 700)
        fprintf(stderr, "race-start image invalid: glyph=%d needle=%u blue_road=%u mirror=%u sky=%u overpass=%u\n", secondGlyphMatchesThird, needle, blueRoad, mirrorRoad, blueSky, overpass);
    return !secondGlyphMatchesThird && needle >= 330 && blueRoad < 128 && mirrorRoad >= 3000 && blueSky >= 2000 && overpass >= 700;
}
static int Fmv(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned pictureNonBlack = 0, greenCorruption = 0;
    if (width != 320 || height != 240) return 0;
    for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x) {
        const unsigned char *p = pixels + ((size_t)y * width + x) * 3u;
        if (y < 24 || y >= 216) {
            if (p[0] || p[1] || p[2]) {
                fprintf(stderr, "FMV is not vertically centered\n");
                return 0;
            }
        } else {
            pictureNonBlack += p[0] || p[1] || p[2];
            greenCorruption += p[1] > 60 && p[1] > p[0] + 40 && p[1] > p[2] + 30;
        }
    }
    if (pictureNonBlack < 10000 || greenCorruption > 2000)
        fprintf(stderr, "FMV image invalid: picture=%u green_corruption=%u\n", pictureNonBlack, greenCorruption);
    return pictureNonBlack >= 10000 && greenCorruption <= 2000;
}
static int Volume(const unsigned char *pixels, unsigned width, unsigned height) {
    unsigned density=width/1280;
    if (!density || density>3 || width!=1280*density || height!=720*density) return 0;
    /* Heading, all three volume labels and slider handles. */
    const unsigned boxes[][4] = {
        {334, 180, 465, 223}, {346, 240, 477, 273}, {346, 288, 477, 321},
        {346, 336, 477, 369}, {794, 343, 904, 360}, {794, 247, 904, 264}, {794, 295, 904, 312},
    };
    for (unsigned i = 0; i < sizeof(boxes) / sizeof(*boxes); ++i) {
        unsigned white = 0;
        for (unsigned y = boxes[i][1]*density; y < boxes[i][3]*density; ++y)
            for (unsigned x = boxes[i][0]*density; x < boxes[i][2]*density; ++x) {
                const unsigned char *p = pixels + ((size_t)y * width + x) * 3;
                white += p[0] > 180 && p[1] > 180 && p[2] > 180;
            }
        if (white < 16*density*density) {
            fprintf(stderr, "volume menu lost label/bar %u: %u white pixels\n", i, white);
            return 0;
        }
    }
    return 1;
}

static int SkyAtlasPair(const char *before,const char *after) {
    unsigned w,h,w2,h2,changedSky=0,changedGround=0;
    unsigned char *a=ReadPPM(before,&w,&h),*b=ReadPPM(after,&w2,&h2);
    if(!a||!b||w!=w2||h!=h2){free(a);free(b);return 0;}
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++) {
        size_t i=((size_t)y*w+x)*3;
        int changed=memcmp(a+i,b+i,3)!=0;
        if(y<h/2)changedSky+=changed;
        if(y>=h*3/4)changedGround+=changed;
    }
    free(a);free(b);
    fprintf(stderr,"sky atlas changed sky=%u ground/HUD=%u\n",changedSky,changedGround);
    /* Start/finish scenery can hide most of the cloud band. A missing
     * binding changes zero pixels, while every visible sample must affect a
     * substantial patch and leave the road/HUD byte-identical. */
    return changedSky>256&&changedGround==0;
}

/* Only the top-right facade changes. In particular, fullscreen filtering
 * cannot borrow that color at the opposite screen borders. */
static int PostBorderPair(const char *before,const char *after) {
    unsigned w,h,w2,h2,inside=0,outside=0;
    unsigned char *a=ReadPPM(before,&w,&h),*b=ReadPPM(after,&w2,&h2);
    if(!a||!b||w!=1706||h!=960||w!=w2||h!=h2){free(a);free(b);return 0;}
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
        size_t i=((size_t)y*w+x)*3;
        if(!memcmp(a+i,b+i,3))continue;
        if(x>=900&&y<450)inside++;else outside++;
    }
    free(a);free(b);
    fprintf(stderr,"facade pixels changed=%u unrelated pixels changed=%u\n",inside,outside);
    return inside>10000&&outside==0;
}

static int RoadSeam(const unsigned char *pixels,unsigned width,unsigned height) {
    if(width!=1280||height!=720)return 0;
    unsigned holes=0;
    /* Frozen Coast start: this patch contains asphalt, with no sky or HUD.
     * The broken oblique cell join exposed 240 pure-blue sky pixels. */
    for(unsigned y=450;y<550;y++)for(unsigned x=32;x<900;x++){
        const unsigned char *p=pixels+((size_t)y*width+x)*3;
        holes+=p[2]>p[0]*2+10&&p[2]>p[1]*2+10;
    }
    printf("road seam: sky pixels in asphalt patch=%u\n",holes);
    return holes==0;
}

static int TunnelSodiumPair(const char *unlit, const char *lit) {
    unsigned w, h, w2, h2;
    unsigned char *off = ReadPPM(unlit, &w, &h);
    unsigned char *on = ReadPPM(lit, &w2, &h2);
    int ok = 0;
    if (off && on && w == 852 && h == 480 && w2 == w && h2 == h) {
        /* Frozen Over Pass City point 50, asphalt left of the car, below the HUD. */
        int delta[3] = {0};
        for (unsigned y = 418; y < 466; ++y) {
            for (unsigned x = 105; x < 265; ++x) {
                size_t pixel = ((size_t)y * w + x) * 3;
                for (unsigned c = 0; c < 3; ++c)
                    delta[c] += on[pixel+c] - off[pixel+c];
            }
        }
        const int area = 160 * 48;
        fprintf(stderr, "tunnel asphalt RGB gain: %.2f %.2f %.2f\n",
                (double)delta[0]/area, (double)delta[1]/area, (double)delta[2]/area);
        ok = delta[0] > 4 * area && delta[1] > 2 * area &&
             delta[0] > delta[1] && delta[1] > delta[2] + area;
    }
    free(off);
    free(on);
    return ok;
}

static int RaceViewMatches(const unsigned char *reference, const unsigned char *restored,
                           unsigned left, unsigned top, unsigned right, unsigned bottom) {
    unsigned changed = 0, edges = 0;
    const unsigned area = (right-left) * (bottom-top);
    for (unsigned y = top; y < bottom; ++y) {
        for (unsigned x = left; x < right; ++x) {
            size_t i = ((size_t)y * 1280 + x) * 3;
            int difference = 0;
            for (unsigned c = 0; c < 3; ++c)
                difference += abs(reference[i+c] - restored[i+c]);
            changed += difference > 60;
            edges += abs(reference[i+1] - reference[i+4]) > 12;
        }
    }
    fprintf(stderr, "race view (%u,%u): %u/%u changed pixels, %u reference edges\n",
            left, top, changed, area, edges);
    return changed < area/20 && edges > area/100;
}

static int RaceRestartPair(const char *before, const char *after) {
    unsigned w, h, w2, h2;
    unsigned char *a = ReadPPM(before, &w, &h);
    unsigned char *b = ReadPPM(after, &w2, &h2);
    int ok = a && b && w == 1280 && h == 720 && w2 == w && h2 == h;
    if (ok) {
        /* Fixed cockpit at the Coast grid. Keep the mirror border and HUD
         * outside the samples so their artwork cannot mask a blank world. */
        int mirror = RaceViewMatches(a, b, 427, 60, 850, 152);
        int forward = RaceViewMatches(a, b, 140, 225, 1100, 430);
        ok = mirror && forward;
    }
    free(a);
    free(b);
    return ok;
}

static int CoastCliffFoot(const unsigned char *pixels,unsigned width,unsigned height) {
    if(width!=1280 || height!=720) return 0;
    unsigned sky=0, leak=0;
    for(unsigned y=0;y<height;++y) for(unsigned x=0;x<width;++x) {
        const unsigned char *p=pixels+3*((size_t)y*width+x);
        if(p[0]<=130 || p[2]<=130 || 2*p[1]>=p[0] || 2*p[1]>=p[2]) continue;
        if(y<height/2) ++sky;
        if(x>=920 && x<950 && y>=370 && y<388) ++leak;
    }
    fprintf(stderr,"Coast point 130: sky marker=%u cliff foot leaks=%u\n",sky,leak);
    return sky>1000 && leak==0;
}

static int RoundLoading(const unsigned char *pixels,unsigned width,unsigned height) {
    if(width!=320||height!=240)return 0;
    unsigned stale=0,ink=0;
    for(unsigned y=0;y<200;y++)for(unsigned x=0;x<width;x++){
        const unsigned char *p=pixels+((size_t)y*width+x)*3;
        if(x<60||x>=260)stale+=p[0]>4||p[1]>4||p[2]>4;
        else ink+=p[0]>100&&p[1]>100&&p[2]>100;
    }
    fprintf(stderr,"round loading: stale margin pixels=%u visible text/logo=%u\n",stale,ink);
    return stale==0&&ink>300;
}

int main(int argc, char **argv) {
    unsigned width = 0, height = 0;
    unsigned char *pixels;
    int ok;
    if (argc == 4 && !strcmp(argv[1], "race-restart")) return RaceRestartPair(argv[2], argv[3]) ? 0 : 1;
    if (argc == 4 && !strcmp(argv[1], "tunnel-sodium")) return TunnelSodiumPair(argv[2], argv[3]) ? 0 : 1;
    if (argc == 4 && !strcmp(argv[1], "post-border")) return PostBorderPair(argv[2],argv[3])?0:1;
    if (argc == 4 && !strcmp(argv[1], "sky-atlas")) return SkyAtlasPair(argv[2],argv[3])?0:1;
    if (argc == 4 && !strcmp(argv[1], "title")) return Title(argv[2], argv[3]) ? 0 : 1;
    if (argc >= 4 && !strcmp(argv[1], "sky"))
        return SkyDigest(argc - 3, argv + 3, (uint32_t)strtoul(argv[2], NULL, 0)) ? 0 : 1;
    if (argc == 5 && !strcmp(argv[1], "nonempty"))
        return NonEmpty(argv[2], (unsigned)strtoul(argv[3], NULL, 10),
                        (unsigned)strtoul(argv[4], NULL, 10)) ? 0 : 1;
    if (argc != 3) return 2;
    pixels = ReadPPM(argv[2], &width, &height);
    if (!pixels) { fprintf(stderr, "invalid PPM: %s\n", argv[2]); return 1; }
    if (!strcmp(argv[1], "round-loading")) ok = RoundLoading(pixels, width, height);
    else if (!strcmp(argv[1], "road-seam")) ok = RoadSeam(pixels, width, height);
    else if (!strcmp(argv[1], "coast-cliff-foot")) ok = CoastCliffFoot(pixels,width,height);
    else if (!strcmp(argv[1], "sky-roll-gradient")) ok = SkyRollGradient(pixels, width, height);
    else if (!strcmp(argv[1], "waterfall-native")) ok = NativeWaterfall(pixels, width, height);
    else if (!strcmp(argv[1], "waterfall")) ok = Waterfall(pixels, width, height);
    else if (!strcmp(argv[1], "pegase")) ok = Pegase(pixels, width, height);
    else if (!strcmp(argv[1], "boot")) ok = Boot(pixels, width, height);
    else if (!strcmp(argv[1], "volume")) ok = Volume(pixels, width, height);
    else if (!strcmp(argv[1], "trophy")) ok = Trophy(pixels, width, height);
    else if (!strcmp(argv[1], "prologue")) ok = Prologue(pixels, width, height);
    else if (!strcmp(argv[1], "grand_prix")) ok = GrandPrix(pixels, width, height);
    else if (!strcmp(argv[1], "race_start")) ok = RaceStart(pixels, width, height);
    else if (!strcmp(argv[1], "fmv")) ok = Fmv(pixels, width, height);
    else return 2;
    free(pixels);
    return ok ? 0 : 1;
}
