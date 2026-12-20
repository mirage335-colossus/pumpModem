#pragma once
#include "theme.hpp"
#include "ui_document.hpp"
#include <optional>

namespace datapump::gui::theme {
// Resolve semantic presentation once, above native RGB conversion. Records,
// bitmap captions and document labels use the same foreground roles.
inline constexpr Rgb text_rgb(ui::TextTone tone, bool use_color, bool enabled=true) {
    if(!enabled)return widget_rgb(WidgetRole::disabled_text,use_color);
    switch(tone) {
    case ui::TextTone::muted:return text_rgb(use_color,muted);
    case ui::TextTone::data:return data_rgb(use_color);
    case ui::TextTone::inverse:return grayscale(background);
    case ui::TextTone::negative:return use_color?negative_tint:text_rgb(false);
    case ui::TextTone::caution:return use_color?caution_tint:text_rgb(false);
    case ui::TextTone::positive:return use_color?positive_tint:text_rgb(false);
    case ui::TextTone::alert:return use_color?alert_tint:text_rgb(false);
    case ui::TextTone::discouraged:return discouraged_rgb(use_color);
    case ui::TextTone::normal:return text_rgb(use_color);
    }
    return text_rgb(use_color);
}
// Normal choice text keeps the native data role; explicit semantic tones remain
// shared with document/record presentation. Disabled state takes precedence.
inline constexpr Rgb choice_text_rgb(ui::TextTone tone, bool use_color, bool enabled=true) {
    if(!enabled)return widget_rgb(WidgetRole::disabled_text,use_color);
    if(tone==ui::TextTone::normal)return widget_rgb(WidgetRole::data,use_color);
    return text_rgb(tone,use_color);
}
inline constexpr Rgb text_rgb(ui::DocumentTone tone, bool use_color, bool enabled=true) {
    if(!enabled)return widget_rgb(WidgetRole::disabled_text,use_color);
    switch(tone) {
    case ui::DocumentTone::muted:return text_rgb(ui::TextTone::muted,use_color);
    case ui::DocumentTone::accent:return text_rgb(ui::TextTone::data,use_color);
    case ui::DocumentTone::text:return text_rgb(ui::TextTone::normal,use_color);
    case ui::DocumentTone::comparison:return comparison_rgb(use_color);
    case ui::DocumentTone::positive:return use_color?positive_tint:text_rgb(false);
    case ui::DocumentTone::caution:return use_color?caution_tint:text_rgb(false);
    case ui::DocumentTone::negative:return use_color?negative_tint:text_rgb(false);
    }
    return text_rgb(use_color);
}
inline constexpr std::optional<Rgb> document_fill_rgb(ui::DocumentFill fill, bool action = false, bool enabled=true) {
    if(action&&!enabled)return widget_rgb(WidgetRole::disabled_background);
    switch(fill) {
    case ui::DocumentFill::none:return action?std::optional{grayscale(surface)}:std::nullopt;
    case ui::DocumentFill::surface:return grayscale(surface);
    case ui::DocumentFill::alternate:return grayscale(background);
    case ui::DocumentFill::parity:return grayscale(grid);
    }
    return std::nullopt;
}
}
