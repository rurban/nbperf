# $NetBSD: Makefile,v 1.1 2009/08/15 16:21:04 joerg Exp $
# random requires bsd-games

PROG=	nbperf
SRCS=	nbperf.c
SRCS+=	nbperf-bdz.c nbperf-chm.c nbperf-chm3.c	graph2.c graph3.c
HEADERS = mi_vector_hash.h mi_wyhash.h wyhash.h fnv3.h fnv16.h crc3.h
PREFIX ?= /usr/local
INCLUDEDIR ?= $(PREFIX)/include
WORDS = /usr/share/dict/words
RANDBIG = _randbig
RANDHEX = _randhex

$(PROG): $(SRCS) mi_vector_hash.c mi_vector_hash.h wyhash.h nbtool_config.h VERSION
	$(CC) $(CPPFLAGS) $(CFLAGS) -DVERSION="\"`cat VERSION`\"" -DHAVE_NBTOOL_CONFIG_H $(SRCS) \
	  mi_vector_hash.c $(LDFLAGS) -o $@ -lm
perf: perf.h perf_test.c perf.cc
	c++ $(CFLAGS) perf.cc -o $@
VERSION: nbtool_config.h $(SRC) $(HEADERS) README.md nbperf.1
	git describe --long --tags --always >$@

$(RANDBIG):
	seq 160000 | random > $@
$(RANDHEX):
	seq 2000 | random | xargs printf "0x%x\n" > $@
_rand200:
	seq 200 | random > $@
_words: $(WORDS)
	cp $(WORDS) $@
_words1000:
	head -n 1000 $(WORDS) > $@
_words100:
	head -n 100 $(WORDS) > $@

check: $(PROG) _words1000 _words $(RANDBIG) $(RANDHEX) _rand200
	@echo test building a few with big sets
	./$(PROG) -o _test_chm.c $(WORDS)
	$(CC) $(CFLAGS) -I. -Dchm -o _test_chm _test_chm.c test_main.c mi_vector_hash.c
	./_test_chm $(WORDS)
	./$(PROG) -a chm3 -o _test_chm3.c $(WORDS)
	$(CC) $(CFLAGS) -I. -Dchm3 -o _test_chm3 _test_chm3.c test_main.c mi_vector_hash.c
	./_test_chm3 $(WORDS)
	./$(PROG) -a bdz -o _test_bdz.c -m _words.map _words
	$(CC) $(CFLAGS) -I. -Dbdz -o _test_bdz _test_bdz.c test_main.c mi_vector_hash.c
	./_test_bdz _words
	./$(PROG) -M -o _test_Mchm.c $(WORDS)
	$(CC) $(CFLAGS) -I. -Dchm -o _test_Mchm _test_Mchm.c test_main.c mi_vector_hash.c
	./_test_Mchm $(WORDS)
	./$(PROG) -M -o _test_Mchm3.c $(WORDS)
	$(CC) $(CFLAGS) -I. -Dchm3 -o _test_Mchm3 _test_Mchm3.c test_main.c mi_vector_hash.c
	./_test_Mchm3 $(WORDS)
	./$(PROG) -M -a bdz -o _test_Mbdz.c -m _words.map _words
	$(CC) $(CFLAGS) -I. -Dbdz -o _test_Mbdz _test_Mbdz.c test_main.c mi_vector_hash.c
	./_test_Mbdz _words
	./$(PROG) -h wyhash -o _test_chm_wy.c $(WORDS)
	$(CC) $(CFLAGS) -I. -Dchm -o _test_chm_wy _test_chm_wy.c test_main.c
	./_test_chm_wy $(WORDS)
	./$(PROG) -h wyhash -a bdz -o _test_bdz_wy.c -m _words.map _words
	$(CC) $(CFLAGS) -I. -Dbdz -o _test_bdz_wy _test_bdz_wy.c test_main.c 
	./_test_bdz_wy _words
	./$(PROG) -h wyhash -a chm3 -o _test_chm3_wy.c $(WORDS)
	$(CC) $(CFLAGS) -I. -Dchm3 -o _test_chm3_wy _test_chm3_wy.c test_main.c
	./_test_chm3_wy $(WORDS)
	@echo
	@echo test building intkeys
	./$(PROG) -I -o _test_int.c $(RANDBIG)
	$(CC) $(CFLAGS) -I. -Dchm -D_INTKEYS -o _test_int _test_int.c test_main.c
	./_test_int $(RANDBIG)
	./$(PROG) -I -a bdz -o _test_intbdz.c -m $(RANDBIG).map $(RANDBIG)
	$(CC) $(CFLAGS) -I. -Dbdz -D_INTKEYS -o _test_intbdz _test_intbdz.c test_main.c
	./_test_intbdz $(RANDBIG)
	./$(PROG) -I -o _test_inthex.c $(RANDHEX)
	$(CC) $(CFLAGS) -I. -Dchm -D_INTKEYS -o _test_inthex _test_inthex.c test_main.c
	./_test_inthex $(RANDHEX)
	./$(PROG) -IM -o _test_Mint.c $(RANDBIG)
	$(CC) $(CFLAGS) -I. -Dchm -D_INTKEYS -o _test_Mint _test_Mint.c test_main.c
	./_test_Mint $(RANDBIG)
	./$(PROG) -Ipd -o _test_dint.c _rand200
	$(CC) $(CFLAGS) -I. -Dchm -D_INTKEYS -o _test_dint _test_dint.c test_main.c
	./_test_dint _rand200
	@echo
	@echo test all combinations and results with a small set
	CFLAGS="$(CFLAGS)" ./test
run-perf: $(PROG) perf
	@echo time all combinations with all set sizes
	git describe --long --tags --always >VERSION
	./perf && ./perf_img.sh && rm VERSION

# libFuzzer targets (clang). For aarch64: CRC_HW_CFLAGS=-march=armv8-a+crc
FUZZ_CC = clang
FUZZ_CFLAGS = -g -O1 -fno-strict-aliasing -fno-omit-frame-pointer \
	-fsanitize=address,undefined -fno-sanitize-recover=undefined
CRC_HW_CFLAGS = -msse4.2
FUZZ_TIME = 60
FUZZERS = fuzz/fuzz_nbperf fuzz/fuzz_hash

fuzz: $(FUZZERS)
fuzz/fuzz_nbperf: fuzz/fuzz_nbperf.c nbperf.c nbperf-bdz.c nbperf-chm.c nbperf-chm3.c \
	  graph2.c graph3.c mi_vector_hash.c nbperf.h graph2.h $(HEADERS) VERSION
	$(FUZZ_CC) $(FUZZ_CFLAGS) -fsanitize=fuzzer -I. \
	  -DVERSION="\"`cat VERSION`\"" -DHAVE_NBTOOL_CONFIG_H \
	  fuzz/fuzz_nbperf.c nbperf-bdz.c nbperf-chm.c nbperf-chm3.c \
	  graph2.c graph3.c mi_vector_hash.c -o $@ -lm
fuzz/crc_sw.o: fuzz/crc_impl.c crc3.h
	$(FUZZ_CC) $(FUZZ_CFLAGS) -I. -DSUFFIX=sw -c fuzz/crc_impl.c -o $@
fuzz/crc_hw.o: fuzz/crc_impl.c crc3.h
	$(FUZZ_CC) $(FUZZ_CFLAGS) $(CRC_HW_CFLAGS) -I. -DSUFFIX=hw -DREQUIRE_HW \
	  -c fuzz/crc_impl.c -o $@
fuzz/fuzz_hash: fuzz/fuzz_hash.c fuzz/crc_sw.o fuzz/crc_hw.o $(HEADERS)
	$(FUZZ_CC) $(FUZZ_CFLAGS) -fsanitize=fuzzer -I. fuzz/fuzz_hash.c \
	  fuzz/crc_sw.o fuzz/crc_hw.o -o $@
fuzz-run: fuzz
	fuzz/run.sh $(FUZZ_TIME)

# Release tarballs from the latest tag (or DIST_TAG=vX.Y.Z), with VERSION,
# plus detached GPG signatures.
DIST_TAG = $(shell git describe --tags --abbrev=0)
DIST_VER = $(DIST_TAG:v%=%)
DIST = nbperf-$(DIST_VER)
dist:
	git archive --prefix=$(DIST)/ \
	  --add-virtual-file=$(DIST)/VERSION:$(DIST_VER) -o $(DIST).tar $(DIST_TAG)
	gzip -9nkf $(DIST).tar
	xz -9kf $(DIST).tar
	rm -f $(DIST).tar
	gpg --yes --armor --detach-sign $(DIST).tar.gz
	gpg --yes --armor --detach-sign $(DIST).tar.xz

clean:
	-rm -f $(PROG) _test_* test_{bdz,chm,chm3}* _words* _rand* a.out \
	  perf _perf_* $(FUZZERS) fuzz/*.o nbperf-*.tar.*
install: $(PROG)
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(INCLUDEDIR) \
	  $(DESTDIR)$(PREFIX)/share/man/man1
	install -m755 $(PROG) $(DESTDIR)$(PREFIX)/bin/$(PROG)
	install -m644 $(HEADERS) $(DESTDIR)$(INCLUDEDIR)
	install -m644 $(PROG).1 $(DESTDIR)$(PREFIX)/share/man/man1/$(PROG).1
