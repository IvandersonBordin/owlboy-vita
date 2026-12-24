// Lossless palette images: 16 or 256 colours (32 bits each) followed by the pixels, 4 bits (first pixel in the high half) or 8 bits each,
// every line starting on a whole byte. This is the layout of GL_PALETTE4_RGBA8_OES and GL_PALETTE8_RGBA8_OES.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Returns a malloc'ed image, or NULL when there are more than 256 colours or no memory.
static uint8_t *PaletteEncode(const void *pixels, int w, int h, int *bits, int *size)
{
	enum { SLOTS = 1024 };
	const uint32_t *p = (const uint32_t *)pixels;
	uint32_t key[SLOTS], colour[256], last;
	int16_t index[SLOTS];
	int n = 0, count = w * h, at = 0;
	if (count <= 0) return NULL;
	uint8_t *wide = (uint8_t *)malloc(1024 + (size_t)count), *out;
	if (!wide) return NULL;
	memset(index, -1, sizeof index);
	out = wide + 1024;
	last = ~p[0];
	for (int i = 0; i < count; i++) {
		uint32_t c = p[i];
		if (c != last) {  // runs of one colour are the common case
			unsigned k = (c * 2654435761u) >> 22;
			while (index[k] >= 0 && key[k] != c) k = (k + 1) & (SLOTS - 1);
			if (index[k] < 0) {
				if (n == 256) { free(wide); return NULL; }
				key[k] = c; colour[n] = c; index[k] = (int16_t)n++;
			}
			at = index[k]; last = c;
		}
		out[i] = (uint8_t)at;
	}
	memset(colour + n, 0, (256 - n) * 4);
	if (n > 16) {
		memcpy(wide, colour, 1024);
		*bits = 8; *size = 1024 + count;
		return wide;
	}
	// 16 colours: pack in place, the packed lines never overtake the ones still to be read
	uint8_t *to = wide + 64;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x += 2) {
			const uint8_t *from = out + (size_t)y * w + x;
			*to++ = (uint8_t)(from[0] << 4 | (x + 1 < w ? from[1] : 0));
		}
	memcpy(wide, colour, 64);
	*bits = 4; *size = (int)(to - wide);
	uint8_t *small = (uint8_t *)realloc(wide, *size);
	return small ? small : wide;
}
