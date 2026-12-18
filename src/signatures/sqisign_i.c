#include "sqisign_i.h"
#include <encoded_sizes.h>
#include <fp2.h>
#include <prng.h>
#include <sig.h>
#include <signature.h>
#include <verification.h>
#include <openssl/crypto.h>

_Static_assert(PUBLICKEY_BYTES == 83 && SECRETKEY_BYTES == 270 &&
               SIGNATURE_BYTES == 200 && PRNG_SEED_BYTES == 48, "Unexpected SQIsign level-I sizes");

static int expand(unsigned char *public_key, unsigned char *private_key, const unsigned char *seed)
{
    secret_key_t expanded;
    public_key_t verification = { 0 };
    secret_key_init(&expanded);
    const int generated = protocols_keygen(&verification, &expanded, seed);
    if (generated) {
        if (private_key) secret_key_to_bytes(private_key, &expanded, &verification);
        public_key_to_bytes(public_key, &verification);
    }
    OPENSSL_cleanse(&expanded, sizeof expanded);
    return generated ? 0 : -1;
}

int datapump_sqisign_i_derive(unsigned char *public_key, const unsigned char *seed)
{
    return expand(public_key, NULL, seed);
}

// The upstream order-check helper is available only in debug builds. Check
// the reconstructed public basis in release builds as well.
static int has_order(ec_point_t point, ec_curve_t curve, int order)
{
    if (ec_is_zero(&point)) return 0;
    ec_dbl_iter(&point, order - 1, &point, &curve);
    if (ec_is_zero(&point)) return 0;
    ec_dbl(&point, &point, &curve);
    return ec_is_zero(&point) != 0;
}

int datapump_sqisign_i_valid_public(const unsigned char *public_key)
{
    fp2_t coefficient;
    // A=0 is the public starting curve, whose identity isogeny is known.
    if (!fp2_decode(&coefficient, public_key) || fp2_is_zero(&coefficient) ||
        !ec_curve_verify_A(&coefficient)) return 0;
    public_key_t key = { 0 };
    ec_basis_t basis;
    public_key_from_bytes(&key, public_key);
    const int order = CHALLENGE_BITS + EC_EXTRA_TORSION;
    if (!ec_curve_to_basis_2f_from_hint(&basis, &key.curve, order, key.hint_pk) ||
        !has_order(basis.P, key.curve, order) || !has_order(basis.Q, key.curve, order) ||
        !has_order(basis.PmQ, key.curve, order)) return 0;
    // Several hints can reconstruct a basis. Use the deterministic keygen
    // hint so one curve has one accepted public-key representation.
    return ec_curve_to_basis_2f_to_hint(&basis, &key.curve, order, 0) == key.hint_pk;
}

int datapump_sqisign_i_sign(unsigned char *signature, const unsigned char *message,
                          size_t length, const unsigned char *seed)
{
    unsigned char public_key[PUBLICKEY_BYTES], private_key[SECRETKEY_BYTES];
    unsigned long long written = 0;
    int result = expand(public_key, private_key, seed);
    if (!result) {
        result = sqisign_sign_signature(signature, &written, message, length, private_key);
        if (written != SIGNATURE_BYTES) result = -1;
    }
    OPENSSL_cleanse(private_key, sizeof private_key);
    return result;
}

int datapump_sqisign_i_verify(const unsigned char *signature, const unsigned char *message,
                            size_t length, const unsigned char *public_key)
{
    // The upstream byte decoder returns canonicality separately. Reject
    // noncanonical field elements before the verification routines consume
    // either curve, so alternate encodings cannot acquire separate identities.
    fp2_t curve;
    if (!fp2_decode(&curve, public_key) || !fp2_decode(&curve, signature)) return -1;
    return sqisign_verify(signature, SIGNATURE_BYTES, message, length, public_key);
}
