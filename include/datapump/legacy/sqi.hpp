#pragma once
#include <array>
#include <string>
#include <string_view>

namespace datapump::legacy::sqi {
// SQIsign 3.0 level I. Private files store the generation seed, never an
// expanded secret key. Callers must erase seeds when no longer needed.
using Public = std::array<unsigned char,83>;
using Seed = std::array<unsigned char,48>;
using Signature = std::array<unsigned char,200>;
Seed generate();
Public derive(const Seed&);
// Structural validation of a public key. Trust still requires an authenticated
// endorsement or an explicit local acceptance.
bool valid_public(const Public&);
Signature sign(const Seed&,std::string_view);
bool verify(const Public&,std::string_view,const Signature&);
void erase(Seed&) noexcept;
std::string fingerprint(const Public&);
}
