#include "internal.hpp"

#include <plainroot/ui/content.h>

#include <array>
#include <new>
#include <string>
#include <string_view>
#include <utility>

namespace {

class about_widget_transaction {
public:
  ~about_widget_transaction() {
    if (committed_)
      return;
    while (count_ != 0) {
      auto *widget = widgets_[--count_];
      if (widget != nullptr)
        (void)plainroot_ui_widget_destroy_subtree_v1(widget);
    }
  }

  void track(plainroot_ui_widget *widget) noexcept {
    if (widget != nullptr && count_ < widgets_.size())
      widgets_[count_++] = widget;
  }

  void commit() noexcept { committed_ = true; }

private:
  std::array<plainroot_ui_widget *, 24> widgets_{};
  size_t count_ = 0;
  bool committed_ = false;
};

bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) ==
             PLAINROOT_UI_RESULT_OK;
}

bool valid_localized_text(const char *text, uint32_t length) {
  return text != nullptr && length != 0 && length <= 512;
}

void about_dialog_dismissed(void *user_data, uint32_t reason) {
  auto *dialog = static_cast<plainroot_toolkit_dialog_state *>(user_data);
  if (dialog == nullptr || dialog->window == nullptr)
    return;
  auto *window = dialog->window;
  auto *root = dialog->root;
  const auto dismissed = dialog->dismissed;
  void *const callback_data = dialog->user_data;
  const bool notify = dialog->notify_dismissed;
  if (root != nullptr && window->ui_context != nullptr)
    (void)plainroot_ui_widget_destroy_subtree_v1(root);
  if (window->active_dialog.get() == dialog)
    window->active_dialog.reset();
  if (notify && dismissed != nullptr)
    dismissed(callback_data, window,
              static_cast<plainroot_toolkit_dialog_dismiss_reason_v1>(reason));
}

void about_close_activated(void *user_data, plainroot_ui_widget *) {
  auto *dialog = static_cast<plainroot_toolkit_dialog_state *>(user_data);
  if (dialog == nullptr || dialog->window == nullptr)
    return;
  auto *window = dialog->window;
  if (window->active_dialog.get() == dialog && window->ui_context != nullptr)
    (void)plainroot_ui_context_dismiss_modal_v1(window->ui_context);
}

plainroot_toolkit_result_v1
upload_about_logo(plainroot_toolkit_window *window,
                  const plainroot_toolkit_about_info_data &about,
                  plainroot_render_image_id *image_id) {
  if (image_id == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;
  if (about.logo_rgba.empty()) {
    *image_id = 0;
    return PLAINROOT_TOOLKIT_RESULT_OK;
  }
  if (window->renderer == nullptr)
    return PLAINROOT_TOOLKIT_RESULT_STATE_ERROR;

  plainroot_toolkit_image_data_v1 image{};
  image.struct_size = sizeof(image);
  image.width = about.logo_width;
  image.height = about.logo_height;
  image.row_stride = static_cast<size_t>(about.logo_width) * 4;
  image.rgba = about.logo_rgba.data();
  image.byte_count = about.logo_rgba.size();

  std::array<char, 512> error{};
  plainroot_toolkit_result_v1 result = PLAINROOT_TOOLKIT_RESULT_OK;
  if (window->about_logo_image_id == 0) {
    result = plainroot_toolkit_window_create_image_v1(
        window, &image, &window->about_logo_image_id, error.data(),
        error.size());
  } else if (window->about_logo_image_revision !=
             window->application->about_info_revision) {
    result = plainroot_toolkit_window_update_image_v1(
        window, window->about_logo_image_id, &image, error.data(),
        error.size());
  }
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    return result;
  window->about_logo_image_revision = window->application->about_info_revision;
  *image_id = window->about_logo_image_id;
  return PLAINROOT_TOOLKIT_RESULT_OK;
}

bool append_rich_text(plainroot_ui_widget *widget, std::string_view text,
                      uint32_t color_role) {
  return text.empty() ||
         plainroot_ui_rich_text_append_v1(widget, text.data(),
                                          static_cast<uint32_t>(text.size()),
                                          color_role, 0, nullptr, 0, nullptr,
                                          nullptr) == PLAINROOT_UI_RESULT_OK;
}

plainroot_toolkit_result_v1
show_about_dialog(plainroot_toolkit_window *window,
                  const plainroot_toolkit_about_dialog_options_v1 *options) {
  if (window == nullptr || window->application == nullptr || window->closed ||
      window->ui_context == nullptr || options == nullptr ||
      options->struct_size < sizeof(*options) ||
      !plainroot::toolkit::on_owner_thread(window->application) ||
      window->active_dialog != nullptr || window->active_sheet != nullptr ||
      window->active_file_chooser != nullptr ||
      window->application->about_info == std::nullopt ||
      (options->text_direction != PLAINROOT_UI_TEXT_LTR &&
       options->text_direction != PLAINROOT_UI_TEXT_RTL) ||
      !valid_localized_text(options->title_utf8, options->title_length) ||
      !valid_localized_text(options->version_label_utf8,
                            options->version_label_length) ||
      !valid_localized_text(options->credits_heading_utf8,
                            options->credits_heading_length) ||
      !valid_localized_text(options->close_action_utf8,
                            options->close_action_length))
    return PLAINROOT_TOOLKIT_RESULT_INVALID_ARGUMENT;

  const auto &about = *window->application->about_info;
  try {
    plainroot_render_image_id logo_image_id = 0;
    const auto image_result = upload_about_logo(window, about, &logo_image_id);
    if (image_result != PLAINROOT_TOOLKIT_RESULT_OK)
      return image_result;

    auto dialog = std::make_unique<plainroot_toolkit_dialog_state>();
    about_widget_transaction widget_transaction;
    dialog->window = window;
    dialog->dismissed = options->dismissed;
    dialog->user_data = options->user_data;
    auto *const dialog_state = dialog.get();

    // The UI modal applies the shared surface inset; keep its content flush
    // with that inset and use one spacing layer inside the content column.
    auto *root = plainroot_ui_box_create_v1(
        window->ui_context, PLAINROOT_UI_AXIS_VERTICAL, 0.0F, 0.0F);
    widget_transaction.track(root);
    auto *content = plainroot_ui_box_create_v1(
        window->ui_context, PLAINROOT_UI_AXIS_VERTICAL, 16.0F, 1.0F);
    widget_transaction.track(content);
    if (root == nullptr || content == nullptr ||
        plainroot_ui_widget_set_text_direction_v1(
            root, options->text_direction) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_widget_set_accessible_name_v1(root, options->title_utf8,
                                                   options->title_length) !=
            PLAINROOT_UI_RESULT_OK ||
        !add_child(root, content))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

    if (logo_image_id != 0) {
      auto *logo_alignment = plainroot_ui_alignment_create_v1(
          window->ui_context, PLAINROOT_UI_ALIGN_CENTER,
          PLAINROOT_UI_ALIGN_CENTER, 0.0F);
      widget_transaction.track(logo_alignment);
      auto *logo = plainroot_ui_image_create_v1(
          window->ui_context, logo_image_id, about.logo_width,
          about.logo_height, 96.0F, 96.0F, PLAINROOT_UI_IMAGE_FIT_CONTAIN,
          about.application_name.data(),
          static_cast<uint32_t>(about.application_name.size()), 0.0F);
      widget_transaction.track(logo);
      if (logo_alignment == nullptr || logo == nullptr ||
          !add_child(logo_alignment, logo) ||
          !add_child(content, logo_alignment))
        return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    }

    auto *title = plainroot_ui_label_create_v1(
        window->ui_context, options->title_utf8, options->title_length,
        PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
    widget_transaction.track(title);
    auto *application_name = plainroot_ui_label_create_v1(
        window->ui_context, about.application_name.data(),
        static_cast<uint32_t>(about.application_name.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0.0F);
    widget_transaction.track(application_name);
    if (title == nullptr || application_name == nullptr ||
        plainroot_ui_label_set_typography_v1(
            title, PLAINROOT_UI_LABEL_TITLE_SMALL) != PLAINROOT_UI_RESULT_OK ||
        plainroot_ui_label_set_typography_v1(
            application_name, PLAINROOT_UI_LABEL_HEADLINE_SMALL) !=
            PLAINROOT_UI_RESULT_OK ||
        !add_child(content, title) || !add_child(content, application_name))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

    std::string version_text(options->version_label_utf8,
                             options->version_label_length);
    version_text.push_back(' ');
    version_text += about.version;
    auto *version = plainroot_ui_label_create_v1(
        window->ui_context, version_text.data(),
        static_cast<uint32_t>(version_text.size()),
        PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
    widget_transaction.track(version);
    if (version == nullptr || !add_child(content, version))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

    const bool has_body = !about.summary.empty() || !about.copyright.empty() ||
                          !about.credits.empty();
    if (has_body) {
      auto *body_scroll = plainroot_ui_vertical_scroll_area_create_v1(
          window->ui_context, 0.0F, 220.0F, 1.0F);
      widget_transaction.track(body_scroll);
      auto *body = plainroot_ui_box_create_v1(
          window->ui_context, PLAINROOT_UI_AXIS_VERTICAL, 12.0F, 0.0F);
      widget_transaction.track(body);
      if (body_scroll == nullptr || body == nullptr ||
          !add_child(body_scroll, body) || !add_child(content, body_scroll))
        return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

      if (!about.summary.empty()) {
        auto *summary =
            plainroot_ui_rich_text_create_v1(window->ui_context, 0.0F, 0.0F);
        widget_transaction.track(summary);
        if (summary == nullptr ||
            !append_rich_text(summary, about.summary,
                              PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3) ||
            !add_child(body, summary))
          return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
      }
      if (!about.copyright.empty()) {
        auto *copyright =
            plainroot_ui_rich_text_create_v1(window->ui_context, 0.0F, 0.0F);
        widget_transaction.track(copyright);
        if (copyright == nullptr ||
            !append_rich_text(copyright, about.copyright,
                              PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3) ||
            !add_child(body, copyright))
          return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
      }
      if (!about.credits.empty()) {
        auto *credits_heading = plainroot_ui_label_create_v1(
            window->ui_context, options->credits_heading_utf8,
            options->credits_heading_length, PLAINROOT_UI_COLOR_ON_SURFACE_V3,
            0.0F);
        widget_transaction.track(credits_heading);
        auto *credits =
            plainroot_ui_rich_text_create_v1(window->ui_context, 0.0F, 0.0F);
        widget_transaction.track(credits);
        if (credits_heading == nullptr || credits == nullptr ||
            plainroot_ui_label_set_typography_v1(
                credits_heading, PLAINROOT_UI_LABEL_TITLE_SMALL) !=
                PLAINROOT_UI_RESULT_OK ||
            !add_child(body, credits_heading))
          return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
        for (size_t index = 0; index < about.credits.size(); ++index) {
          const auto &credit = about.credits[index];
          std::string line = credit.role;
          line += ": ";
          line += credit.name;
          if (index != 0 &&
              !append_rich_text(credits, "\n",
                                PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3))
            return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
          if (!append_rich_text(credits, line,
                                PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3))
            return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
        }
        if (!add_child(body, credits))
          return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
      }
    }

    auto *actions =
        plainroot_ui_wrap_create_v1(window->ui_context, 8.0F, 0.0F, 0.0F);
    widget_transaction.track(actions);
    auto *action_alignment = plainroot_ui_alignment_create_v1(
        window->ui_context, PLAINROOT_UI_ALIGN_END, PLAINROOT_UI_ALIGN_CENTER,
        0.0F);
    widget_transaction.track(action_alignment);
    auto *close_button = plainroot_ui_button_create_v1(
        window->ui_context, options->close_action_utf8,
        options->close_action_length, 0.0F, about_close_activated,
        dialog_state);
    widget_transaction.track(close_button);
    if (actions == nullptr || action_alignment == nullptr ||
        close_button == nullptr ||
        plainroot_ui_button_set_style_v1(close_button,
                                         PLAINROOT_UI_BUTTON_STYLE_TEXT) !=
            PLAINROOT_UI_RESULT_OK ||
        !add_child(actions, close_button) ||
        !add_child(action_alignment, actions) ||
        !add_child(content, action_alignment))
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;
    dialog->root = root;
    dialog->primary_button = close_button;

    plainroot_ui_modal_options_v1 modal{};
    modal.struct_size = sizeof(modal);
    modal.dismiss_on_escape = 1;
    modal.dismiss_on_backdrop = 1;
    modal.width = 560.0F;
    if (plainroot_ui_context_show_modal_v1(
            window->ui_context, root, &modal, about_dialog_dismissed,
            dialog_state) != PLAINROOT_UI_RESULT_OK)
      return PLAINROOT_TOOLKIT_RESULT_UI_ERROR;

    window->active_dialog = std::move(dialog);
    widget_transaction.commit();
    std::array<char, 256> error{};
    auto result = PLAINROOT_TOOLKIT_RESULT_OK;
    if (window->configured)
      result = plainroot::toolkit::request_window_ui_refresh(
          window, error.data(), error.size());
    if (result != PLAINROOT_TOOLKIT_RESULT_OK) {
      plainroot::toolkit::dismiss_active_dialog(window, false);
      (void)plainroot::toolkit::request_window_ui_refresh(window, error.data(),
                                                          error.size());
    } else {
      plainroot::toolkit::cancel_pointer_gesture(window);
    }
    return result;
  } catch (const std::bad_alloc &) {
    return PLAINROOT_TOOLKIT_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_TOOLKIT_RESULT_INTERNAL_ERROR;
  }
}

} // namespace

extern "C" plainroot_toolkit_result_v1
plainroot_toolkit_window_show_about_dialog_v1(
    plainroot_toolkit_window *window,
    const plainroot_toolkit_about_dialog_options_v1 *options) {
  return show_about_dialog(window, options);
}
