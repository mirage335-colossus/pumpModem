# Fast Modem signature sources

The [Fast signature backends](../../cmake/FastSignatureBackends.cmake) compile
portable C sources offline. The [adapter](../../src/fast/signature_backend.c)
obtains randomness from OpenSSL's private random generator and propagates
entropy failures. The three source trees carry their original licenses.
Private keyfiles store independent 48-byte key-generation seeds for SQIsign
and Falcon. Imports regenerate the corresponding private and public keys
and check the public keys before retaining the generated signing keys in
memory. ML-DSA uses the upstream private-key validity and public-key
derivation check.

| Algorithm | Public key bytes | Private record bytes | Expanded private key bytes | Signature bytes |
| --- | ---: | ---: | ---: | ---: |
| SQIsign-I | 83 | 48 | 270 | 200 |
| SQIsign-V | 169 | 48 | 549 | 406 |
| Falcon-1024 | 1793 | 48 | 2305 | Up to 1462 |
| ML-DSA-44 | 1312 | 2560 | 2560 | 2420 |

## SQIsign

The portable reference implementation under [sqisign](../sqisign) implements
the [third-round specification](https://sqisign.org/spec/sqisign-20260901.pdf)
at upstream commit
[`6d017708db403bf83977fa70770fc4f7f9e9ff21`](https://github.com/SQISign/the-sqisign/tree/6d017708db403bf83977fa70770fc4f7f9e9ff21).
The GitHub commit archive has SHA-256
`5b421a94dfe42a39a80db9c479ce0be8505da82f5bff46f3509c382d351fc296`.
The upstream [license](../sqisign/LICENSE) and [notice](../sqisign/NOTICE)
accompany the sources.

The source selection follows the upstream liboqs integration manifests for
the shared reference code and the `p324_3` and `p664_17` parameters. Data Pump
calls the reference signing API directly, using the upstream reference SHAKE
implementation and the application entropy adapter. Standalone executables,
test harnesses, assembly, and the liboqs-specific adapters are excluded.
Level-specific namespaces allow both levels in the same binary.

Local adjustments supply native MSVC equivalents for word intrinsics and
variable-size stack arrays, and make two modular arithmetic function
counters thread-local. A local entry point supplies the saved key-generation
seed to the existing SHAKE streams. The signer uses fresh randomness. Upstream
claims constant-time behavior for the 64-bit limb path in its multiprecision
helpers. The 32-bit limb path supplies functional portability. See
[mp_ct.h](../sqisign/src/mp/ref/include/mp_ct.h).

## Falcon-1024

The [portable clean PQClean implementation](falcon1024) is from
[`liboqs 0.16.0`](https://github.com/open-quantum-safe/liboqs/tree/0.16.0/src/sig/falcon/pqclean_falcon-1024_clean).
Upstream liboqs [records](https://github.com/open-quantum-safe/liboqs/blob/0.16.0/docs/algorithms/sig/falcon.md)
PQClean revision `1eacfdafc15ddc5d5759d0b85b4cef26627df181`. The liboqs release
archive has SHA-256
`162d5b510518ee5f285f82fa1f16402a885176e818bf1b1a4c3c91c9a2f01eae`.
The retained [MIT license](falcon1024/LICENSE) includes the upstream patent
notice.

This is the variable-length signature API. A local RNG shim and three checked
RNG return values in `pqclean.c` connect it to the application entropy
adapter. A local key-generation entry point accepts the saved root seed for
private keyfiles, with signing randomness still supplied directly by the
entropy adapter. SHAKE comes from the portable SQIsign reference implementation.

## ML-DSA-44

The [portable mldsa-native component](ml-dsa) follows
[FIPS 204](https://csrc.nist.gov/pubs/fips/204/final). It uses the
[`9b0ee84f4cf399043eca59eca4e5f8531ca1d61b`](https://github.com/pq-code-package/mldsa-native/tree/9b0ee84f4cf399043eca59eca4e5f8531ca1d61b)
revision selected by liboqs 0.16.0. The GitHub commit archive has SHA-256
`71349c89af30e58370ea900e1c86b80cc3fa648a301f891ba5f96edb4e798a0b`.
The upstream [license](ml-dsa/LICENSE) offers Apache-2.0, ISC, or MIT.

The build selects parameter set 44 in the upstream portable C source and
uses the pure signing API with an empty context. The only integration
override supplies the application entropy adapter.
