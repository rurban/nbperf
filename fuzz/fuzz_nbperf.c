/*
 * libFuzzer target: run the nbperf generator in-process on a fuzzed key set.
 *
 * Input layout:
 *   byte 0: bits 0-1 algorithm (chm, chm3, bdz), bit 2 intkeys,
 *           bits 3-5 hash, bit 6 hash fudging, bit 7 fastmod
 *   byte 1: bit 0 embed_data, bit 1 static, bits 2-3 utilisation mode
 *   byte 2: utilisation fraction / rand() seed
 *   rest:   keys, one per '\n'-terminated line (as nbperf reads them),
 *           or 8-byte native integers with intkeys.
 *
 * Checks: sanitizers, the graph asserts, no exit() on valid options,
 * and that the -m map is a permutation of [0, n).
 */
#define _GNU_SOURCE /* open_memstream */
#define main nbperf_main
#include "../nbperf.c"
#undef main

#define MAX_KEYS 4096
#define MAX_FUZZ_ITERATIONS 100

static const char *const hashes[] = {
	"mi_vector_hash", "wyhash", "fnv", "fnv32", "fnv16", "crc",
};
static int (*const algs[])(struct nbperf *) = {
	chm_compute, chm3_compute, bpz_compute,
};

/* Allocate a key exactly as main() does (padded to a multiple of 4). */
static char *
dup_key(const uint8_t *p, size_t len)
{
	char *k;
	if (len % 4 == 0) {
		if ((k = malloc(len + 1)) == NULL)
			abort();
		memcpy(k, p, len);
		k[len] = '\0';
	} else {
		if ((k = calloc(len + (4 - len % 4), 1)) == NULL)
			abort();
		memcpy(k, p, len);
	}
	return k;
}

static void
check_map(char *buf, size_t len, size_t n)
{
	uint8_t *seen = calloc(n, 1);
	size_t lines = 0;
	char *p = buf, *end = buf + len;
	if (seen == NULL)
		abort();
	while (p < end) {
		char *eol;
		unsigned long v = strtoul(p, &eol, 10);
		if (eol == p || *eol != '\n' || v >= n || seen[v]) {
			fprintf(stderr, "map entry %zu invalid or duplicate: %.*s\n",
			    lines, (int)(eol - p), p);
			abort();
		}
		seen[v] = 1;
		lines++;
		p = eol + 1;
	}
	if (lines != n) {
		fprintf(stderr, "map has %zu entries, expected %zu\n", lines, n);
		abort();
	}
	free(seen);
}

int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static FILE *devnull;
	struct nbperf nbperf = {
		.hash_name = "hash",
		.embed_map = 0,
	};
	int (*build_hash)(struct nbperf *);
	const char **keys;
	size_t *keylens;
	size_t n = 0, i;
	char *map = NULL;
	size_t maplen = 0;
	double min_c;
	uint8_t o0, o1, o2;

	if (size < 4)
		return 0;
	if (devnull == NULL && (devnull = fopen("/dev/null", "w")) == NULL)
		abort();
	o0 = data[0];
	o1 = data[1];
	o2 = data[2];
	data += 3;
	size -= 3;

	build_hash = algs[(o0 & 3) % 3];
	if (o0 & 4) {
		nbperf.intkeys = 1;
		nbperf.hash_name = "inthash";
		set_hash(&nbperf, "inthash");
	} else if (((o0 >> 3) & 7) % 6 == 0) {
		/* set_hash() refuses mi_vector_hash under ASan because generated
		   code reads whole words past unpadded keys; the generator itself
		   pads keys (dup_key), so it is safe here. */
		nbperf.hash_size = 3;
		nbperf.hash_header = "mi_vector_hash.h";
		nbperf.seed_hash = mi_vector_hash_seed;
		nbperf.compute_hash = mi_vector_hash_compute;
		nbperf.print_hash = mi_vector_hash_print;
	} else {
		set_hash(&nbperf, hashes[((o0 >> 3) & 7) % 6]);
	}
	nbperf.allow_hash_fudging = (o0 >> 6) & 1;
	nbperf.fastmod = (o0 >> 7) & 1;
	nbperf.embed_data = o1 & 1;
	nbperf.static_hash = (o1 >> 1) & 1;
	min_c = build_hash == chm_compute ? 2.0 : 1.24;
	switch ((o1 >> 2) & 3) {
	case 0: nbperf.c = 0; break;
	case 1: nbperf.c = -2; break;
	case 2: nbperf.c = min_c + o2 / 256.0; break;
	case 3: nbperf.c = min_c + o2 / 16.0; break;
	}
	srand(o2);

	keys = calloc(MAX_KEYS, sizeof(*keys));
	keylens = calloc(MAX_KEYS, sizeof(*keylens));
	if (keys == NULL || keylens == NULL)
		abort();
	if (nbperf.intkeys) {
		for (; size >= 8 && n < MAX_KEYS; data += 8, size -= 8, n++) {
			memcpy(&keys[n], data, sizeof(uint64_t));
			keylens[n] = 8;
		}
	} else {
		/* getline() semantics: a trailing '\n' does not start a key */
		while (size > 0 && n < MAX_KEYS) {
			const uint8_t *nl = memchr(data, '\n', size);
			size_t len = nl ? (size_t)(nl - data) : size;
			keys[n] = dup_key(data, len);
			keylens[n++] = len;
			if (!nl)
				break;
			data = nl + 1;
			size -= len + 1;
		}
	}
	if (n == 0)
		goto out;
	nbperf.n = n;
	nbperf.keys = keys;
	nbperf.keylens = keylens;
	nbperf.output = devnull;
	if ((nbperf.map_output = open_memstream(&map, &maplen)) == NULL)
		abort();

	if (select_hash(&nbperf, build_hash) == NULL &&
	    build(&nbperf, build_hash, MAX_FUZZ_ITERATIONS, NULL) == NULL) {
		fclose(nbperf.map_output);
		nbperf.map_output = NULL;
		check_map(map, maplen, n);
	}
	if (nbperf.map_output)
		fclose(nbperf.map_output);
	free(map);
out:
	if (!nbperf.intkeys)
		for (i = 0; i < n; i++)
			free((void *)keys[i]);
	free(keys);
	free(keylens);
	return 0;
}
