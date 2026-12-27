/* Compiled twice: -DSUFFIX=sw (portable) and -DSUFFIX=hw -DREQUIRE_HW
   (with the HW CRC32C target flags), so fuzz_hash can compare both paths. */
#include <stddef.h>
#include <stdint.h>
#include "crc3.h"

#if defined(REQUIRE_HW) && !defined(HAVE_HW)
#error "HW CRC32C not enabled: set CRC_HW_CFLAGS (-msse4.2 or -march=armv8-a+crc)"
#endif

#define CAT_(a, b) a##_##b
#define CAT(a, b) CAT_(a, b)

void
CAT(crc2, SUFFIX)(const void *key, size_t len, uint64_t seed, uint64_t *hashes)
{
	crc2(key, len, seed, hashes);
}

void
CAT(crc3, SUFFIX)(const void *key, size_t len, uint64_t seed, uint64_t *hashes)
{
	crc3(key, len, seed, hashes);
}
