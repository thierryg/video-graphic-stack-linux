/* edid-dump.c - decode the base EDID block of every connected output.
 *
 *   cc -O2 -Wall -Wextra -o edid-dump edid-dump.c
 *   ./edid-dump                    all /sys/class/drm connectors
 *   ./edid-dump monitor.edid       a saved binary file
 */
#include <glob.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const uint8_t magic[8] = { 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0 };

static const char *const digital_if[] = {
	"undefined", "DVI", "HDMI-a", "HDMI-b", "MDDI", "DisplayPort",
};

static void text_descriptor(const char *label, const uint8_t *d)
{
	printf("  %-12s ", label);
	for (int i = 5; i < 18 && d[i] != 0x0a; i++)
		putchar(d[i] >= 0x20 && d[i] < 0x7f ? d[i] : '?');
	putchar('\n');
}

static void detailed_timing(const uint8_t *d)
{
	unsigned int clk = (d[0] | d[1] << 8) * 10;		/* kHz */
	unsigned int ha = d[2] | (d[4] & 0xf0) << 4, hb = d[3] | (d[4] & 0x0f) << 8;
	unsigned int va = d[5] | (d[7] & 0xf0) << 4, vb = d[6] | (d[7] & 0x0f) << 8;
	int interlaced = d[17] & 0x80;

	if (!(ha + hb) || !(va + vb))
		return;
	printf("  %-12s %ux%u%s @ %.3f Hz, pixel clock %.2f MHz, total %ux%u\n", "Timing", ha,
	       interlaced ? va * 2 : va, interlaced ? "i" : "",
	       clk * 1000.0 / ((ha + hb) * (va + vb)), clk / 1000.0, ha + hb, va + vb);
}

static int decode(const char *name, const uint8_t *e, size_t n)
{
	uint8_t sum = 0;

	if (n < 128 || memcmp(e, magic, 8)) {
		fprintf(stderr, "%s: not an EDID (%zu bytes)\n", name, n);
		return 1;
	}
	for (int i = 0; i < 128; i++)
		sum += e[i];
	unsigned int m = e[8] << 8 | e[9];	/* three 5-bit letters, big-endian */

	printf("%s: %zu bytes, checksum %s\n", name, n, sum ? "BAD" : "ok");
	printf("  %-12s %c%c%c product 0x%04x\n", "Vendor", '@' + (m >> 10 & 31),
	       '@' + (m >> 5 & 31), '@' + (m & 31), e[10] | e[11] << 8);
	printf("  %-12s %u%s, EDID %u.%u\n", "Made in", 1990 + e[17],
	       e[16] == 0xff ? " (model year)" : "", e[18], e[19]);
	if (e[20] & 0x80) {
		static const int bpc[] = { 0, 6, 8, 10, 12, 14, 16, 0 };
		unsigned int i = e[20] & 0x0f;

		/* These two fields exist only from EDID 1.4. */
		if (e[18] == 1 && e[19] >= 4)
			printf("  %-12s digital, %s, %d bits per channel\n", "Input",
			       i < 6 ? digital_if[i] : "reserved", bpc[e[20] >> 4 & 7]);
		else
			printf("  %-12s digital\n", "Input");
	} else {
		printf("  %-12s analog\n", "Input");
	}
	if (e[21] && e[22])
		printf("  %-12s %u x %u cm\n", "Size", e[21], e[22]);
	for (int off = 54; off < 126; off += 18) {
		const uint8_t *d = e + off;

		if (d[0] || d[1])
			detailed_timing(d);
		else if (d[3] == 0xfc)
			text_descriptor("Name", d);
		else if (d[3] == 0xfe)
			text_descriptor("Text", d);
		else if (d[3] == 0xfd)
			printf("  %-12s vertical %u-%u Hz, horizontal %u-%u kHz, max clock %u MHz\n",
			       "Range", d[5], d[6], d[7], d[8], d[9] * 10);
		/* 0xff is the serial number: private, so not printed. */
	}
	printf("  %-12s %u", "Extensions", e[126]);
	for (size_t b = 1; b <= e[126] && (b + 1) * 128 <= n; b++)
		printf(" [0x%02x%s]", e[b * 128], e[b * 128] == 0x02 ? " CTA-861" :
		       e[b * 128] == 0x70 ? " DisplayID" : "");
	putchar('\n');
	return 0;
}

static int from_file(const char *path, int quiet)
{
	uint8_t buf[128 * 256];
	FILE *f = fopen(path, "rb");

	if (!f) {
		perror(path);
		return 1;
	}
	size_t n = fread(buf, 1, sizeof(buf), f);

	fclose(f);
	return n == 0 && quiet ? 0 : decode(path, buf, n);
}

int main(int argc, char **argv)
{
	int rc = 0;

	if (argc > 1) {
		for (int i = 1; i < argc; i++)
			rc |= from_file(argv[i], 0);
		return rc;
	}
	glob_t g;

	if (glob("/sys/class/drm/card*-*/edid", 0, NULL, &g))
		return 1;
	for (size_t i = 0; i < g.gl_pathc; i++)
		rc |= from_file(g.gl_pathv[i], 1);	/* empty = nothing connected */
	globfree(&g);
	return rc;
}
