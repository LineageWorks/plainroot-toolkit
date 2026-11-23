#include "demo_range_media.hpp"

#include "demo_text.hpp"
#include "i18n.hpp"

#include <array>
#include <string_view>

namespace showcase {
namespace {

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  if (error != nullptr)
    *error = _("unable to build the Range and Media showcase");
  return false;
}

plainroot_ui_widget* label(plainroot_ui_context* context, const char* text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

bool append_range_card(plainroot_ui_context* context,
                       plainroot_ui_widget* grid, const char* title_text,
                       const char* description_text,
                       plainroot_ui_widget* control, std::string* error) {
  auto* card = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_OUTLINED, 1.0F);
  auto* title = label(context, title_text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* description = ::showcase::detail::make_paragraph(
      context, description_text, PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  return card != nullptr && title != nullptr && description != nullptr &&
         control != nullptr &&
         plainroot_ui_label_set_typography_v1(
             title, PLAINROOT_UI_LABEL_TITLE_MEDIUM) ==
             PLAINROOT_UI_RESULT_OK &&
         add_child(grid, card, error) && add_child(card, title, error) &&
         add_child(card, description, error) && add_child(card, control, error);
}

void set_track_text(plainroot_ui_widget* widget, const char* text) {
  if (widget != nullptr && text != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        widget, text, static_cast<uint32_t>(std::string_view(text).size()));
}

bool append_carousel(plainroot_ui_context* context, plainroot_ui_widget* parent,
                     std::string* error) {
  const std::string_view previous = _("Previous");
  const std::string_view next = _("Next");
  const std::string_view name = _("Carousel");
  const plainroot_ui_carousel_options_v1 options{sizeof(options),
      previous.data(), static_cast<uint32_t>(previous.size()),
      next.data(), static_cast<uint32_t>(next.size()),
      name.data(), static_cast<uint32_t>(name.size())};
  auto* carousel = plainroot_ui_carousel_create_v1(context, &options, 0);
  if (!add_child(parent, label(context, name.data(), PLAINROOT_UI_COLOR_ON_SURFACE_V3), error) ||
      !add_child(parent, carousel, error))
    return false;
  for (const auto* track : {_("Night ambience"), _("Morning light"), _("Quiet orbit")}) {
    auto* slide = plainroot_ui_card_create_v1(context, PLAINROOT_UI_CARD_FILLED, 0);
    auto* title = label(context, track, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
    if (!add_child(slide, title, error) ||
        plainroot_ui_widget_set_minimum_size_v1(slide, 0, 112) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_carousel_add_slide_v1(carousel, slide) != PLAINROOT_UI_RESULT_OK)
      return false;
  }
  return true;
}

}  // namespace

bool RangeMediaShowcase::append(plainroot_ui_context* context,
                                plainroot_ui_widget* range_parent,
                                plainroot_ui_widget* media_parent,
                                std::string* error) {
  if (context == nullptr || range_parent == nullptr || media_parent == nullptr) {
    if (error != nullptr)
      *error = _("unable to build the Range and Media showcase");
    return false;
  }

  auto* range_heading =
      label(context, _("Range controls"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* range_intro = ::showcase::detail::make_paragraph(
      context, _("Adjust these controls with a pointer or keyboard."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* range_examples = plainroot_ui_adaptive_grid_create_v1(
      context, 248.0F, 3, 16.0F, 16.0F, 0.0F);

  auto* continuous_slider = plainroot_ui_slider_create_v1(
      context, _("Output level"),
      static_cast<uint32_t>(std::string_view(_("Output level")).size()),
      0.0, 100.0, 0.0, 65.0, 0.0F, nullptr, nullptr);
  auto* stepped_slider = plainroot_ui_slider_create_v1(
      context, _("Zoom"),
      static_cast<uint32_t>(std::string_view(_("Zoom")).size()),
      50.0, 200.0, 25.0, 100.0, 0.0F, nullptr, nullptr);
  auto* number_stepper = plainroot_ui_number_stepper_create_v1(
      context, _("Scale"),
      static_cast<uint32_t>(std::string_view(_("Scale")).size()),
      0.5, 3.0, 0.1, 1.0, 0.0F, nullptr, nullptr);

  auto* media_heading =
      label(context, _("Media controls"), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* media_intro = ::showcase::detail::make_paragraph(
      context,
      _("This player is an interactive demo. It does not play audio."),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  auto* player = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_FILLED, 0.0F);
  auto* player_layout = plainroot_ui_adaptive_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, PLAINROOT_UI_AXIS_HORIZONTAL,
      560.0F, 20.0F, 0.0F);
  artwork_ = plainroot_ui_image_create_v1(
      context, 0, 96, 64, 152.0F, 152.0F, PLAINROOT_UI_IMAGE_FIT_COVER,
      _("Sample track artwork"),
      static_cast<uint32_t>(std::string_view(_("Sample track artwork")).size()),
      0.0F);

  auto* player_details = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 1.0F);
  track_title_ = label(context, _("Night ambience"),
                       PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* artist = label(context, _("PlainrootDE Toolkit Showcase"),
                       PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  position_slider_ = plainroot_ui_slider_create_v1(
      context, _("Track position"),
      static_cast<uint32_t>(std::string_view(_("Track position")).size()),
      0.0, 100.0, 1.0, 32.0, 0.0F, nullptr, nullptr);
  auto* controls = plainroot_ui_wrap_create_v1(context, 8.0F, 8.0F, 0.0F);
  auto* previous_button = plainroot_ui_button_create_v1(
      context, _("Previous"),
      static_cast<uint32_t>(std::string_view(_("Previous")).size()), 0.0F,
      previous_activated, this);
  play_pause_button_ = plainroot_ui_button_create_v1(
      context, _("Play"),
      static_cast<uint32_t>(std::string_view(_("Play")).size()), 0.0F,
      play_pause_activated, this);
  auto* next_button = plainroot_ui_button_create_v1(
      context, _("Next"),
      static_cast<uint32_t>(std::string_view(_("Next")).size()), 0.0F,
      next_activated, this);
  auto* volume_slider = plainroot_ui_slider_create_v1(
      context, _("Volume"),
      static_cast<uint32_t>(std::string_view(_("Volume")).size()),
      0.0, 100.0, 1.0, 45.0, 0.0F, nullptr, nullptr);
  playback_status_ = label(context, _("Playback paused"),
                            PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);

  const bool widgets_created =
      range_heading != nullptr && range_intro != nullptr &&
      range_examples != nullptr && continuous_slider != nullptr &&
      stepped_slider != nullptr && number_stepper != nullptr &&
      media_heading != nullptr && media_intro != nullptr && player != nullptr &&
      player_layout != nullptr && artwork_ != nullptr &&
      player_details != nullptr && track_title_ != nullptr && artist != nullptr &&
      position_slider_ != nullptr && controls != nullptr &&
      previous_button != nullptr && play_pause_button_ != nullptr &&
      next_button != nullptr && volume_slider != nullptr &&
      playback_status_ != nullptr;
  if (!widgets_created ||
      plainroot_ui_label_set_typography_v1(
          range_heading, PLAINROOT_UI_LABEL_HEADLINE_SMALL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(
          media_heading, PLAINROOT_UI_LABEL_HEADLINE_SMALL) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_label_set_typography_v1(
          track_title_, PLAINROOT_UI_LABEL_TITLE_LARGE) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(
          play_pause_button_, PLAINROOT_UI_BUTTON_STYLE_FILLED) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(
          previous_button, PLAINROOT_UI_BUTTON_STYLE_TEXT) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_button_set_style_v1(
          next_button, PLAINROOT_UI_BUTTON_STYLE_TEXT) !=
          PLAINROOT_UI_RESULT_OK ||
      !add_child(range_parent, range_heading, error) ||
      !add_child(range_parent, range_intro, error) ||
      !add_child(range_parent, range_examples, error) ||
      !append_range_card(context, range_examples, _("Continuous slider"),
                         _("Values move freely between the limits."),
                         continuous_slider, error) ||
      !append_range_card(context, range_examples, _("Stepped slider"),
                         _("Values snap to fixed increments."),
                         stepped_slider, error) ||
      !append_range_card(context, range_examples, _("Number stepper"),
                         _("Change the value with arrow keys or the buttons."),
                         number_stepper, error) ||
      !add_child(media_parent, media_heading, error) ||
      !add_child(media_parent, media_intro, error) ||
      !add_child(media_parent, player, error) ||
      !add_child(player, player_layout, error) ||
      !add_child(player_layout, artwork_, error) ||
      !add_child(player_layout, player_details, error) ||
      !add_child(player_details, track_title_, error) ||
      !add_child(player_details, artist, error) ||
      !add_child(player_details, position_slider_, error) ||
      !add_child(player_details, controls, error) ||
      !add_child(controls, previous_button, error) ||
      !add_child(controls, play_pause_button_, error) ||
      !add_child(controls, next_button, error) ||
      !add_child(player_details, volume_slider, error) ||
      !add_child(player_details, playback_status_, error) ||
      !append_carousel(context, media_parent, error)) {
    if (error != nullptr && error->empty())
      *error = _("unable to build the Range and Media showcase");
    return false;
  }
  return true;
}

plainroot_ui_result_v1 RangeMediaShowcase::set_artwork_resource(
    plainroot_render_image_id image_id) {
  return artwork_ == nullptr
             ? PLAINROOT_UI_RESULT_OK
             : plainroot_ui_image_set_resource_v1(artwork_, image_id, 96, 64);
}

void RangeMediaShowcase::play_pause_activated(void* user_data,
                                               plainroot_ui_widget*) {
  auto* self = static_cast<RangeMediaShowcase*>(user_data);
  if (self != nullptr)
    self->set_playing(!self->playing_);
}

void RangeMediaShowcase::previous_activated(void* user_data,
                                            plainroot_ui_widget*) {
  auto* self = static_cast<RangeMediaShowcase*>(user_data);
  if (self != nullptr)
    self->select_track(-1);
}

void RangeMediaShowcase::next_activated(void* user_data,
                                         plainroot_ui_widget*) {
  auto* self = static_cast<RangeMediaShowcase*>(user_data);
  if (self != nullptr)
    self->select_track(1);
}

void RangeMediaShowcase::set_playing(bool playing) {
  playing_ = playing;
  set_track_text(playback_status_,
                 playing_ ? _("Playing demo") : _("Playback paused"));
  set_track_text(play_pause_button_, playing_ ? _("Pause") : _("Play"));
}

void RangeMediaShowcase::select_track(int direction) {
  const std::array<const char*, 3> tracks{
      _("Night ambience"), _("Morning light"), _("Quiet orbit")};
  if (direction < 0)
    track_index_ = (track_index_ + 2U) % 3U;
  else
    track_index_ = (track_index_ + 1U) % 3U;
  set_track_text(track_title_, tracks[track_index_]);
  if (position_slider_ != nullptr)
    (void)plainroot_ui_slider_set_value_v1(position_slider_, 0.0);
}

}  // namespace showcase
