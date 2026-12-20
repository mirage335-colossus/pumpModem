# Vendored dependencies

These sources are checked into the repository; CMake does not download them.
The linked notes record upstream locations, pinned versions/commits, licenses, and
upgrade considerations.

| Dependency | Vendored version | Full upstream commit | Source and maintenance notes |
| --- | --- | --- | --- |
| FLTK | 1.4.5 (`release-1.4.5`) | [a9b1113516ffd15fc7602a6d425a317df30f4720](https://github.com/fltk/fltk/commit/a9b1113516ffd15fc7602a6d425a317df30f4720) | [FLTK-SOURCE.md](FLTK-SOURCE.md), including FLTK's bundled libraries |
| Vallado SGP4 (satellite tracking) | C++ snapshot | [4bb90f41f4fcecd30cbacd0a3632164395ed52bb](https://github.com/CelesTrak/fundamentals-of-astrodynamics/commit/4bb90f41f4fcecd30cbacd0a3632164395ed52bb) | [sgp4/README.md](sgp4/README.md) and [upstream notice](sgp4/NOTICE), original unrestricted C++ terms |
| Nayuki QR Code generator (C++) | 1.8.0 (`v1.8.0`) | [720f62bddb7226106071d4728c292cb1df519ceb](https://github.com/nayuki/QR-Code-generator/commit/720f62bddb7226106071d4728c292cb1df519ceb) | [qrcodegen/README.datapump.md](qrcodegen/README.datapump.md) |
| XZ / liblzma | 5.8.4 (`v5.8.4`) | [d3e650e63c110e830fd5391e7f8b45df0b91d3da](https://github.com/tukaani-project/xz/commit/d3e650e63c110e830fd5391e7f8b45df0b91d3da) | [xz/README.datapump.md](xz/README.datapump.md) |
| VkFFT (optional Vulkan receiver) | 1.3.4 (`v1.3.4`) | [066a17c17068c0f11c9298d848c2976c71fad1c1](https://github.com/DTolm/VkFFT/commit/066a17c17068c0f11c9298d848c2976c71fad1c1) | [vkfft/README.datapump.md](vkfft/README.datapump.md), unmodified headers and MIT license |
| LDPC matrices | DVB-S2/S2X and IEEE 802.11 tables | `32357d8ad55a6a302c34e093759f0454e45cca56` (xdsopl); `05ee7f4af36ed5dacf52861315af68b8a17e71e0` (tavildar) | [ldpc/README.md](ldpc/README.md), including both retained licenses and independent vectors |
| Botan Serpent scalar implementation | 3.8.1 | [c06967092edd9baa2b42f89135380912113ae209](https://github.com/randombit/botan/commit/c06967092edd9baa2b42f89135380912113ae209) | Adapted scalar paths in [src/serpent.cpp](../src/serpent.cpp); [BSD-2-Clause license](botan/LICENSE). The source records upstream files, attribution, and local adaptation. |
| SQIsign (Fast signatures) | 3.0, levels I and V | [6d017708db403bf83977fa70770fc4f7f9e9ff21](https://github.com/SQISign/the-sqisign/commit/6d017708db403bf83977fa70770fc4f7f9e9ff21) | [Fast signature sources](fast-signatures/README.datapump.md) |
| SQIsign (Legacy signatures) | 3.0, level I | Same commit as Fast signatures | Shared level-I primitive with separate Legacy keyfiles and protocol |
| ft8_lib (Legacy FT8/FT4) | Pinned snapshot | [9fec6ca39886edbf96f4f5e71edc76da5074e871](https://github.com/kgoba/ft8_lib/commit/9fec6ca39886edbf96f4f5e71edc76da5074e871) | [ft8_lib source and local changes](ft8_lib/README.datapump.md), MIT license and bundled KISS FFT BSD-3-Clause notices |
| Falcon-1024 (Fast signatures) | PQClean portable implementation from liboqs 0.16.0 | [1eacfdafc15ddc5d5759d0b85b4cef26627df181](https://github.com/PQClean/PQClean/commit/1eacfdafc15ddc5d5759d0b85b4cef26627df181) | [Fast signature sources](fast-signatures/README.datapump.md) |
| mldsa-native (Fast signatures) | ML-DSA-44 portable implementation used by liboqs 0.16.0 | [9b0ee84f4cf399043eca59eca4e5f8531ca1d61b](https://github.com/pq-code-package/mldsa-native/commit/9b0ee84f4cf399043eca59eca4e5f8531ca1d61b) | [Fast signature sources](fast-signatures/README.datapump.md) |
| Rev (optional GUI) | `clean` snapshot | [d73faa7759b5cfd30d592057790ab458568b569b](https://github.com/ryanpmcguire/Rev/commit/d73faa7759b5cfd30d592057790ab458568b569b) | [rev/README.datapump.md](rev/README.datapump.md), including local fixes and unresolved upstream distribution terms |

Hashes identify commits, not annotated tag objects. When upgrading, resolve
the tag with `git rev-parse '<tag>^{commit}'` in the upstream checkout, compare
the copied files against that commit, and record paths, omissions, and patches.
Update the relevant note and checksums, preserve license notices, and run the
integration checks described there.

OpenSSL and platform libraries are supplied by native development packages or
the opt-in [source SDK](build-support/README.md#source-sdk-for-the-bookworm-abi-baseline).
The latter pins a Buildroot recipe, glibc 2.36 source snapshot and all target
dependencies, with complete source and compiled SDK archives kept in release
storage rather than Git. See [build requirements](../README.md#build-and-run)
and [portable packaging](../docs/offline-installation.md).

An optional [native dependency supplement](build-support/README.md#native-debian-13-dependency-supplement) retains pinned
Debian archive metadata and supports verified offline preparation into an ignored
persistent cache. It is separate from these vendored application sources and is
never downloaded by the build. See [build profiles](../docs/building.md) for
system dependencies, compiler caching and reproducible output directories.
