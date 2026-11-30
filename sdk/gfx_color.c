/* gfx_color.c: between color bytes and red, green and blue (gfx.h), from the model of the
 * display in generated/palette.h. */
#include "gfx.h"
#include "palette.h"

void gfx_to_rgb(int c, uint8_t rgb[3])
{
    const uint8_t *p = video_rgb[c & 255];
    rgb[0] = p[0]; rgb[1] = p[1]; rgb[2] = p[2];
}

int gfx_gray(int c)
{
    return c & 15;
}

/* The nearest byte by the squares of the differences weighted 2 : 4 : 1, the weights
 * bmp.c's table uses (green is most of the brightness, blue the least). This looks at
 * every byte, which is exact and slow: it is for choosing a color, not for converting a
 * picture (bmp.c does that from a table). Of bytes that look the same (every hue has the
 * same 16 grays) the lowest wins, so a gray comes back with hue 0. */
int gfx_rgb(int r, int g, int b)
{
    int best = 0;
    uint32_t least = 0xFFFFFFFFUL;
    for (int i = 0; i < 256; i++) {
        int32_t dr = r - video_rgb[i][0], dg = g - video_rgb[i][1], db = b - video_rgb[i][2];
        uint32_t d = (uint32_t)(2 * dr * dr + 4 * dg * dg + db * db);
        if (d < least) { least = d; best = i; }
    }
    return best;
}
