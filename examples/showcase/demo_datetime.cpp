#include "demo_datetime.hpp"
#include "i18n.hpp"

#include <plainroot/core/datetime.hpp>
#include <plainroot/ui/content.h>

#include <array>
#include <string_view>

namespace showcase {
namespace {

void set_error(std::string* error) {
  if (error != nullptr) *error = _("unable to build the date and time showcase");
}

bool add_child(plainroot_ui_widget* parent, plainroot_ui_widget* child,
               std::string* error) {
  if (parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK)
    return true;
  set_error(error);
  return false;
}

plainroot_ui_widget* label(plainroot_ui_context* context, const char* text,
                           uint32_t color_role) {
  return plainroot_ui_label_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      color_role, 0.0F);
}

plainroot_ui_widget* paragraph(plainroot_ui_context* context,
                               const char* text) {
  auto* widget = plainroot_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  if (widget == nullptr ||
      plainroot_ui_rich_text_append_v1(
          widget, text, static_cast<uint32_t>(std::string_view(text).size()),
          PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0, nullptr, 0, nullptr,
          nullptr) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

plainroot_ui_widget* button(plainroot_ui_context* context, const char* text,
                            uint32_t style,
                            plainroot_ui_button_activated_fn activated,
                            void* user_data) {
  auto* widget = plainroot_ui_button_create_v1(
      context, text, static_cast<uint32_t>(std::string_view(text).size()),
      0.0F, activated, user_data);
  if (widget == nullptr ||
      plainroot_ui_button_set_style_v1(widget, style) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

bool append_card(plainroot_ui_context* context, plainroot_ui_widget* parent,
                 const char* title_text, const char* detail_text,
                 plainroot_ui_widget* summary, const char* button_text,
                 plainroot_ui_button_activated_fn activated, void* user_data,
                 std::string* error) {
  auto* card = plainroot_ui_card_create_v1(
      context, PLAINROOT_UI_CARD_ELEVATED, 0.0F);
  auto* title = label(context, title_text, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* detail = paragraph(context, detail_text);
  auto* launch = button(context, button_text,
                        PLAINROOT_UI_BUTTON_STYLE_OUTLINED,
                        activated, user_data);
  return card != nullptr && title != nullptr && detail != nullptr &&
         summary != nullptr && launch != nullptr &&
         add_child(parent, card, error) && add_child(card, title, error) &&
         add_child(card, detail, error) && add_child(card, summary, error) &&
         add_child(card, launch, error);
}

bool append_action_row(plainroot_ui_context* context, plainroot_ui_widget* root,
                       plainroot_ui_button_activated_fn cancel_action,
                       plainroot_ui_button_activated_fn done_action,
                       void* user_data) {
  auto* alignment = plainroot_ui_alignment_create_v1(
      context, PLAINROOT_UI_ALIGN_END,
      PLAINROOT_UI_ALIGN_CENTER, 0.0F);
  auto* actions = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F, 0.0F);
  auto* cancel = button(context, _("Cancel"), PLAINROOT_UI_BUTTON_STYLE_TEXT,
                        cancel_action, user_data);
  auto* done = button(context, _("Done"), PLAINROOT_UI_BUTTON_STYLE_FILLED,
                      done_action, user_data);
  if (alignment == nullptr || actions == nullptr || cancel == nullptr ||
      done == nullptr ||
      plainroot_ui_widget_add_child_v1(actions, cancel) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(actions, done) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(alignment, actions) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(root, alignment) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  return true;
}

uint32_t first_day_for_language(const std::string& language_tag) {
  if (language_tag.starts_with("ar")) return 6;  // Saturday.
  if (language_tag.starts_with("he")) return 0;  // Sunday.
  if (language_tag.starts_with("en")) return 0;  // Sunday.
  return 1;                                       // Monday.
}

void local_date_time(plainroot_core_civil_date_v1* date,
                     plainroot_core_time_of_day_v1* time) {
  date->struct_size = sizeof(*date);
  date->year = 2026;
  date->month = 1;
  date->day = 1;
  time->struct_size = sizeof(*time);
  time->hour = 12;
  time->minute = 0;
  time->second = 0;
  time->nanoseconds = 0;
  plainroot::core::datetime::Instant instant;
  plainroot::core::datetime::TimeZone zone;
  plainroot::core::datetime::ZonedDateTime local;
  if (plainroot::core::datetime::now(instant) !=
          PLAINROOT_CORE_DATETIME_OK ||
      plainroot::core::datetime::TimeZone::local(zone) !=
          PLAINROOT_CORE_DATETIME_OK ||
      zone.to_local(instant, local) != PLAINROOT_CORE_DATETIME_OK)
    return;
  date->year = local.local.date.year;
  date->month = local.local.date.month;
  date->day = local.local.date.day;
  time->hour = local.local.time.hour;
  time->minute = local.local.time.minute;
}

std::string date_value(const plainroot_core_civil_date_v1& date) {
  return i18n::format_number(date.year, 4) + "-" +
      i18n::format_number(date.month, 2) + "-" +
      i18n::format_number(date.day, 2);
}

std::string time_value(const plainroot_core_time_of_day_v1& time,
                       bool use_24_hour_time) {
  const uint32_t hour = use_24_hour_time
      ? time.hour : ((time.hour + 11U) % 12U) + 1U;
  return i18n::format_number(hour, 2) + ":" +
      i18n::format_number(time.minute, 2);
}

}  // namespace

bool DateTimeShowcase::append(plainroot_ui_context* context,
                              plainroot_ui_widget* parent,
                              const std::string& language_tag,
                              std::string* error) {
  if (context == nullptr || parent == nullptr) {
    set_error(error);
    return false;
  }
  context_ = context;

  auto* content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto* picker_cards = plainroot_ui_adaptive_grid_create_v1(
      context, 260.0F, 2, 16.0F, 16.0F, 0.0F);
  auto* heading = label(context, _("Date and time"),
                        PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* introduction = paragraph(
      context, _("Choose a calendar date or a wall-clock time. The examples "
                 "open modal pickers and use the system's local date and "
                 "time."));
  status_ = label(context, _("Choose a picker example."),
                  PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  date_summary_ = label(context, "", PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  time_summary_ = label(context, "", PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3);
  if (content == nullptr || picker_cards == nullptr || heading == nullptr ||
      introduction == nullptr ||
      status_ == nullptr || date_summary_ == nullptr || time_summary_ == nullptr ||
      !add_child(parent, content, error) || !add_child(content, heading, error) ||
      !add_child(content, introduction, error) ||
      !add_child(content, status_, error) ||
      !add_child(content, picker_cards, error))
    return false;

  plainroot_core_civil_date_v1 initial_date{};
  plainroot_core_time_of_day_v1 initial_time{};
  local_date_time(&initial_date, &initial_time);

  std::array<const char*, 12> month_names{
      _("January"), _("February"), _("March"), _("April"), _("May"),
      _("June"), _("July"), _("August"), _("September"), _("October"),
      _("November"), _("December")};
  std::array<plainroot_ui_string_v1, 12> months{};
  for (size_t index = 0; index < months.size(); ++index)
    months[index] = {month_names[index],
        static_cast<uint32_t>(std::string_view(month_names[index]).size())};
  std::array<const char*, 7> weekday_names{
      _("Su"), _("Mo"), _("Tu"), _("We"), _("Th"), _("Fr"), _("Sa")};
  std::array<plainroot_ui_string_v1, 7> weekdays{};
  for (size_t index = 0; index < weekdays.size(); ++index)
    weekdays[index] = {weekday_names[index],
        static_cast<uint32_t>(std::string_view(weekday_names[index]).size())};

  plainroot_ui_date_picker_options_v1 date_options{};
  date_options.struct_size = sizeof(date_options);
  date_options.has_selected_date = 1;
  date_options.selected_date = initial_date;
  date_options.has_today = 1;
  date_options.today = initial_date;
  date_options.first_day_of_week = first_day_for_language(language_tag);
  date_options.month_names = months.data();
  date_options.month_name_count = months.size();
  date_options.weekday_names = weekdays.data();
  date_options.weekday_name_count = weekdays.size();
  const char* date_name = _("Date picker");
  date_options.accessible_name = {date_name,
      static_cast<uint32_t>(std::string_view(date_name).size())};
  date_options.changed = date_changed;
  date_options.user_data = this;
  date_picker_ = plainroot_ui_date_picker_create_v1(context, &date_options, 0.0F);

  const bool use_24_hour_time = !language_tag.starts_with("en");
  use_24_hour_time_ = use_24_hour_time;
  const char* am = _("AM");
  const char* pm = _("PM");
  const char* dial_label = _("Clock dial");
  const char* input_label = _("Text input");
  const char* time_name = _("Time picker");
  plainroot_ui_time_picker_options_v1 time_options{};
  time_options.struct_size = sizeof(time_options);
  time_options.initial_time = initial_time;
  time_options.use_24_hour_time = use_24_hour_time ? 1U : 0U;
  time_options.mode = PLAINROOT_UI_TIME_PICKER_DIAL;
  time_options.am_label = {am, static_cast<uint32_t>(std::string_view(am).size())};
  time_options.pm_label = {pm, static_cast<uint32_t>(std::string_view(pm).size())};
  time_options.dial_mode_label = {dial_label,
      static_cast<uint32_t>(std::string_view(dial_label).size())};
  time_options.input_mode_label = {input_label,
      static_cast<uint32_t>(std::string_view(input_label).size())};
  time_options.accessible_name = {time_name,
      static_cast<uint32_t>(std::string_view(time_name).size())};
  time_options.changed = time_changed;
  time_options.user_data = this;
  time_picker_ = plainroot_ui_time_picker_create_v1(context, &time_options, 0.0F);

  date_dialog_ = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  time_dialog_ = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto* date_content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  auto* time_content = plainroot_ui_box_create_v1(
      context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 0.0F);
  // Keep each modal's actions fixed while its picker content scrolls when
  // the available window height is shorter than the full calendar or dial.
  date_scroll_ = plainroot_ui_scroll_area_create_v1(
      context, 0.0F, 468.0F, 1.0F);
  time_scroll_ = plainroot_ui_scroll_area_create_v1(
      context, 0.0F, 408.0F, 1.0F);
  const char *date_caption = _("Select date");
  const char *time_caption = _("Select time");
  auto* date_title = label(context, date_caption,
                           PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  auto* time_title = label(context, time_caption,
                           PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  const char* calendar_label = _("Calendar system");
  auto* calendar_heading = label(context, calendar_label,
                                 PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  calendar_dropdown_ = plainroot_ui_dropdown_create_v1(
      context, calendar_label,
      static_cast<uint32_t>(std::string_view(calendar_label).size()), 0.0F,
      calendar_changed, this);
  const std::array<std::pair<const char*, int32_t>, 3> calendar_options{{
      {_("Gregorian"), PLAINROOT_UI_CALENDAR_GREGORIAN},
      {_("Islamic Civil"), PLAINROOT_UI_CALENDAR_ISLAMIC_CIVIL},
      {_("Hebrew"), PLAINROOT_UI_CALENDAR_HEBREW},
  }};
  if (calendar_dropdown_ != nullptr) {
    for (const auto& [text, value] : calendar_options) {
      auto* option = plainroot_ui_list_box_option_create_v1(
          context, text,
          static_cast<uint32_t>(std::string_view(text).size()), value, 0.0F);
      if (option == nullptr ||
          plainroot_ui_widget_add_child_v1(calendar_dropdown_, option) !=
              PLAINROOT_UI_RESULT_OK) {
        set_error(error);
        return false;
      }
    }
    if (plainroot_ui_dropdown_set_value_v1(
            calendar_dropdown_, PLAINROOT_UI_CALENDAR_GREGORIAN) !=
        PLAINROOT_UI_RESULT_OK) {
      set_error(error);
      return false;
    }
  }
  if (date_picker_ == nullptr || time_picker_ == nullptr ||
      date_dialog_ == nullptr || time_dialog_ == nullptr ||
      date_title == nullptr || time_title == nullptr ||
      calendar_heading == nullptr || calendar_dropdown_ == nullptr ||
      date_content == nullptr || time_content == nullptr ||
      date_scroll_ == nullptr || time_scroll_ == nullptr ||
      plainroot_ui_widget_set_accessible_name_v1(date_dialog_, date_caption,
          std::string_view(date_caption).size()) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_accessible_name_v1(time_dialog_, time_caption,
          std::string_view(time_caption).size()) != PLAINROOT_UI_RESULT_OK ||
      !add_child(date_content, calendar_heading, error) ||
      !add_child(date_content, calendar_dropdown_, error) ||
      !add_child(date_content, date_picker_, error) ||
      !add_child(time_content, time_picker_, error) ||
      !add_child(date_scroll_, date_content, error) ||
      !add_child(time_scroll_, time_content, error) ||
      !add_child(date_dialog_, date_title, error) ||
      !add_child(date_dialog_, date_scroll_, error) ||
      !add_child(time_dialog_, time_title, error) ||
      !add_child(time_dialog_, time_scroll_, error))
    return false;
  if (!append_action_row(context, date_dialog_, date_cancel_activated,
                         date_done_activated, this) ||
      !append_action_row(context, time_dialog_, time_cancel_activated,
                         time_done_activated, this)) {
    set_error(error);
    return false;
  }
  if (!append_card(context, picker_cards, _("Date picker"),
                   _("Select a date from a localized calendar."), date_summary_,
                   _("Choose date"), show_date_activated, this, error) ||
      !append_card(context, picker_cards, _("Time picker"),
                   _("Choose a wall-clock time with a clock dial or text input."),
                   time_summary_, _("Choose time"), show_time_activated, this,
                   error))
    return false;
  update_date_summary();
  update_time_summary();
  return true;
}

void DateTimeShowcase::show_date_activated(void* data, plainroot_ui_widget*) {
  if (auto* self = static_cast<DateTimeShowcase*>(data))
    self->show_picker(ActivePicker::date);
}

void DateTimeShowcase::show_time_activated(void* data, plainroot_ui_widget*) {
  if (auto* self = static_cast<DateTimeShowcase*>(data))
    self->show_picker(ActivePicker::time);
}

void DateTimeShowcase::date_changed(void* data, plainroot_ui_widget*) {
  if (auto* self = static_cast<DateTimeShowcase*>(data)) {
    self->update_date_summary();
    self->set_status(_("Date selection updated."));
  }
}

void DateTimeShowcase::calendar_changed(void* data,
                                        plainroot_ui_widget* dropdown) {
  auto* self = static_cast<DateTimeShowcase*>(data);
  int32_t selected = 0;
  uint32_t has_value = 0;
  if (self == nullptr ||
      plainroot_ui_dropdown_get_value_v1(dropdown, &selected, &has_value) !=
          PLAINROOT_UI_RESULT_OK ||
      has_value == 0 || selected < PLAINROOT_UI_CALENDAR_GREGORIAN ||
      selected > PLAINROOT_UI_CALENDAR_HEBREW)
    return;
  const auto result = plainroot_ui_date_picker_set_calendar_system_v1(
      self->date_picker_, static_cast<uint32_t>(selected));
  self->set_status(result == PLAINROOT_UI_RESULT_OK
      ? _("Calendar system changed.")
      : _("Unable to change calendar system."));
}

void DateTimeShowcase::time_changed(void* data, plainroot_ui_widget*) {
  if (auto* self = static_cast<DateTimeShowcase*>(data)) {
    self->update_time_summary();
    self->set_status(_("Time selection updated."));
  }
}

void DateTimeShowcase::date_cancel_activated(void* data, plainroot_ui_widget*) {
  if (auto* self = static_cast<DateTimeShowcase*>(data))
    self->dismiss_picker(_("Date selection canceled."));
}

void DateTimeShowcase::date_done_activated(void* data, plainroot_ui_widget*) {
  if (auto* self = static_cast<DateTimeShowcase*>(data))
    self->dismiss_picker(_("Date selected."));
}

void DateTimeShowcase::time_cancel_activated(void* data, plainroot_ui_widget*) {
  if (auto* self = static_cast<DateTimeShowcase*>(data))
    self->dismiss_picker(_("Time selection canceled."));
}

void DateTimeShowcase::time_done_activated(void* data, plainroot_ui_widget*) {
  if (auto* self = static_cast<DateTimeShowcase*>(data))
    self->dismiss_picker(_("Time selected."));
}

void DateTimeShowcase::modal_dismissed(void* data, uint32_t) {
  auto* self = static_cast<DateTimeShowcase*>(data);
  if (self == nullptr) return;
  self->active_picker_ = ActivePicker::none;
  if (!self->dismissal_message_.empty()) {
    self->set_status(self->dismissal_message_.c_str());
    self->dismissal_message_.clear();
  } else {
    self->set_status(_("Picker closed."));
  }
}

void DateTimeShowcase::show_picker(ActivePicker picker) {
  if (context_ == nullptr || active_picker_ != ActivePicker::none) return;
  auto* root = picker == ActivePicker::date ? date_dialog_ : time_dialog_;
  plainroot_ui_modal_options_v1 options{};
  options.struct_size = sizeof(options);
  options.dismiss_on_escape = 1;
  options.dismiss_on_backdrop = 1;
  options.width = 408.0F;
  // Let the modal use its measured content height so the picker, title, and
  // action row fit without failing layout on different font metrics/locales.
  if (plainroot_ui_context_show_modal_v1(
          context_, root, &options, modal_dismissed, this) !=
      PLAINROOT_UI_RESULT_OK) {
    set_status(picker == ActivePicker::date
        ? _("Unable to open the date picker.")
        : _("Unable to open the time picker."));
    return;
  }
  active_picker_ = picker;
  set_status(picker == ActivePicker::date
      ? _("Choose a date.") : _("Choose a time."));
}

void DateTimeShowcase::dismiss_picker(const char* message) {
  if (context_ == nullptr || active_picker_ == ActivePicker::none) return;
  dismissal_message_ = message == nullptr ? "" : message;
  if (plainroot_ui_context_dismiss_modal_v1(context_) !=
      PLAINROOT_UI_RESULT_OK) {
    dismissal_message_.clear();
    set_status(_("Unable to close the picker."));
  }
}

void DateTimeShowcase::update_date_summary() {
  plainroot_core_civil_date_v1 date{};
  date.struct_size = sizeof(date);
  uint32_t has_date = 0;
  if (plainroot_ui_date_picker_get_date_v1(date_picker_, &date, &has_date) !=
          PLAINROOT_UI_RESULT_OK || has_date == 0)
    return;
  const std::string text = std::string(_("Selected date:")) + " " +
                           date_value(date);
  (void)plainroot_ui_widget_set_text_v1(
      date_summary_, text.c_str(), static_cast<uint32_t>(text.size()));
}

void DateTimeShowcase::update_time_summary() {
  plainroot_core_time_of_day_v1 time{};
  time.struct_size = sizeof(time);
  if (plainroot_ui_time_picker_get_time_v1(time_picker_, &time) !=
          PLAINROOT_UI_RESULT_OK)
    return;
  std::string value = time_value(time, use_24_hour_time_);
  if (!use_24_hour_time_)
    value += time.hour < 12 ? " " + std::string(_("AM"))
                            : " " + std::string(_("PM"));
  const std::string text = std::string(_("Selected time:")) + " " + value;
  (void)plainroot_ui_widget_set_text_v1(
      time_summary_, text.c_str(), static_cast<uint32_t>(text.size()));
}

void DateTimeShowcase::set_status(const char* message) {
  if (status_ != nullptr && message != nullptr)
    (void)plainroot_ui_widget_set_text_v1(
        status_, message, static_cast<uint32_t>(std::string_view(message).size()));
}

}  // namespace showcase
