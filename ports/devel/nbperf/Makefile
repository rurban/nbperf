PORTNAME=	nbperf
DISTVERSION=	3.2.1
CATEGORIES=	devel
MASTER_SITES=	https://github.com/rurban/nbperf/releases/download/v${DISTVERSION}/

MAINTAINER=	reini.urban@gmail.com
COMMENT=	Compute a minimal perfect hash function (improved NetBSD nbperf)
WWW=		https://github.com/rurban/nbperf

LICENSE=	BSD2CLAUSE UNLICENSE
LICENSE_COMB=	multi
LICENSE_FILE_BSD2CLAUSE=	${WRKSRC}/LICENSE

USES=		gmake tar:xz

MAKEFILE=	GNUmakefile
MAKE_ARGS=	CC="${CC}" \
		CFLAGS="${CFLAGS} -DNDEBUG -fno-strict-aliasing" \
		LDFLAGS="${LDFLAGS}"
ALL_TARGET=	nbperf
TEST_TARGET=	check

NBPERF_HEADERS=	crc3.h fnv16.h fnv3.h mi_vector_hash.h mi_wyhash.h wyhash.h

PLIST_FILES=	${DATADIR_REL}/mi_vector_hash.c \
		${NBPERF_HEADERS:S|^|include/nbperf/|} \
		bin/nbperf \
		share/man/man1/nbperf.1.gz

post-patch:
	${ECHO_CMD} ${DISTVERSION} > ${WRKSRC}/VERSION

do-install:
	${INSTALL_PROGRAM} ${WRKSRC}/nbperf ${STAGEDIR}${PREFIX}/bin
	${INSTALL_MAN} ${WRKSRC}/nbperf.1 ${STAGEDIR}${PREFIX}/share/man/man1
	${MKDIR} ${STAGEDIR}${PREFIX}/include/nbperf ${STAGEDIR}${DATADIR}
	${INSTALL_DATA} ${NBPERF_HEADERS:S|^|${WRKSRC}/|} \
		${STAGEDIR}${PREFIX}/include/nbperf
	${INSTALL_DATA} ${WRKSRC}/mi_vector_hash.c ${STAGEDIR}${DATADIR}

.include <bsd.port.mk>
