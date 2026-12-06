#include "signature_backend_detail.h"

#include <encoded_sizes.h>
#include <prng.h>
#include <sig.h>
#include <signature.h>

#include <openssl/crypto.h>

static int keypair_from_seed(uint8_t* public_key, uint8_t* private_key, const uint8_t* seed)
{
    secret_key_t expanded;
    public_key_t verification = { 0 };
    secret_key_init(&expanded);
    const int generated = protocols_keygen(&verification, &expanded, seed);
    if (generated) {
        secret_key_to_bytes(private_key, &expanded, &verification);
        public_key_to_bytes(public_key, &verification);
    }
    OPENSSL_cleanse(&expanded, sizeof expanded);
    return generated ? 0 : -1;
}

static int sign_message(uint8_t* signature, size_t* length, const uint8_t* message,
                        size_t message_length, const uint8_t* private_key)
{
    unsigned long long written = 0;
    const int status = sqisign_sign_signature(signature, &written, message, message_length, private_key);
    *length = (size_t)written;
    return status;
}

static int verify_message(const uint8_t* signature, size_t length, const uint8_t* message,
                          size_t message_length, const uint8_t* public_key)
{
    return sqisign_verify(signature, length, message, message_length, public_key);
}

const struct datapump_fast_signature_backend DATAPUMP_SQISIGN_BACKEND = {
    {PUBLICKEY_BYTES, SECRETKEY_BYTES, SIGNATURE_BYTES, PRNG_SEED_BYTES},
    sqisign_keypair, keypair_from_seed, NULL, sign_message, verify_message,
};
