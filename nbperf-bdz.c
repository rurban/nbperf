/*	$NetBSD: nbperf-bdz.c,v 1.10 2021/01/07 16:03:08 joerg Exp $	*/
/*-
 * Copyright (c) 2009, 2012 The NetBSD Foundation, Inc.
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
__RCSID("$NetBSD: nbperf-bdz.c,v 1.10 2021/01/07 16:03:08 joerg Exp $");
#endif

#include <err.h>
#include <inttypes.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <assert.h>

#include "nbperf.h"

/*
 * A full description of the algorithm can be found in:
 * "Simple and Space-Efficient Minimal Perfect Hash Functions"
 * by Botelho, Pagh and Ziviani, proceeedings of WADS 2007.
 */

/*
 * The algorithm is based on random, acyclic 3-graphs.
 *
 * Each edge in the represents a key.  The vertices are the reminder of
 * the hash function mod n.  n = cm with c > 1.23.  This ensures that
 * an acyclic graph can be found with a very high probality.
 *
 * An acyclic graph has an edge order, where at least one vertex of
 * each edge hasn't been seen before.   It declares the first unvisited
 * vertex as authoritive for the edge and assigns a 2bit value to unvisited
 * vertices, so that the sum of all vertices of the edge modulo 4 is
 * the index of the authoritive vertex.
 */

#define GRAPH_SIZE 3
#include "graph2.h"

struct state {
	struct SIZED(graph) graph;
	//uint32_t r;
	uint8_t *visited;
	uint32_t *ranking;
	uint32_t *order; /* rank of the selected vertex -> key index */
	uint8_t *g;
        unsigned g_size;
        unsigned visited_size;
        unsigned ranking_size;
};

static const uint8_t bitmask[] = {
        1, 1 << 1,  1 << 2,  1 << 3, 1 << 4, 1 << 5, 1 << 6, 1 << 7
};
static const uint8_t valuemask[] = { 0xfc, 0xf3, 0xcf, 0x3f };

#define GETBIT(visited, i) ((visited[i >> 3] & bitmask[i & 7]) >> (i & 7))
#define SETBIT(visited, i) (visited[i >> 3] |= bitmask[i & 7])
#define CLRBIT(visited, i) (visited[i >> 3] &= ~bitmask[i & 7])
// g is an array of 2 bits
#define GETI2(g, i) ((uint8_t)((g[i >> 2] >> ((i & 3) << 1U)) & 3))
#define SETI2(g, i, v) (g[i >> 2] &= (uint8_t)((v << ((i & 3) << 1)) | valuemask[i & 3]))
#define UNVISITED 3

static const uint8_t bits_per_byte[256] = {
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,
        3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,
        3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,
        3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,
        3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,
        2, 2, 2, 1, 2, 2, 2, 1, 2, 2, 2, 1, 1, 1, 1, 0
};

static void
assign_nodes(struct state *state)
{
	struct SIZED(edge) *e;
	size_t i, j;

	memset(state->g, 0xff, state->g_size);
	//for (i = 0; i < state->graph.v; ++i)
	//	SETI2(state->g, i, UNVISITED);

	for (i = 0; i < state->graph.e; ++i) {
                
		j = state->graph.output_order[i];
		e = &state->graph.edges[j];
                const uint32_t v0 = e->vertices[0];
                const uint32_t v1 = e->vertices[1];
                const uint32_t v2 = e->vertices[2];
		//DEBUGP("B:%u %u %u -- %u %u %u edge %lu\n", v0, v1, v2,
                //       GETI2(state->g, v0), GETI2(state->g, v1), GETI2(state->g, v2), j);
		if (!GETBIT(state->visited, v0))
                {
			if (!GETBIT(state->visited,v1))
			{
				SETI2(state->g, v1, UNVISITED);
				SETBIT(state->visited, v1);
			}
			if (!GETBIT(state->visited,v2))
			{
				SETI2(state->g, v2, UNVISITED);
				SETBIT(state->visited, v2);
			}
			SETI2(state->g, v0, (6 - (GETI2(state->g, v1) + GETI2(state->g, v2))) % 3);
			SETBIT(state->visited, v0);
		} else if (!GETBIT(state->visited, v1))
                {
			if (!GETBIT(state->visited,v2))
			{
				SETI2(state->g, v2, UNVISITED);
				SETBIT(state->visited, v2);
			}
			SETI2(state->g, v1, (7 - (GETI2(state->g, v0) + GETI2(state->g, v2))) % 3);
			SETBIT(state->visited, v1);
		} else
                {
			SETI2(state->g, v2, (8 - (GETI2(state->g, v0) + GETI2(state->g, v1))) % 3);
			SETBIT(state->visited, v2);
		}
		//DEBUGP("A:%u %u %u -- %u %u %u\n", v0, v1, v2,
                //       GETI2(state->g, v0), GETI2(state->g, v1), GETI2(state->g, v2));
	}
}

/* For each key, the lookup selects vertex h[(g[h0]+g[h1]+g[h2]) % 3], which
   assign_nodes() made the key's assigned (non-UNVISITED) vertex. Its rank
   (assigned vertices below it) is what the generated code computes, so
   order[rank] = key index makes the lookup return the key index. */
static void
build_order(struct state *state)
{
	const uint32_t va = state->graph.va, e = state->graph.e;
	uint32_t *rank = calloc(va + 1, sizeof(uint32_t));
	uint32_t x, j;

	state->order = calloc(e, sizeof(uint32_t));
	if (rank == NULL || state->order == NULL)
		err(1, "malloc failed");
	for (x = 0; x < va; x++)
		rank[x + 1] = rank[x] + (GETI2(state->g, x) != UNVISITED);
	assert(rank[va] == e);
	for (j = 0; j < e; j++) {
		const uint32_t *vs = state->graph.edges[j].vertices;
		const uint32_t sel = vs[(GETI2(state->g, vs[0]) +
		    GETI2(state->g, vs[1]) + GETI2(state->g, vs[2])) % 3];
		assert(GETI2(state->g, sel) != UNVISITED);
		state->order[rank[sel]] = j;
	}
	free(rank);
}

// build the ranking table: number of bits in g
static void
ranking(struct state *state)
{
	size_t i, j;
        const uint32_t k = 1U << 7; // for 32bit ranking
        state->ranking_size = state->graph.va / k + 1;
        state->ranking = (uint32_t*)calloc(state->ranking_size, sizeof(uint32_t));
        state->ranking[0] = 0;
        uint32_t offset = 0U, sum = 0U, size = (k >> 2U),
                nbytes_total = state->g_size * 4, nbytes;
	for (i=1; i < state->ranking_size; i++) {
		nbytes = size < nbytes_total ? size : nbytes_total;
		for (j = 0; j < nbytes; j++) {
			sum += bits_per_byte[*(state->g + offset + j)];
		}
		state->ranking[i] = sum;
		offset += nbytes;
		nbytes_total -= size;
                DEBUGP("ranking[%zu]: %u\n", i, sum);
	}
}

static void
print_hash(struct nbperf *nbperf, struct state *state)
{
	//uint64_t sum;
	size_t i;
        const char *g_type;
        int g_width, per_line;

	print_coda(nbperf);
	fprintf(nbperf->output, "#include <string.h>\n");
        fprintf(nbperf->output, "#if defined __WORDSIZE && __WORDSIZE < 64\n"
                "#define NO_POPCOUNT64\n"
                "#endif\n"
                "#define NO_POPCOUNT64\n"
                "#if !defined NO_POPCOUNT64 && (__GNUC__ > 4 "
                "|| (__GNUC__ == 4 && __GNUC_MINOR__ >= 5))\n" // since gcc 4.5
                "#define HAVE_POPCOUNT64\n"
                "#define popcount64 __builtin_popcountll\n"
                "#else\n");
        fprintf(nbperf->output, "static const uint8_t %s_bits_per_byte[256] = {\n",
                nbperf->hash_name);
        fprintf(nbperf->output,
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,\n"
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,\n"
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t4, 4, 4, 3, 4, 4, 4, 3, 4, 4, 4, 3, 3, 3, 3, 2,\n"
                "\t3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,\n"
                "\t3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,\n"
                "\t3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,\n"
                "\t3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3, 2, 2, 2, 2, 1,\n"
                "\t2, 2, 2, 1, 2, 2, 2, 1, 2, 2, 2, 1, 1, 1, 1, 0 };\n");
        fprintf(nbperf->output, "#endif\n\n");

	if (nbperf->intkeys) {
		inthash4_addprint(nbperf);
	}
	fprintf(nbperf->output,
	    "#define GETI2(g, i) ((uint8_t)((g[i >> 2] >> ((i & 3) << 1U)) & 3))\n\n");
	if (nbperf->embed_data) {
		print_embed_keys(nbperf, "int32_t");
		fprintf(nbperf->output, "\n");
	}

	const char* hashtype = nbperf->n >= 4294967295U ? "uint64_t" : "uint32_t";
	fprintf(nbperf->output, "%s%s\n",
                nbperf->static_hash ? "static " : "", hashtype);
	if (!nbperf->intkeys)
		fprintf(nbperf->output,
		    "%s(const void * __restrict key, size_t keylen)\n",
		    nbperf->hash_name);
	else
		fprintf(nbperf->output,	"%s(const int32_t key)\n", nbperf->hash_name);
	fprintf(nbperf->output, "{\n");

        if (nbperf->n >= 4294967295U) {
                g_type = "uint64_t";
                g_width = 16;
                per_line = 2;
        }
        else if (nbperf->n >= 65536) {
                g_type = "uint32_t";
                g_width = 10;
                per_line = 5;
        }
        else if (nbperf->n >= 256) {
                g_type = "uint16_t";
                g_width = 5;
                per_line = 8;
        }
        else {
                g_type = "uint8_t";
                g_width = 3;
                per_line = 10;
        }
	if (nbperf->embed_map) {
                assert(state->graph.e == nbperf->n);
                fprintf(nbperf->output,
                        "\tstatic const %s output_order[%zu] = {\n",
                        g_type, nbperf->n);
		for (i = 0; i < state->graph.e; ++i) {
                        if (!i)
                                fprintf(nbperf->output, "\t    ");
			fprintf(nbperf->output, "%*u,",
                                g_width, state->order[i]);
                        if ((i + 1) % per_line == 0)
                                fprintf(nbperf->output, "\n\t    ");
                }
                fprintf(nbperf->output, "};\n");
	}
	fprintf(nbperf->output,
                "\tstatic const uint8_t g[%u] = {\n", state->g_size + 1);
	for (i = 0; i < state->g_size; ++i) {
                if (!i)
                        fprintf(nbperf->output, "\t    ");
                fprintf(nbperf->output, " 0x%x,",
                        state->g[i]);
                if ((i + 1) % 10 == 0)
                        fprintf(nbperf->output, "\n\t    ");
	}
	fprintf(nbperf->output, "%s\t 0x00 };\n", (i % 10 ? "\n" : ""));

        //const uint32_t b = 7;       // number of bits of k
        //const uint32_t k = 1U << b; // kth index in ranking
        const int has_ranking = state->ranking_size > 1 || state->ranking[0] != 0;
        if (has_ranking) {
                fprintf(nbperf->output,
                        "\tstatic const uint32_t ranking[%u] = {\n",
                        state->ranking_size);
                for (i = 0; i < state->ranking_size; ++i) {
                        if (!i)
                                fprintf(nbperf->output, "\t    ");
                        fprintf(nbperf->output, "%" PRIu32 ", ", state->ranking[i]);
                        if ((i + 1) % 5 == 0)
                                fprintf(nbperf->output, "\n\t    ");
                }
                fprintf(nbperf->output, "\n\t};\n");
                fprintf(nbperf->output, "\tconst uint32_t b = 7;\n"
                        "\tuint32_t index;\n");
        }
        fprintf(nbperf->output,
                "\tuint32_t base_rank, idx_v, idx_b, end_idx_b;\n");
        if (nbperf->embed_data)
                fprintf(nbperf->output, "\t%s result;\n", hashtype);
	fprintf(nbperf->output, "\tuint32_t vertex;\n");
        if (nbperf->hashes16)
                fprintf(nbperf->output, "\tuint16_t h[%u];\n\n", nbperf->hash_size * 2);
        else
                fprintf(nbperf->output, "\tuint32_t h[%u];\n\n", nbperf->hash_size);

	(*nbperf->print_hash)(nbperf, "\t", "key", "keylen", "h");

	if (nbperf->fastmod) { // TODO and state->graph.v is not power of 2
		if (nbperf->hashes16) {
			fprintf(nbperf->output,
			    "\n\tconst uint32_t m = UINT32_C(0xFFFFFFFF) / %" PRIu32
			    " + 1;\n",
			    state->graph.v);
			fprintf(nbperf->output,
			    "\tconst uint32_t low0 = m * h[0];\n");
			fprintf(nbperf->output,
			    "\tconst uint32_t low1 = m * h[1];\n");
			fprintf(nbperf->output,
			    "\tconst uint32_t low2 = m * h[2];\n");
			fprintf(nbperf->output,
			    "\th[0] = (uint16_t)((((uint64_t)low0) * %" PRIu32
			    ") >> 32);\n",
			    state->graph.v);
			fprintf(nbperf->output,
			    "\th[1] = (uint16_t)((((uint64_t)low1) * %" PRIu32
			    ") >> 32);\n",
			    state->graph.v);
			fprintf(nbperf->output,
			    "\th[2] = (uint16_t)((((uint64_t)low2) * %" PRIu32
			    ") >> 32);\n",
			    state->graph.v);
		} else {
			/* __uint128_t is missing on 32-bit targets; fastmod equals % */
			fprintf(nbperf->output, "\n#ifdef __SIZEOF_INT128__");
			fprintf(nbperf->output,
			    "\n\tconst uint64_t m = UINT64_C(0xFFFFFFFFFFFFFFFF) / %" PRIu32
			    " + 1;\n",
			    state->graph.v);
			fprintf(nbperf->output,
			    "\tconst uint64_t low0 = m * h[0];\n");
			fprintf(nbperf->output,
			    "\tconst uint64_t low1 = m * h[1];\n");
			fprintf(nbperf->output,
			    "\tconst uint64_t low2 = m * h[2];\n");
			fprintf(nbperf->output,
			    "\th[0] = (uint32_t)((((__uint128_t)low0) * %" PRIu32
			    ") >> 64);\n",
			    state->graph.v);
			fprintf(nbperf->output,
			    "\th[1] = (uint32_t)((((__uint128_t)low1) * %" PRIu32
			    ") >> 64);\n",
			    state->graph.v);
			fprintf(nbperf->output,
			    "\th[2] = (uint32_t)((((__uint128_t)low2) * %" PRIu32
			    ") >> 64);\n",
			    state->graph.v);
			fprintf(nbperf->output, "#else\n");
			for (int k = 0; k < 3; k++)
				fprintf(nbperf->output, "\th[%d] = h[%d] %% %" PRIu32 ";\n",
				    k, k, state->graph.v);
			fprintf(nbperf->output, "#endif\n");
		}
	} else {
		fprintf(nbperf->output, "\n\th[0] = h[0] %% %" PRIu32 ";\n",
                        state->graph.v);
		fprintf(nbperf->output, "\th[1] = h[1] %% %" PRIu32 ";\n",
                        state->graph.v);
		fprintf(nbperf->output, "\th[2] = h[2] %% %" PRIu32 ";\n",
		    state->graph.v);
	}

	if (state->graph.hash_fudge & 1)
		fprintf(nbperf->output, "\th[1] ^= (h[0] == h[1]);\n");

	if (state->graph.hash_fudge & 2) {
		fprintf(nbperf->output,
		    "\th[2] ^= (h[0] == h[2] || h[1] == h[2]);\n");
		fprintf(nbperf->output,
		    "\th[2] ^= 2 * (h[0] == h[2] || h[1] == h[2]);\n");
	}

        fprintf(nbperf->output,
                "\tconst uint8_t i = GETI2(g, h[0]) + GETI2(g, h[1]) + GETI2(g, h[2]);\n");
        /* h[] is already reduced; fudged vertices may be >= v */
        fprintf(nbperf->output, "\tvertex = h[i %% 3];\n\n");
        // rank lookup: vertex -> number of assigned vertices below it
        if (has_ranking)
                fprintf(nbperf->output,
                        "\tindex = vertex >> b;\n"
                        "\tbase_rank = ranking[index];\n"
                        "\tidx_v = index << b;\n");
        else
                fprintf(nbperf->output,
                        "\tbase_rank = 0;\n"
                        "\tidx_v = 0;\n");
        fprintf(nbperf->output,
                        "\tidx_b = idx_v >> 2;\n"
                        "\tend_idx_b = vertex >> 2;\n"
                        "\twhile (idx_b < end_idx_b)\n"
                        "\t    base_rank += %s_bits_per_byte[*(g + idx_b++)];\n"
                        "\tidx_v = idx_b << 2;\n"
                        "\twhile (idx_v < vertex)\n"
                        "\t{\n"
                        "\t      if (GETI2(g, idx_v) != 3) base_rank++;\n"
                        "\t      idx_v++;\n"
                        "\t}\n", nbperf->hash_name);
        if (nbperf->embed_map)
                fprintf(nbperf->output, "\t%s (%s)output_order[base_rank];\n",
                        nbperf->embed_data ? "result =" : "return", hashtype);
        else
                fprintf(nbperf->output, "\t%s base_rank;\n",
                        nbperf->embed_data ? "result =" : "return");
        if (nbperf->embed_data) {
                if (!nbperf->intkeys)
                        fprintf(nbperf->output, "\treturn (strcmp(%s_keys[result], key) == 0)"
                                " ? result : (%s)-1;\n",
                                nbperf->hash_name, hashtype);
                else
                        fprintf(nbperf->output,
                                "\treturn (%s_keys[result] == key) ? result : (%s)-1;\n",
                                nbperf->hash_name, hashtype);
        }
	fprintf(nbperf->output, "}\n");

	if (nbperf->map_output != NULL) {
		/* line i: the hash value of key i (the inverse of order[]) */
		uint32_t *key_rank = malloc(state->graph.e * sizeof(uint32_t));
		if (key_rank == NULL)
			err(1, "malloc failed");
		for (i = 0; i < state->graph.e; ++i)
			key_rank[state->order[i]] = i;
		for (i = 0; i < state->graph.e; ++i)
			fprintf(nbperf->map_output, "%" PRIu32 "\n", key_rank[i]);
		free(key_rank);
	}
}

int
bpz_compute(struct nbperf *nbperf)
{
	struct state state = {NULL};
	int retval = -1;
	uint32_t v, e, va;
        const double min_c = 1.24;

	if (nbperf->c == 0)
		nbperf->c = min_c;
	if (nbperf->c != -2 && nbperf->c < min_c)
		errx(1, "The argument for option -c must be at least 1.24");
	if (nbperf->hash_size < 3)
                errx(1, "The hash function must generate at least 3 values");

	(*nbperf->seed_hash)(nbperf);
	e = nbperf->n;

        /* With -c -2 prefer v as next power of two.
           But with bigger sets the space overhead might be too much.
         */
        if (nbperf->c != -2)
                v = nbperf->c * nbperf->n;
        else {
                v = 1 << (uint32_t)ceil(log2((double)nbperf->n));
                nbperf->c = (v * 1.0) / nbperf->n;
                // c might still be too small
                while (nbperf->c < min_c) {
                        v *= 2;
                        nbperf->c = (v * 1.0) / nbperf->n;
                }
        }
        
	if (min_c * nbperf->n > v)
		++v;
	if (v < 8)
		v = 8;
	//state.r = ceil(v / 3);
	//if (state.r % 2) state.r++;
	if (nbperf->allow_hash_fudging)
		va = ((v - 1) | 3) + 1; /* fudging sets the low 2 bits */
	else
		va = v;

	graph3_setup(&state.graph, v, e, va);

        /* hash fudging (-f) can produce vertices up to va - 1 */
        state.g_size = (va + 3) / 4;
	state.g = calloc(state.g_size, sizeof(uint32_t));
        state.visited_size = (va >> 3) + 1;
	state.visited = calloc(state.visited_size, sizeof(uint32_t));

	if (state.g == NULL || state.visited == NULL)
		err(1, "malloc failed");
	if (SIZED2(_hash)(nbperf, &state.graph))
		goto failed;
	if (SIZED2(_output_order)(&state.graph))
		goto failed;
	assign_nodes(&state);
	build_order(&state);
	ranking(&state);
	print_hash(nbperf, &state);

	retval = 0;

failed:
	SIZED2(_free)(&state.graph);
	free(state.g);
        free(state.visited);
        free(state.ranking);
        free(state.order);
	return retval;
}
