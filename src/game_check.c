/*
 * The game check (game_check.h): SHA-1 of default.xbe through Windows' own
 * BCrypt, or the toolkit's on Linux, compared with the supported release's.
 */
#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#else
#include "kernel/kernel.h"
#endif
#include <string.h>

#include "game_check.h"

#if defined(_WIN32)
static int sha1_hex(const void *data, size_t size, char out[41])
{
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    UCHAR digest[20];
    const UCHAR *p = (const UCHAR *)data;
    int ok = 0, i;

    out[0] = 0;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, NULL, 0)))
        return 0;
    if (!BCRYPT_SUCCESS(BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0)))
        goto done;
    /* BCryptHashData takes a ULONG length: feed a large file in pieces. */
    while (size) {
        ULONG n = size > 0x40000000u ? 0x40000000u : (ULONG)size;
        if (!BCRYPT_SUCCESS(BCryptHashData(h, (PUCHAR)p, n, 0)))
            goto done;
        p += n;
        size -= n;
    }
    if (!BCRYPT_SUCCESS(BCryptFinishHash(h, digest, sizeof digest, 0)))
        goto done;
    for (i = 0; i < 20; i++) {
        static const char hex[] = "0123456789abcdef";
        out[2 * i] = hex[digest[i] >> 4];
        out[2 * i + 1] = hex[digest[i] & 15];
    }
    out[40] = 0;
    ok = 1;
done:
    if (h)
        BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
#else
static int sha1_hex(const void *data, size_t size, char out[41])
{
    static const char hex[] = "0123456789abcdef";
    unsigned char digest[20];
    int i;

    const unsigned char *p = (const unsigned char *)data;
    XBOX_SHA_CONTEXT sha;

    xbox_XcSHAInit(&sha);
    while (size) {
        ULONG n = size > 0x1000000u ? 0x1000000u : (ULONG)size;
        xbox_XcSHAUpdate(&sha, p, n);
        p += n;
        size -= n;
    }
    xbox_XcSHAFinal(&sha, digest);
    for (i = 0; i < 20; i++) {
        out[2 * i] = hex[digest[i] >> 4];
        out[2 * i + 1] = hex[digest[i] & 15];
    }
    out[40] = 0;
    return 1;
}
#endif

int dr_game_check(const void *xbe, size_t size, char found[41])
{
    found[0] = 0;
    if (!xbe || !sha1_hex(xbe, size, found))
        return 0;
    return strcmp(found, DR_XBE_SHA1) == 0;
}
