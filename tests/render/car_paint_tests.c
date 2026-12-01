#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "render/car_paint.h"

static int failures;
#define EXPECT_EQ(expected, actual) do { if ((expected) != (actual)) {         \
    fprintf(stderr, "%s:%d: expected %u, got %u\n", __FILE__, __LINE__,     \
            (unsigned)(expected), (unsigned)(actual)); failures++;             \
} } while (0)
#define EXPECT_TRUE(cond) do { if (!(cond)) {                                  \
    fprintf(stderr, "%s:%d: condition failed: %s\n", __FILE__, __LINE__,    \
            #cond); failures++;                                                \
} } while (0)

int main(void) {
    uint8_t pixels[] = {
        1, 2, 3, 255, 1, 2, 3, 255, 1, 2, 3, 255,
        1, 2, 3, 255, 1, 2, 3, 255, 1, 2, 3, 255,
    };
    const uint8_t mask[] = {
        RAGE_CAR_PAINT_NONE,
        RAGE_CAR_PAINT_FIRST_PRIMARY,
        RAGE_CAR_PAINT_FIRST_THIRD,
        RAGE_CAR_PAINT_FIRST_HALF,
        RAGE_CAR_PAINT_FIRST_TWO_THIRDS,
        RAGE_CAR_PAINT_SECOND_SECONDARY,
    };
    EXPECT_EQ(1, CarPaintApply(pixels, mask, 6, 3, 12));
    EXPECT_EQ(1, pixels[0]);
    EXPECT_EQ(148, pixels[4]);
    EXPECT_EQ(140, pixels[8]);
    EXPECT_EQ(107, pixels[12]);
    EXPECT_EQ(66, pixels[16]);
    EXPECT_EQ(8, pixels[20]);
    EXPECT_EQ(255, pixels[23]);
    EXPECT_EQ(0, CarPaintApply(pixels, mask, 6, 18, 0));
    EXPECT_EQ(0, CarPaintApply(pixels, mask, SIZE_MAX, 0, 0));

    {
        uint8_t scaled[4 * 4 * 4];
        const uint8_t mask2x2[4] = {
            RAGE_CAR_PAINT_NONE,
            RAGE_CAR_PAINT_FIRST_PRIMARY,
            RAGE_CAR_PAINT_FIRST_HALF,
            RAGE_CAR_PAINT_SECOND_SECONDARY,
        };
        for (size_t i = 0; i < sizeof(scaled); i += 4) {
            scaled[i] = 1;
            scaled[i + 1] = 2;
            scaled[i + 2] = 3;
            scaled[i + 3] = 255;
        }
        EXPECT_EQ(1, CarPaintApplyScaled(scaled, 4, 4, mask2x2, 2, 2, 3, 12));
        /* Outer corners map 100% to their respective mask quadrant. */
        EXPECT_EQ(1, scaled[(0 * 4 + 0) * 4]);
        EXPECT_EQ(148, scaled[(0 * 4 + 3) * 4]);
        EXPECT_EQ(107, scaled[(3 * 4 + 0) * 4]);
        EXPECT_EQ(8, scaled[(3 * 4 + 3) * 4]);
        /* Interior boundary pixels smoothly anti-alias between neighbors. */
        EXPECT_TRUE(scaled[(0 * 4 + 1) * 4] > 1 &&
                    scaled[(0 * 4 + 1) * 4] < 148);
        EXPECT_TRUE(scaled[(3 * 4 + 1) * 4] > 8 &&
                    scaled[(3 * 4 + 1) * 4] < 107);
        EXPECT_EQ(255, scaled[(3 * 4 + 3) * 4 + 3]);
        EXPECT_EQ(0, CarPaintApplyScaled(scaled, 0, 4, mask2x2, 2, 2, 3, 12));
        EXPECT_EQ(0, CarPaintApplyScaled(scaled, 4, 4, mask2x2, 0, 2, 3, 12));
        EXPECT_EQ(0, CarPaintApplyScaled(scaled, 4, 4, mask2x2, 2, 2, 18, 12));
    }
    {
        const uint8_t reference[]={128,128,128,1,128,128,128,1,
            128,128,128,8,0,0,0,0};
        uint8_t art[]={128,128,128,230,64,64,64,255,
            128,128,128,255,255,90,12,255};
        EXPECT_TRUE(CarPaintApplyAuthored(art,reference,4,3,12));
        EXPECT_EQ(148,art[0]);
        EXPECT_EQ(74,art[4]); /* New detail survives recolouring. */
        EXPECT_EQ(24,art[8]); /* Independent secondary colour. */
        EXPECT_EQ(255,art[12]); EXPECT_EQ(90,art[13]);
        EXPECT_EQ(230,art[3]);
        uint8_t invalid[]={0,0,0,1};
        uint8_t before[sizeof(art)];memcpy(before,art,sizeof(art));
        EXPECT_EQ(0,CarPaintApplyAuthored(art,invalid,1,3,12));
        EXPECT_EQ(0,memcmp(before,art,sizeof(art)));
        invalid[0]=128;invalid[3]=255;
        EXPECT_EQ(0,CarPaintApplyAuthored(art,invalid,1,3,12));
        EXPECT_EQ(0,CarPaintApplyAuthored(art,reference,4,18,0));
        EXPECT_EQ(0,CarPaintApplyAuthored(art,reference,SIZE_MAX,0,0));
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
