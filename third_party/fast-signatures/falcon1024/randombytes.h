#pragma once

#include <stddef.h>
#include <stdint.h>

// Adapter to Fast's checked OpenSSL private random generator.
int datapump_fast_signature_random(uint8_t* output, size_t length);
#define randombytes datapump_fast_signature_random
