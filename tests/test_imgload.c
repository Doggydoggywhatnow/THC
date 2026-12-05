/* test_imgload.c: a cover's size never decides how much memory THC uses (#21). The fixtures are tiny on disk and huge when
 * decoded (20 megapixels); the loader must refuse them before decoding, so peak memory stays flat. */
#include "imgload.h"
#include "test_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/resource.h>
#endif

#ifndef THC_TEST_DATA
#error THC_TEST_DATA must be defined
#endif

static unsigned char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    *len = (size_t)n;
    return b;
}

#ifndef _WIN32
/* the process's high-water mark in MB */
static double peak_mb(void)
{
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
#ifdef __APPLE__
    return (double)u.ru_maxrss / (1024.0 * 1024.0);
#else
    return (double)u.ru_maxrss / 1024.0;
#endif
}
#endif

int main(void)
{
    size_t len;
    int w = 0, h = 0;

    /* a normal cover loads */
    unsigned char *small = slurp(THC_TEST_DATA "/cover-small.png", &len);
    CHECK(small != NULL);
    unsigned char *px = thc_load_image(small, len, &w, &h);
    CHECK(px != NULL && w == 64 && h == 64);
    if (px) {
        CHECK(px[0] == 200 && px[1] == 60 && px[2] == 60 && px[3] == 255);      /* decoded as RGBA */
        stbi_image_free(px);
    }
    free(small);

    /* nothing that is not an image, and no nonsense arguments */
    unsigned char junk[64] = "this is not an image at all";
    CHECK(thc_load_image(junk, sizeof junk, &w, &h) == NULL);
    CHECK(thc_load_image(NULL, 10, &w, &h) == NULL && thc_load_image(junk, 0, &w, &h) == NULL);
    unsigned char *trunc = slurp(THC_TEST_DATA "/cover-small.png", &len);
    CHECK(trunc && thc_load_image(trunc, len / 2, &w, &h) == NULL);               /* cut short */
    free(trunc);

    /* 20 megapixels: refused before decoding, in both formats, and peak memory does not move */
    const char *huge[] = { THC_TEST_DATA "/cover-huge-5000x4000.png", THC_TEST_DATA "/cover-huge-5000x4000.jpg" };
    unsigned char *hd[2];
    size_t hl[2];
    for (int i = 0; i < 2; i++) {
        hd[i] = slurp(huge[i], &hl[i]);
        CHECK(hd[i] != NULL);
        CHECK(hl[i] < 1024 * 1024);                                               /* small on disk, which is the whole problem */
    }
#ifndef _WIN32
    double before = peak_mb();
#endif
    for (int i = 0; i < 2; i++) {
        CHECK(thc_load_image(hd[i], hl[i], &w, &h) == NULL);
        CHECK(w == 5000 && h == 4000);                                             /* the header was read, nothing else */
    }
#ifndef _WIN32
    double grew = peak_mb() - before;
    CHECK(grew < 20.0);                                                           /* decoding 20 MP would add 80 MB or more */
    /* the control: decoding the same file the plain way really does cost that much, so the check above means something */
    int cw, ch, cc;
    unsigned char *full = stbi_load_from_memory(hd[0], (int)hl[0], &cw, &ch, &cc, 4);
    CHECK(full != NULL);
    CHECK(peak_mb() - before > 60.0);
    stbi_image_free(full);
#endif
    for (int i = 0; i < 2; i++) free(hd[i]);
    TEST_DONE();
}
