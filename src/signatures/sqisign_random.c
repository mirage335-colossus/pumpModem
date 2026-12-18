#include <openssl/rand.h>
#include <stdint.h>
#include <stddef.h>

// SQIsign's randombytes interface returns zero on success.
int datapump_sqisign_random(unsigned char *output, unsigned long long length)
{
    if (length > SIZE_MAX) return -1;
    if (!length) return 0;
    return RAND_priv_bytes_ex(NULL, output, (size_t)length, 256) == 1 ? 0 : -1;
}
