#pragma once

#include "signature_backend.h"

// The upstream implementations use zero for success.
struct datapump_fast_signature_backend {
    struct datapump_fast_signature_sizes sizes;
    int (*keypair)(uint8_t*, uint8_t*);
    int (*keypair_from_seed)(uint8_t*, uint8_t*, const uint8_t*);
    int (*keypair_matches)(const uint8_t*, const uint8_t*);
    int (*sign)(uint8_t*, size_t*, const uint8_t*, size_t, const uint8_t*);
    int (*verify)(const uint8_t*, size_t, const uint8_t*, size_t, const uint8_t*);
};

extern const struct datapump_fast_signature_backend datapump_fast_sqisign_i;
extern const struct datapump_fast_signature_backend datapump_fast_sqisign_v;

int datapump_fast_signature_random(uint8_t* output, size_t length);
int datapump_fast_sqisign_random(unsigned char* output, unsigned long long length);
