#pragma once
#include "datapump/legacy/sqi.hpp"
#include <chrono>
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
inline constexpr std::string_view keys_disabled="Legacy signed public-key reception is disabled";

// A portable callsign slash is encoded as %2F in the short filename. Public
// aliases may prepend a safe prefix such as party- to the canonical short name.
std::string normalize_callsign(std::string_view);
std::string public_filename(std::string_view callsign,std::string_view date);
bool matches_filter(std::string_view filename,std::string_view glob);
// Long signed records can take minutes to send. The UTC field names the
// expected end of the on-air record. Only the local clock dates reception.
inline std::chrono::sys_seconds utc_now() {
    return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
}
bool fresh(std::chrono::sys_seconds completion,std::chrono::sys_seconds received) noexcept;
std::chrono::sys_seconds completion_utc(std::string_view canonical);

struct KeyInfo {
    std::string id,filename,callsign;
    bool has_private=false,trusted=false;
};
struct KeyOffer {
    std::string id,filename,callsign,signer_id,signer_filename;
    bool collision=false,protected_key=false;
private:
    friend class Keyring;
    // Only the pending operator review holds the signed bytes. A different
    // directory or keyring cannot approve an offer it never received.
    struct Session {};
    std::weak_ptr<Session> session_;
    std::shared_ptr<const std::string> wire_;
};
struct ReceiveResult {
    bool protocol=false,authenticated=false,key_imported=false;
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
    static std::shared_ptr<Keyring> discover(const std::filesystem::path& directory,
                                             std::shared_ptr<Keyring> session={});
    void reload();
    // Polling callers use a bounded metadata scan. Invalid or incomplete new
    // containers are ignored until a later change. Returns visible changes.
    bool rescan();
    std::filesystem::path directory() const;
    std::vector<KeyInfo> keys() const;
    // Empty unless exactly one eligible private key file is present.
    std::string inferred_callsign() const;
    KeyInfo generate(std::string_view callsign,std::string_view date={});
    // Enabling also publishes admitted, session-only public keys. An empty
    // ring or a pending review alone never creates the destination.
    // Returns the number published. Failed entries stay eligible for retry.
    std::size_t set_automatic_file_saving(bool enabled,const std::filesystem::path& destination={});
    // Handles accept either the fingerprint or an eligible short filename.
    std::string sign_text(std::string_view signer,std::string_view text,
                          std::chrono::sys_seconds completion=utc_now());
    std::string sign_public_key(std::string_view signer,std::string_view target,
                                std::chrono::sys_seconds completion=utc_now());
    // received_at must come from a local clock, never the wire.
    ReceiveResult receive(std::string_view line,bool receive_keys,
                          std::chrono::sys_seconds received_at=utc_now());
    // Called only after explicit operator approval. A protected private-key
    // identity cannot be overwritten even when allow_overwrite is true.
    KeyInfo approve(const KeyOffer&,bool allow_overwrite=false,bool trust_root=true);
    void trust(std::string_view handle);
    // Returns removed display names. All aliases and exclusively dependent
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
