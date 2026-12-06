#include "signature_backend_detail.h"

#include <api.h>
#include <mldsa_native.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>

static int mldsa_sign(uint8_t* signature, size_t* length, const uint8_t* message,
                      size_t message_length, const uint8_t* private_key)
{
    return crypto_sign_signature(signature, length, message, message_length, NULL, 0, private_key);
}

static int mldsa_verify(const uint8_t* signature, size_t length, const uint8_t* message,
                        size_t message_length, const uint8_t* public_key)
{
    return crypto_sign_verify(signature, length, message, message_length, NULL, 0, public_key);
}

static int mldsa_keypair_matches(const uint8_t* public_key, const uint8_t* private_key)
{
    uint8_t derived[MLDSA44_PUBLICKEYBYTES];
    const int status = MLD_API_NAMESPACE(pk_from_sk)(derived, private_key);
    return status == 0 ? CRYPTO_memcmp(public_key, derived, sizeof derived) : status;
}

static const struct datapump_fast_signature_backend falcon = {
    {PQCLEAN_FALCON1024_CLEAN_CRYPTO_PUBLICKEYBYTES,
     PQCLEAN_FALCON1024_CLEAN_CRYPTO_SECRETKEYBYTES,
     PQCLEAN_FALCON1024_CLEAN_CRYPTO_BYTES,
     PQCLEAN_FALCON1024_CLEAN_KEYGEN_SEED_BYTES},
    PQCLEAN_FALCON1024_CLEAN_crypto_sign_keypair,
    PQCLEAN_FALCON1024_CLEAN_crypto_sign_keypair_from_seed,
    NULL,
    PQCLEAN_FALCON1024_CLEAN_crypto_sign_signature,
    PQCLEAN_FALCON1024_CLEAN_crypto_sign_verify,
};

static const struct datapump_fast_signature_backend mldsa = {
    {MLDSA44_PUBLICKEYBYTES, MLDSA44_SECRETKEYBYTES, MLDSA44_BYTES, 0},
    crypto_sign_keypair, NULL, mldsa_keypair_matches, mldsa_sign, mldsa_verify,
};

static const struct datapump_fast_signature_backend* backend(enum datapump_fast_signature_id id)
{
    switch (id) {
    case DATAPUMP_FAST_SQISIGN_I: return &datapump_fast_sqisign_i;
    case DATAPUMP_FAST_SQISIGN_V: return &datapump_fast_sqisign_v;
    case DATAPUMP_FAST_FALCON_1024: return &falcon;
    case DATAPUMP_FAST_ML_DSA_44: return &mldsa;
    }
    return NULL;
}

static int valid_signature_length(enum datapump_fast_signature_id id, size_t length, size_t maximum)
{
    if (id == DATAPUMP_FAST_FALCON_1024) return length > 0 && length <= maximum;
    return length == maximum;
}

int datapump_fast_signature_random(uint8_t* output, size_t length)
{
    if (!length) return 0;
    return RAND_priv_bytes_ex(NULL, output, length, 256) == 1 ? 0 : -1;
}

int datapump_fast_sqisign_random(unsigned char* output, unsigned long long length)
{
    if (length > SIZE_MAX) return -1;
    return datapump_fast_signature_random(output, (size_t)length);
}

int datapump_fast_signature_get_sizes(enum datapump_fast_signature_id id,
                                     struct datapump_fast_signature_sizes* sizes)
{
    const struct datapump_fast_signature_backend* implementation = backend(id);
    if (!implementation || !sizes) return 0;
    *sizes = implementation->sizes;
    return 1;
}

int datapump_fast_signature_keypair(enum datapump_fast_signature_id id,
                                    uint8_t* public_key, uint8_t* private_key)
{
    const struct datapump_fast_signature_backend* implementation = backend(id);
    if (!implementation || !public_key || !private_key) return 0;
    if (implementation->keypair(public_key, private_key) == 0) return 1;
    OPENSSL_cleanse(private_key, implementation->sizes.private_key);
    return 0;
}

int datapump_fast_signature_keypair_matches(enum datapump_fast_signature_id id,
                                            const uint8_t* public_key, const uint8_t* private_key)
{
    const struct datapump_fast_signature_backend* implementation = backend(id);
    return implementation && implementation->keypair_matches && public_key && private_key &&
           implementation->keypair_matches(public_key, private_key) == 0;
}

int datapump_fast_signature_keypair_from_seed(enum datapump_fast_signature_id id,
                                              uint8_t* public_key, uint8_t* private_key,
                                              const uint8_t* seed)
{
    const struct datapump_fast_signature_backend* implementation = backend(id);
    if (!implementation || !implementation->keypair_from_seed || !public_key || !private_key || !seed)
        return 0;
    if (implementation->keypair_from_seed(public_key, private_key, seed) == 0) return 1;
    OPENSSL_cleanse(private_key, implementation->sizes.private_key);
    return 0;
}

int datapump_fast_signature_sign(enum datapump_fast_signature_id id, uint8_t* signature,
                                 size_t* signature_length, const uint8_t* message,
                                 size_t message_length, const uint8_t* private_key)
{
    const struct datapump_fast_signature_backend* implementation = backend(id);
    if (!implementation || !signature || !signature_length || !message || !private_key) return 0;
    const size_t maximum = implementation->sizes.signature;
    if (*signature_length < maximum) return 0;
    size_t written = 0;
    if (implementation->sign(signature, &written, message, message_length, private_key) == 0 &&
        valid_signature_length(id, written, maximum)) {
        *signature_length = written;
        return 1;
    }
    OPENSSL_cleanse(signature, maximum);
    *signature_length = 0;
    return 0;
}

int datapump_fast_signature_verify(enum datapump_fast_signature_id id, const uint8_t* signature,
                                   size_t length, const uint8_t* message, size_t message_length,
                                   const uint8_t* public_key)
{
    const struct datapump_fast_signature_backend* implementation = backend(id);
    if (!implementation || !signature || !message || !public_key ||
        !valid_signature_length(id, length, implementation->sizes.signature)) return 0;
    return implementation->verify(signature, length, message, message_length, public_key) == 0;
}
