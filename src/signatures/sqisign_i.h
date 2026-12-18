#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
// Internal level-I primitive. Buffers have the fixed SQIsign 3.0 sizes.
int datapump_sqisign_i_derive(unsigned char *public_key, const unsigned char *seed);
int datapump_sqisign_i_valid_public(const unsigned char *public_key);
int datapump_sqisign_i_sign(unsigned char *signature, const unsigned char *message,
                          size_t length, const unsigned char *seed);
int datapump_sqisign_i_verify(const unsigned char *signature, const unsigned char *message,
                            size_t length, const unsigned char *public_key);
#ifdef __cplusplus
}
#endif
