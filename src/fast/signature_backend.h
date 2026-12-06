#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum datapump_fast_signature_id {
    DATAPUMP_FAST_SQISIGN_I = 1,
    DATAPUMP_FAST_SQISIGN_V = 2,
    DATAPUMP_FAST_FALCON_1024 = 3,
    DATAPUMP_FAST_ML_DSA_44 = 4
};

struct datapump_fast_signature_sizes {
    size_t public_key;
    size_t private_key;
    size_t signature;
    size_t private_key_seed;
};

// All functions return 1 on success and 0 on failure. Array capacity and
// fixed key widths are given by get_sizes. Only Falcon has variable size.
int datapump_fast_signature_get_sizes(enum datapump_fast_signature_id,
    struct datapump_fast_signature_sizes*);
int datapump_fast_signature_keypair(enum datapump_fast_signature_id,
    uint8_t* public_key, uint8_t* private_key);
// SQIsign and Falcon keyfiles store a seed. Expand it before comparing the
// public key and use the regenerated private key for signing.
int datapump_fast_signature_keypair_from_seed(enum datapump_fast_signature_id,
    uint8_t* public_key, uint8_t* private_key, const uint8_t* seed);
// Validates the imported expanded key pairs used by ML-DSA.
int datapump_fast_signature_keypair_matches(enum datapump_fast_signature_id,
    const uint8_t* public_key, const uint8_t* private_key);
int datapump_fast_signature_sign(enum datapump_fast_signature_id, uint8_t* signature,
    size_t* signature_length, const uint8_t* message, size_t message_length,
    const uint8_t* private_key);
int datapump_fast_signature_verify(enum datapump_fast_signature_id, const uint8_t* signature,
    size_t signature_length, const uint8_t* message, size_t message_length,
    const uint8_t* public_key);

#ifdef __cplusplus
}
#endif
