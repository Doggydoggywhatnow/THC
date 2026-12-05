/* imgload.h: decode a cover image without letting its size decide how much memory THC uses (#21).
 *
 * stb_image decodes at full size before anything is scaled down, so a 7000x7000 JPEG that is 676 KB on disk needs
 * hundreds of megabytes. The dimensions are read first (stbi_info reads only the header); an image above
 * THC_MAX_IMAGE_PIXELS is skipped and the caller keeps its generated placeholder. Covers are shown at most 600 px wide, so
 * nothing visible is lost for a normal cover. */
#ifndef THC_IMGLOAD_H
#define THC_IMGLOAD_H

#include "stb_image.h"

#include <stddef.h>

#ifndef THC_MAX_IMAGE_PIXELS
#define THC_MAX_IMAGE_PIXELS 12000000LL      /* 12 megapixels: about 3464 x 3464, 48 MB as RGBA */
#endif
#define THC_MAX_IMAGE_BYTES (64LL * 1024 * 1024)

/* RGBA pixels (free with stbi_image_free), or NULL if the data is not an image THC can read or is too large. */
static inline unsigned char *thc_load_image(const unsigned char *data, size_t len, int *w, int *h)
{
    int comp = 0;
    if (!data || len == 0 || (long long)len > THC_MAX_IMAGE_BYTES) return NULL;
    if (!stbi_info_from_memory(data, (int)len, w, h, &comp)) return NULL;
    if (*w <= 0 || *h <= 0 || (long long)*w * *h > THC_MAX_IMAGE_PIXELS) return NULL;
    return stbi_load_from_memory(data, (int)len, w, h, &comp, 4);
}

#endif
