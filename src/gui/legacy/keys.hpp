#pragma once
#include "../ui_contract.hpp"
#include "datapump/legacy/auth.hpp"
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::gui::legacy_ui {
// All methods are called by the UI owner. Filesystem and generation work runs
// on one bounded task and publishes a complete result through poll().
class Keys {
public:
    using Fields=std::array<ui::FieldState,static_cast<std::size_t>(ui::Field::count)>;
    explicit Keys(Fields&);
    ~Keys();
    Keys(const Keys&)=delete;
    Keys& operator=(const Keys&)=delete;
    bool edit(ui::Field,std::string);
    bool select(ui::Field,std::string);
    bool toggle(ui::Field,bool);
    bool enabled(ui::Command) const;
    bool activate(ui::Command);
    std::string label(ui::Command) const;
    void refresh(bool allow_mutation,bool can_sign);
    void set_available(bool);
    void set_automatic_file_saving(bool);
    void set_verifying(bool);
    bool poll(bool watch_directory=true);
    bool busy() const;
    void close();
    bool ready_to_close() const;
    void hover(std::string_view key_id);
    void hover_sos();
    void clear_hover();
    bool trusted(std::string_view key_id) const;
    std::string trusted_filename(std::string_view key_id) const;
    bool update_inventory(std::vector<legacy::auth::KeyInfo>);
    void received(const legacy::auth::ReceiveResult&);
    std::string signer() const;
    std::vector<std::string> targets() const;
    // Only cached public metadata is read to estimate a key transmission.
    std::vector<std::string_view> announcement_names(bool selected) const;
    std::shared_ptr<legacy::auth::Keyring> ring() const;
    std::vector<ui::ServiceRequest> take_services();
    void complete_service(ui::ServiceResult);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
