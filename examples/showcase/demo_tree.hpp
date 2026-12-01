#pragma once

#include <plainroot/ui/tree.h>

#include <string>

namespace showcase {

class TreeShowcaseDemo final {
public:
  bool append(plainroot_ui_context *context, plainroot_ui_widget *parent,
              std::string *error);

private:
  static void on_tree_event(void *user_data, plainroot_ui_widget *tree,
                            const plainroot_ui_tree_event_v1 *event);
  void handle_tree_event(plainroot_ui_widget *tree,
                         const plainroot_ui_tree_event_v1 *event);
  void set_status(const char *message);

  plainroot_ui_widget *tree_ = nullptr;
  plainroot_ui_widget *status_ = nullptr;
  bool reported_load_error_ = false;
};

} // namespace showcase
