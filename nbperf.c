/*	$NetBSD: nbperf.c,v 1.7 2021/01/12 14:21:18 joerg Exp $	*/
/*-
 * Copyright (c) 2009 The NetBSD Foundation, Inc.
 * Copyright (c) 2022 Reini Urban
 * All rights reserved.
 *
 * This code is derived from software contributed to The NetBSD Foundation
 * by Joerg Sonnenberger.
 * Integer keys and more hashes were added by Reini Urban.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE
 * COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
 * OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#if HAVE_NBTOOL_CONFIG_H
#include "nbtool_config.h"
#endif

#ifdef __FreeBSD__
#include <sys/cdefs.h>
__RCSID("$NetBSD: nbperf.c,v 1.7 2021/01/12 14:21:18 joerg Exp $");
#endif

#include <err.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "nbperf.h"
#ifndef VERSION
#define VERSION 3.0
#endif
#define HAVE_CRC

#include "fnv3.h"
#include "mi_vector_hash.h"
#include "mi_wyhash.h"
#ifdef HAVE_CRC
#include "crc3.h"
#endif
#include "fnv16.h"

static void
usage(void)
{
	fprintf(stderr,
	    "rurban/nbperf v%s\n"
	    "nbperf [-dfIMps] [-c utilisation] [-i iterations] [-n name] "
                "[-h hash] [-o output] [-m mapfile] input\n", VERSION);
	exit(1);
}

#if HAVE_NBTOOL_CONFIG_H
#define arc4random() rand()
#endif

static void
mi_vector_hash_seed(struct nbperf *nbperf)
{
	static uint32_t predictable_counter;
	if (nbperf->predictable)
		nbperf->seed[0] = predictable_counter++;
	else
		nbperf->seed[0] = arc4random();
}

static void
mi_vector_hash_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t hashes[3])
{
	mi_vector_hash(key, keylen, nbperf->seed[0], hashes);
}

void
mi_vector_hash_print(struct nbperf *nbperf, const char *indent, const char *key,
    const char *keylen, const char *hash)
{
	fprintf(nbperf->output,
	    "%smi_vector_hash(%s, %s, UINT32_C(0x%08" PRIx32 "), %s%s);\n",
	    indent, key, keylen, nbperf->seed[0],
		nbperf->hashes16 ? "(uint32_t *)" : "", hash);
}

static void
wyhash_seed(struct nbperf *nbperf)
{
	static uint32_t predictable_counter;
	if (nbperf->predictable) {
		nbperf->seed[0] = predictable_counter++;
		nbperf->seed[1] = predictable_counter++;
	} else {
		nbperf->seed[0] = arc4random();
		nbperf->seed[1] = arc4random();
	}
	if (nbperf->seed[0] == UINT32_C(0x14cc886e) ||
	    nbperf->seed[0] == UINT32_C(0xd637dbf3))
		nbperf->seed[0]++;
	if (nbperf->seed[1] == UINT32_C(0x14cc886e) ||
	    nbperf->seed[1] == UINT32_C(0xd637dbf3))
		nbperf->seed[1]++;
}

static void
wyhash2_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
	mi_wyhash2(key, keylen, seed, hashes);
}
static void
wyhash4_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
	mi_wyhash4(key, keylen, seed, (uint64_t *)hashes);
}
static void
wyhash_print(struct nbperf *nbperf, const char *indent, const char *key,
    const char *keylen, const char *hash)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
        if (nbperf->compute_hash == wyhash2_compute)
		fprintf(nbperf->output,
		    "%smi_wyhash2(%s, %s, UINT64_C(0x%" PRIx64
		    "), (uint32_t*)%s);\n",
		    indent, key, keylen, seed, hash);
        else
		fprintf(nbperf->output,
		    "%smi_wyhash4(%s, %s, UINT64_C(0x%" PRIx64
		    "), (uint64_t*)%s);\n",
		    indent, key, keylen, seed, hash);
}
static void
fnv_seed(struct nbperf *nbperf)
{
	static uint32_t predictable_counter = 0;
	if (nbperf->predictable) {
		nbperf->seed[0] = (uint32_t)(0x85ebca6b *
		    ++predictable_counter);
		nbperf->seed[1] = predictable_counter;
	} else {
		nbperf->seed[0] = arc4random();
		nbperf->seed[1] = arc4random();
	}
}
static void
fnv3_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
	fnv3(key, keylen, seed, (uint64_t *)hashes);
}
static void
fnv_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
	fnv(key, keylen, seed, (uint64_t *)hashes);
}
static void
fnv32_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	fnv32_2(key, keylen, nbperf->seed[0], nbperf->seed[1], hashes);
}
static void
fnv16_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
  fnv16_2(key, keylen, nbperf->seed[0] & 0xffff, nbperf->seed[0] >> 16, (uint16_t*)hashes);
}
static void
fnv_print(struct nbperf *nbperf, const char *indent, const char *key,
    const char *keylen, const char *hash)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
	if (nbperf->compute_hash == fnv32_compute)
		fprintf(nbperf->output,
		    "%sfnv32_2(%s, %s, 0x%" PRIx32 ", 0x%" PRIx32 ", (uint32_t*)%s);\n",
		    indent, key, keylen, nbperf->seed[0], nbperf->seed[1], hash);
	else if (nbperf->compute_hash == fnv16_compute)
		fprintf(nbperf->output,
		    "%sfnv16_2(%s, %s, 0x%" PRIx16 ", 0x%" PRIx16 ", (uint16_t*)%s);\n",
                        indent, key, keylen, nbperf->seed[0] & 0xffff, nbperf->seed[0] >> 16, hash);
	else
		fprintf(nbperf->output,
		    "%sfnv%s(%s, %s, UINT64_C(0x%" PRIx64
		    "), (uint64_t*)%s);\n",
		    indent, nbperf->compute_hash == fnv3_compute ? "3" : "",
		    key, keylen, seed, hash);
}

#ifdef HAVE_CRC
static void
crc_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
        // produces three 32bit hashes from 2 seeds
	crc3(key, keylen, seed, (uint64_t *)hashes);
}
static void
crc2_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
        // produces one 64bit hash, resp. two 32bit hashes
	crc2(key, keylen, seed, (uint64_t *)hashes);
}
static void
crc_print(struct nbperf *nbperf, const char *indent, const char *key,
    const char *keylen, const char *hash)
{
	uint64_t seed = *(uint64_t *)nbperf->seed;
	fprintf(nbperf->output,
	    "%scrc%s(%s, %s, UINT64_C(0x%" PRIx64 "), (uint64_t*)%s);\n",
	    indent, nbperf->compute_hash == crc2_compute ? "2" : "3", key,
	    keylen, seed, hash);
}
#endif

void
inthash_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	(void)keylen;
        /* mult factor from CityHash to reach into 2nd 32bit slot */
	*(uint64_t *)hashes = ((int64_t)(intptr_t)key *
				  (UINT64_C(0x9DDFEA08EB382D69) +
				      (uint64_t)nbperf->seed[0])) +
	    nbperf->seed[1];
}
void
inthash2_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	(void)keylen;
	*hashes = ((int32_t)(ptrdiff_t)key * (UINT32_C(0xEB382D69) + nbperf->seed[0])) +
	    nbperf->seed[1];
}
// TODO inthash16 for 16bit
void
inthash_addprint(struct nbperf *nbperf)
{
	if (!nbperf->hashes16) {
		fprintf(nbperf->output,
		    "\nstatic inline void _inthash(const int32_t key, uint64_t *h)\n{\n");
		fprintf(nbperf->output,
		    "\t*h = ((int64_t)key * (UINT64_C(0x9DDFEA08EB382D69) + UINT64_C(%u)))\n"
		    "\t\t + UINT32_C(%u);\n",
		    nbperf->seed[0], nbperf->seed[1]);
        } else {
		fprintf(nbperf->output,
		    "\nstatic inline void _inthash2(const int32_t key, uint32_t *h)\n{\n");
		fprintf(nbperf->output,
		    "\t*h = (key * (UINT32_C(0xEB382D69) + UINT32_C(%u)))\n"
		    "\t\t + UINT32_C(%u);\n",
		    nbperf->seed[0], nbperf->seed[1]);
	}
	fprintf(nbperf->output, "}\n\n");
}

void
inthash4_compute(struct nbperf *nbperf, const void *key, size_t keylen,
    uint32_t *hashes)
{
	uint64_t *h64 = (uint64_t *)hashes;
	(void)keylen;
        /* mult factor from CityHash to reach into 2nd 32bit slot, but
           not the 3rd */
	h64[0] = ((int64_t)(intptr_t)key *
		     (UINT64_C(0x9DDFEA08EB382D69) +
			 (uint64_t)nbperf->seed[0])) +
	    nbperf->seed[1];
	/* only needed with 4x 32bit hashes, with 4x 16bit not */
	if (!nbperf->hashes16)
		h64[1] = ((int64_t)(intptr_t)key * (uint64_t)nbperf->seed[0]) +
		    nbperf->seed[1];
}
void
inthash4_addprint(struct nbperf *nbperf)
{
	fprintf(nbperf->output,
	    "\nstatic inline void _inthash4(const int32_t key, uint64_t *h)\n");
	fprintf(nbperf->output, "{\n");
	fprintf(nbperf->output,
	    "\t*h = (int64_t)key * (UINT64_C(0x9DDFEA08EB382D69) + UINT64_C(%u))\n"
	    "\t\t + UINT32_C(%u);\n",
	    nbperf->seed[0], nbperf->seed[1]);
	/* only needed with 4x 32bit hashes, with 4x 16bit not */
	if (!nbperf->hashes16)
		fprintf(nbperf->output,
		    "\t*(h+1) = ((int64_t)key * UINT64_C(%u)) + UINT32_C(%u);\n",
		    nbperf->seed[0], nbperf->seed[1]);
	fprintf(nbperf->output, "}\n\n");
}
void
inthash_print(struct nbperf *nbperf, const char *indent, const char *key,
    const char *keylen, const char *hash)
{
	(void)keylen;
	if (nbperf->hashes16)
		fprintf(nbperf->output, "%s_inthash2(%s, (uint32_t*)%s);\n",
		    indent, key, hash);
	else
		fprintf(nbperf->output, "%s_inthash(%s, (uint64_t*)%s);\n",
		    indent, key, hash);
}
void
inthash4_print(struct nbperf *nbperf, const char *indent, const char *key,
    const char *keylen, const char *hash)
{
	(void)keylen;
        fprintf(nbperf->output, "%s_inthash4(%s, (uint64_t*)%s);\n", indent, key,
		    hash);
}

/* Print the keys array for -d (embed_data): C strings, or integers of
   int_type with -I. */
void
print_embed_keys(struct nbperf *nbperf, const char *int_type)
{
	const int per_line = nbperf->intkeys ? 10 : 4;
	if (nbperf->intkeys)
		fprintf(nbperf->output, "%sconst %s %s_keys[%zu] = {\n",
		    nbperf->static_hash ? "static " : "", int_type,
		    nbperf->hash_name, nbperf->n);
	else
		fprintf(nbperf->output, "%sconst char * const %s_keys[%zu] = {\n",
		    nbperf->static_hash ? "static " : "",
		    nbperf->hash_name, nbperf->n);
	for (size_t i = 0; i < nbperf->n; i++) {
		if (!i)
			fprintf(nbperf->output, "\t");
		if (nbperf->intkeys)
			fprintf(nbperf->output, "%ld,", (long)nbperf->keys[i]);
		else
			fprintf(nbperf->output, "\"%s\",", nbperf->keys[i]);
		if ((i + 1) % per_line)
			fprintf(nbperf->output, " ");
		else
			fprintf(nbperf->output, "\t/* %zu */\n\t", i + 1);
	}
	fprintf(nbperf->output, "};\n");
}

void
print_coda(struct nbperf *nbperf)
{
	int saw_dash = 0;
	fprintf(nbperf->output, "/* generated with rurban/nbperf ");
#ifdef VERSION
	fprintf(nbperf->output, "%s ", VERSION);
#endif
	if (nbperf->allow_hash_fudging) {
		fprintf(nbperf->output, "%sf", saw_dash ? "" : "-");
		saw_dash = 1;
	}
	if (nbperf->intkeys) {
		fprintf(nbperf->output, "%sI", saw_dash ? "" : "-");
		saw_dash = 1;
	}
	if (nbperf->predictable) {
		fprintf(nbperf->output, "%sp", saw_dash ? "" : "-");
		saw_dash = 1;
	}
	if (nbperf->static_hash) {
		fprintf(nbperf->output, "%ss", saw_dash ? "" : "-");
		saw_dash = 1;
	}
	/*
	if (nbperf->c > 0)
	    fprintf(nbperf->output, " -c %f", nbperf->c);
	*/
	if (nbperf->input)
		fprintf(nbperf->output, " %s", nbperf->input);
	fprintf(nbperf->output,
	    " */\n/* seed[0]: %" PRIu32 ", seed[1]: %" PRIu32 " */\n",
	    nbperf->seed[0], nbperf->seed[1]);

	//if (!nbperf->intkeys)
	//	fprintf(nbperf->output, "#include <stdlib.h>\n");
	fprintf(nbperf->output, "#include <stdint.h>\n");
	if (nbperf->hash_header)
		fprintf(nbperf->output, "#include \"%s\"\n\n",
		    nbperf->hash_header);
}

static void
set_hash(struct nbperf *nbperf, const char *arg)
{
	if (strcmp(arg, "mi_vector_hash") == 0) {
		nbperf->hash_size = 3; // needed for chm3 and bdz
		nbperf->hash_header = "mi_vector_hash.h";
		nbperf->seed_hash = mi_vector_hash_seed;
		nbperf->compute_hash = mi_vector_hash_compute;
		nbperf->print_hash = mi_vector_hash_print;
#ifdef ASAN
		errx(1, "This hash function is disallowed with address-sanitizer");
#else
# if defined(__has_feature)
#  if __has_feature(address_sanitizer)
		errx(1, "This hash function is disallowed with address-sanitizer");
#  endif
# endif
#endif
		return;
	} else if (strcmp(arg, "wyhash") == 0) {
		nbperf->hash_size = 4;
		nbperf->compute_hash = wyhash4_compute;
		nbperf->hash_header = "mi_wyhash.h";
		nbperf->seed_hash = wyhash_seed;
		nbperf->print_hash = wyhash_print;
		return;
	} else if (strcmp(arg, "fnv") == 0) {
		nbperf->hash_size = 4;
		nbperf->compute_hash = fnv3_compute;
		nbperf->hash_header = "fnv3.h";
		nbperf->seed_hash = fnv_seed;
		nbperf->print_hash = fnv_print;
		return;
	} else if (strcmp(arg, "inthash") == 0) {
		nbperf->hash_header = NULL;
		nbperf->hash_size = 2;
		nbperf->compute_hash = inthash_compute;
		nbperf->seed_hash = fnv_seed;
		nbperf->print_hash = inthash_print;
		return;
	}
#ifdef HAVE_CRC
	else if (strcmp(arg, "crc") == 0) {
		nbperf->hash_size = 3;
		nbperf->compute_hash = crc_compute;
		nbperf->hash_header = "crc3.h";
		nbperf->seed_hash = fnv_seed;
		nbperf->print_hash = crc_print;
		return;
	}
#endif
	else if (strcmp(arg, "fnv32") == 0) {
		nbperf->hash_size = 2;
		nbperf->compute_hash = fnv32_compute;
		nbperf->hash_header = "fnv3.h";
		nbperf->seed_hash = fnv_seed;
		nbperf->print_hash = fnv_print;
		return;
        }
	else if (strcmp(arg, "fnv16") == 0) {
		nbperf->hash_size = 2;
		nbperf->compute_hash = fnv16_compute;
		nbperf->hash_header = "fnv16.h";
		nbperf->seed_hash = fnv_seed;
		nbperf->print_hash = fnv_print;
		return;
        }
	errx(1, "Unknown hash function: %s. "
             "Known hashes: mi_vector_hash wyhash fnv fnv32 fnv16 crc",
             arg);
}

/* Pick the hash variant for the algorithm and key count.
   Returns NULL or an error message. */
static const char *
select_hash(struct nbperf *nbperf, int (*build_hash)(struct nbperf *))
{
	if (nbperf->hash_size > NBPERF_MAX_HASH_SIZE)
		return "Hash function creates too many output values";
	if (nbperf->hash_size < NBPERF_MIN_HASH_SIZE)
		return "Hash function creates not enough output values";

	if (build_hash == bpz_compute || build_hash == chm3_compute) {
		if (nbperf->intkeys) {
			nbperf->hash_size = 4;
			nbperf->compute_hash = inthash4_compute;
                        nbperf->print_hash = inthash4_print;
		}
		if (nbperf->hash_size < 3)
			return "Unsupported algorithm with this hash_size";
	}

	/* with less keys we can use smaller and esp. faster 16bit hashes */
	if (nbperf->n <= 65534) {
		nbperf->hashes16 = 1;
		if (build_hash == chm_compute) {
			if (nbperf->intkeys > 0) {
				if (nbperf->hash_size == 2)
                                        // TODO inthash16 for 16bit CPU's
					nbperf->compute_hash = inthash2_compute;
				else
					nbperf->compute_hash = inthash_compute;
#ifdef HAVE_CRC
			} else if (nbperf->compute_hash == crc_compute) {
				nbperf->hash_size = 2;
				nbperf->compute_hash = crc2_compute;
#endif
			} else if (nbperf->compute_hash == wyhash4_compute) {
				nbperf->hash_size = 2;
				nbperf->compute_hash = wyhash2_compute;
			} else if (nbperf->compute_hash == fnv3_compute) {
				nbperf->hash_size = 2;
				nbperf->compute_hash = fnv_compute;
			}
		}
	} else if (build_hash == chm_compute) {
		if (nbperf->compute_hash == fnv3_compute) {
			nbperf->hash_size = 2;
			nbperf->compute_hash = fnv_compute;
		}
#ifdef HAVE_CRC
		else if (nbperf->compute_hash == crc_compute) {
			nbperf->hash_size = 2;
			nbperf->compute_hash = crc2_compute;
		}
#endif
	}
	return NULL;
}

// chm needs 20, bpz 1000
#define MAX_ITERATIONS 1000U

/* Retry build_hash with new seeds until it succeeds.
   max_iterations == MAX_ITERATIONS means unlimited.
   progress (may be NULL) gets a '.' per failed iteration.
   Returns NULL or an error message. */
static const char *
build(struct nbperf *nbperf, int (*build_hash)(struct nbperf *),
    uint32_t max_iterations, FILE *progress)
{
	int looped = 0;
	const char *errmsg = NULL;
	while ((*build_hash)(nbperf)) {
		if (nbperf->has_duplicates) {
			errmsg = "Duplicate keys detected";
			break;
		}
		if (progress)
			fputc('.', progress);
		if (!looped)
			nbperf->check_duplicates = 1;
		looped = 1;
		if (max_iterations == MAX_ITERATIONS)
			continue;
		if (--max_iterations == 0) {
			errmsg = "Iteration count reached";
			break;
		}
	}
	if (looped && progress)
		fputc('\n', progress);
	return errmsg;
}

int
main(int argc, char **argv)
{
	struct nbperf nbperf = {
		.c = 0,
		.hash_name = "hash",
		.map_output = NULL,
		.input = NULL,
		.output = NULL,
		.static_hash = 0,
		.check_duplicates = 0,
		.has_duplicates = 0,
		.allow_hash_fudging = 0,
		.intkeys = 0,
		.embed_data = 0,
		.embed_map = 1,
	};
	FILE *input;
	size_t curlen = 0, curalloc = 0;
	char *line, *eos;
	ssize_t line_len;
	size_t line_allocated;
	const char **keys = NULL;
	size_t *keylens = NULL;
	uint32_t max_iterations = MAX_ITERATIONS;
	long tmp;
	const char *errmsg;
	int ch;
	int (*build_hash)(struct nbperf *) = chm_compute;

#ifdef ASAN
	set_hash(&nbperf, "wyhash");
#else
# if defined(__has_feature)
#  if __has_feature(address_sanitizer)
	set_hash(&nbperf, "wyhash");
#  else
	set_hash(&nbperf, "mi_vector_hash");
#  endif
# else
	set_hash(&nbperf, "mi_vector_hash");
# endif
#endif

	while ((ch = getopt(argc, argv, "a:c:dfh:i:m:n:o:psIM")) != -1) {
		switch (ch) {
		case 'a':
			/* Accept bdz as alias for netbsd-6 compat. */
			if (strcmp(optarg, "chm") == 0)
				build_hash = chm_compute;
			else if (strcmp(optarg, "chm3") == 0)
				build_hash = chm3_compute;
			else if ((strcmp(optarg, "bpz") == 0 ||
                                  strcmp(optarg, "bdz") == 0))
				build_hash = bpz_compute;
			else
				errx(1, "Unsupported algorithm -a %s. Only chm,chm3,bpz,bdz.", optarg);
			break;
		case 'c':
			errno = 0;
			nbperf.c = strtod(optarg, &eos);
			if (errno || eos[0] || !nbperf.c)
				errx(2, "Invalid argument for -c");
			break;
		case 'd':
			nbperf.embed_data = 1;
			break;
		case 'f':
			nbperf.allow_hash_fudging = 1;
			break;
		case 'h':
			set_hash(&nbperf, optarg);
			break;
		case 'i':
			errno = 0;
			tmp = strtol(optarg, &eos, 0);
			if (errno || eos == optarg || eos[0] || tmp < 0 ||
			    tmp > 10000)
				errx(2, "-i %ld iteration count must be < 10000", tmp);
			max_iterations = (uint32_t)tmp;
			break;
		case 'I':
			nbperf.intkeys = 1;
			set_hash(&nbperf, "inthash");
			if (strcmp(nbperf.hash_name, "hash") == 0)
				nbperf.hash_name = "inthash";
			break;
		case 'M':
			nbperf.fastmod = 1;
			break;
		case 'm':
			if (nbperf.map_output)
				fclose(nbperf.map_output);
			nbperf.map_output = fopen(optarg, "w");
			if (nbperf.map_output == NULL)
				err(2, "cannot open map file");
                        nbperf.embed_map = 0;
			break;
		case 'n':
			nbperf.hash_name = optarg;
			break;
		case 'o':
			if (nbperf.output)
				fclose(nbperf.output);
			nbperf.output = fopen(optarg, "w");
			if (nbperf.output == NULL)
				err(2, "cannot open output file");
			break;
		case 'p':
			nbperf.predictable = 1;
			break;
		case 's':
			nbperf.static_hash = 1;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;

	if (argc > 1)
		usage();

	if (argc == 1) {
		input = fopen(argv[0], "r");
		if (input == NULL)
			err(1, "can't open input file");
		nbperf.input = argv[0];
	} else {
		input = stdin;
		nbperf.input = "<stdin>";
	}

	if (nbperf.output == NULL)
		nbperf.output = stdout;

	line = NULL;
	line_allocated = 0;
	while ((line_len = getline(&line, &line_allocated, input)) != -1) {
		if (line_len && line[line_len - 1] == '\n')
			--line_len;
		if (curlen == curalloc) {
			if (curalloc < 256)
				curalloc = 256;
			else
				curalloc += curalloc;
			keys = realloc(keys, curalloc * sizeof(*keys));
			if (keys == NULL)
				err(1, "realloc failed");
			keylens = realloc(keylens, curalloc * sizeof(*keylens));
			if (keylens == NULL)
				err(1, "realloc failed");
		}
		if (nbperf.intkeys) {
			uint64_t i;
			if (!line_len || line[0] == '#') {
				continue; // skip comment or empy lines, intkeys only
			}
			if (line[0] == '0' &&
			    (line[1] == 'x' || line[1] == 'X')) {
				if (1 != sscanf(&line[2], "%" SCNx64, &i))
					errx(2,
					    "Invalid integer hex key \"%s\" at line %zu of %s",
					    line, curlen, nbperf.input);
			} else {
				errno = 0;
				i = strtod(line, &eos);
				if (errno || (eos[0] != '\n' && eos[0] != '\r'))
					errx(2,
					    "Invalid integer key \"%s\" at line %zu of %s",
					    line, curlen, nbperf.input);
			}
			memcpy(&keys[curlen], &i, sizeof(char *));
		} else if (line_len % 4 == 0) {
			if ((keys[curlen] = strndup(line, line_len)) == NULL)
				err(1, "strndup failed");
		} else {
			ssize_t padded_len = line_len + (4 - (line_len % 4));
			if ((keys[curlen] = calloc(padded_len, 1)) == NULL)
				err(1, "calloc failed");
			memcpy((void *)keys[curlen], line, line_len);
		}

		keylens[curlen] = line_len;
		++curlen;
	}
	free(line);

	if (input != stdin)
		fclose(input);

	nbperf.n = curlen;
	nbperf.keys = keys;
	nbperf.keylens = keylens;

	if ((errmsg = select_hash(&nbperf, build_hash)))
		errx(1, "%s", errmsg);
	if ((errmsg = build(&nbperf, build_hash, max_iterations, stderr)))
		errx(1, "%s", errmsg);

	free(keylens);
	if (!nbperf.intkeys)
		for (unsigned i = 0; i < curlen; i++)
			free((void *)keys[i]);
	free(keys);
	if (nbperf.output)
		fclose(nbperf.output);
	if (nbperf.map_output)
		fclose(nbperf.map_output);
	return 0;
}
