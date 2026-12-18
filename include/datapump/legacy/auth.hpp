#pragma once
#include "datapump/legacy/sqi.hpp"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::legacy::auth {
inline constexpr std::string_view scheme="SQIsign-I--v3.0_2026";
inline constexpr std::size_t signed_text_limit=8192;
inline constexpr std::size_t wire_limit=18000;

// A portable callsign slash is encoded as %2F in the short filename. Public
// aliases may prepend a safe prefix such as party- to the canonical short name.
std::string normalize_callsign(std::string_view);
std::string public_filename(std::string_view callsign,std::string_view date);
bool matches_filter(std::string_view filename,std::string_view glob);

struct KeyInfo {
    std::string id,filename,callsign;
    bool has_private=false,trusted=false;
};
struct KeyOffer {
    // The entire signed offer is retained so approval rechecks its signature.
    std::string wire,id,filename,callsign,signer_id,signer_filename;
    bool collision=false,protected_key=false;
};
struct ReceiveResult {
    bool protocol=false,authenticated=false,duplicate=false,key_imported=false;
    // Text always requires the common received-content presentation filter.
    // A well-formed T record can provide unauthenticated text when its signer
    // is unavailable or verification fails. Those results carry no key ID.
    std::string text,key_id,key_filename,notice;
    std::optional<KeyOffer> offer;
};

class Keyring {
public:
    Keyring();
    explicit Keyring(const std::filesystem::path& directory);
    ~Keyring();
    Keyring(const Keyring&)=delete;
    Keyring& operator=(const Keyring&)=delete;
    void open(const std::filesystem::path& directory);
    // Probe an existing store without creating anything in an intermediate
    // path. Require a complete Legacy key before attaching to the directory.
    static std::shared_ptr<Keyring> discover(const std::filesystem::path& directory);
    void reload();
    // Polling callers use a bounded metadata scan. Invalid or incomplete new
    // containers are ignored until a later change. Returns visible changes.
    bool rescan();
    std::filesystem::path directory() const;
    std::vector<KeyInfo> keys() const;
    // Empty unless exactly one eligible private key file is present.
    std::string inferred_callsign() const;
    KeyInfo generate(std::string_view callsign,std::string_view date={});
    // Handles accept either the fingerprint or an eligible short filename.
    std::string sign_text(std::string_view signer,std::string_view text);
    std::string sign_public_key(std::string_view signer,std::string_view target);
    ReceiveResult receive(std::string_view line,bool receive_keys);
    // Called only after explicit operator approval. A protected private-key
    // identity cannot be overwritten even when allow_overwrite is true.
    KeyInfo approve(const KeyOffer&,bool allow_overwrite=false,bool trust_root=true);
    void trust(std::string_view handle);
    // Returns moved short filenames. All aliases and exclusively dependent
    // accepted keys move together. Private-key identities are always retained.
    std::vector<std::string> quarantine(std::string_view handle);
    // One reachability pass over the exact operator-confirmed fingerprints.
    std::vector<std::string> quarantine_selected(const std::vector<std::string>& fingerprints);
    std::vector<std::string> quarantine_matching(std::string_view glob,bool negate=false);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
