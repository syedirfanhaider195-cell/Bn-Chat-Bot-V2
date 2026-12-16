#include "security.h"

// Calculate the SHA-256 hash of a file to check its integrity.
int sha256File(const char *path, char output[65]) {
    FILE *fp = fopen(path, "rb");
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    unsigned char digest[32], buffer[8192];
    size_t n; int ok = 0, i;
    if (!fp) return 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0) { fclose(fp); return 0; }
    if (BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) != 0) goto done;
    while ((n = fread(buffer, 1, sizeof(buffer), fp)) > 0)
        if (BCryptHashData(h, buffer, (ULONG)n, 0) != 0) goto done;
    if (ferror(fp) || BCryptFinishHash(h, digest, 32, 0) != 0) goto done;
    for (i = 0; i < 32; i++) sprintf(output + i * 2, "%02x", digest[i]);
    output[64] = '\0'; ok = 1;
done:
    if (h) BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(alg, 0);
    fclose(fp); return ok;
}

