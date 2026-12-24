// PC test: images with 1 to 300 colours and odd sizes must come back unchanged. gcc -O1 -fsanitize=address,undefined palette.c && ./a.out
#include <stdio.h>
#include "../palette.h"
int main(void)
{
	int tests = 0, kinds[3] = { 0 };
	for (int colours = 1; colours <= 300; colours += colours < 20 ? 1 : 7)
		for (int w = 1; w <= 67; w += 11)
			for (int h = 1; h <= 41; h += 8) {
				uint32_t *p = malloc(4 * w * h), table[300], set[300]; int used = 0, bits = 0, size = 0;
				for (int i = 0; i < colours; i++) table[i] = (uint32_t)rand() << 16 ^ rand() ^ (uint32_t)i << 24;
				for (int i = 0; i < w * h; i++) {
					p[i] = table[i < colours ? i : rand() % colours];
					int j = 0; while (j < used && set[j] != p[i]) j++;
					if (j == used) set[used++] = p[i];
				}
				uint8_t *e = PaletteEncode(p, w, h, &bits, &size);
				if (!e != (used > 256)) return printf("FAIL: %d colours, encoded %d\n", used, !!e), 1;
				kinds[!e ? 2 : bits == 8]++; tests++;
				if (e) {
					if ((bits == 4) != (used <= 16) || size != (bits == 4 ? 64 + (w + 1) / 2 * h : 1024 + w * h)) return puts("FAIL: kind or size"), 1;
					const uint32_t *c = (uint32_t *)e; const uint8_t *d = e + (bits == 4 ? 64 : 1024);
					for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
						int k = bits == 4 ? d[y * ((w + 1) / 2) + x / 2] >> (x & 1 ? 0 : 4) & 15 : d[y * w + x];
						if (c[k] != p[y * w + x]) return printf("FAIL: %dx%d colours %d at %d,%d\n", w, h, used, x, y), 1;
					}
					free(e);
				}
				free(p);
			}
	printf("palette ok: %d images (%d of 4 bits, %d of 8 bits, %d refused)\n", tests, kinds[0], kinds[1], kinds[2]);
	return 0;
}
