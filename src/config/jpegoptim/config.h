/* jpegoptim config.h for AROS x86_64 (mainline ABIv1 and ABIv11 SDKs).
 * The SDK has getopt_long, libgen.h and labs; it has no mkstemps(), so
 * jpegoptim uses its own fallback for the temporary file. */
#define STDC_HEADERS 1
#define SIZEOF_INT 4
#define SIZEOF_LONG 8
#define HAVE_GETOPT_LONG 1
#define HAVE_LABS 1
#define HAVE_GETOPT_H 1
#define HAVE_STRING_H 1
#define HAVE_UNISTD_H 1
#define HAVE_LIBGEN_H 1
#define HAVE_LIBJPEG 1
#define HOST_TYPE "x86_64-aros"
