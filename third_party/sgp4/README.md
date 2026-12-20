# Vallado SGP4

The C++ implementation and header come from
[CelesTrak fundamentals of astrodynamics](https://github.com/CelesTrak/fundamentals-of-astrodynamics/tree/4bb90f41f4fcecd30cbacd0a3632164395ed52bb/software/cpp/SGP4/SGP4)
at commit `4bb90f41f4fcecd30cbacd0a3632164395ed52bb`. Only line endings
were normalized to LF. The upstream [NOTICE](NOTICE) states that the C++
SGP4 subtree retains the original unrestricted terms. Other upstream
languages have different licensing and are not included.

The wrapper uses WGS-72 gravity and improved mode. It parses and validates
TLEs independently before calling `sgp4init`. See the satellite orbit
contract and reference checks in the application wrapper and tests.
