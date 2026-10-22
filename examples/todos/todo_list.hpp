#pragma once

#include <plainroot/state/state.hpp>
#include <plainroot/ui/widgets.h>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace todos {

class TodoListView final {
 public:
  struct Todo {
    uint64_t id = 0;
    uint64_t created_at_unix_seconds = 0;
    int64_t priority = 1;
    bool done = false;
    std::string title;
    std::string description;
  };

  TodoListView() = default;
  TodoListView(const TodoListView&) = delete;
  TodoListView& operator=(const TodoListView&) = delete;

  void reset_view() noexcept;
  bool append(plainroot_ui_context* context, plainroot_ui_widget* parent,
              std::string* error);

 private:
  struct FormState {
    std::string title;
    std::string description;
    std::string title_error;
    std::string description_error;
    int64_t priority = 1;
    uint64_t editing_id = 0;
  };

  static void title_changed(void* data, plainroot_ui_widget* field);
  static void description_changed(void* data, plainroot_ui_widget* field);
  static void priority_changed(void* data, plainroot_ui_widget* dropdown);
  static void search_changed(void* data, plainroot_ui_widget* field);
  static void sort_by_changed(void* data, plainroot_ui_widget* dropdown);
  static void sort_order_changed(void* data, plainroot_ui_widget* dropdown);
  static void add_activated(void* data, plainroot_ui_widget* button);
  static void save_activated(void* data, plainroot_ui_widget* button);
  static void cancel_activated(void* data, plainroot_ui_widget* button);
  static void dialog_dismissed(void* data, uint32_t reason);
  static void checked_changed(void* data, plainroot_ui_widget* checkbox);
  static void edit_activated(void* data, plainroot_ui_widget* button);
  static void remove_activated(void* data, plainroot_ui_widget* button);

  bool initialize_state(std::string* error);
  bool update_state(
      const std::function<plainroot::state::Result(
          const plainroot::state::Snapshot&,
          plainroot::state::Transaction&)>& transform);
  bool read_form(FormState& form) const;
  bool read_todos(std::vector<Todo>& todos) const;
  bool write_form(const FormState& form);
  bool build_form(std::string* error);
  bool render_todos(std::string* error);
  bool append_todo_row(const Todo& todo, std::string* error);
  void on_text_changed(plainroot_ui_widget* field,
                       const plainroot::state::Key<std::string>& value_key,
                       const plainroot::state::Key<std::string>& error_key,
                       plainroot_ui_widget* form_field);
  void on_priority_changed(plainroot_ui_widget* dropdown);
  void on_search_changed(plainroot_ui_widget* field);
  void on_sort_changed(plainroot_ui_widget* dropdown,
                       const plainroot::state::Key<int64_t>& key);
  void on_add();
  void open_form_dialog();
  void on_dialog_dismissed(uint32_t reason);
  void on_save();
  void on_cancel();
  void on_checked_changed(plainroot_ui_widget* checkbox);
  void on_edit(plainroot_ui_widget* button);
  void on_remove(plainroot_ui_widget* button);
  bool mutate_todo(uint64_t id,
                   const std::function<void(Todo&)>& mutation);
  bool remove_todo(uint64_t id);
  void refresh_form_from_state();
  void set_status(std::string_view message);
  void set_error(std::string* error, std::string_view message) const;

  plainroot::state::Store state_;
  plainroot::state::Key<std::string> todos_key_;
  plainroot::state::Key<uint64_t> next_id_key_;
  plainroot::state::Key<std::string> title_key_;
  plainroot::state::Key<std::string> description_key_;
  plainroot::state::Key<int64_t> priority_key_;
  plainroot::state::Key<std::string> search_query_key_;
  plainroot::state::Key<int64_t> sort_by_key_;
  plainroot::state::Key<int64_t> sort_order_key_;
  plainroot::state::Key<uint64_t> editing_id_key_;
  plainroot::state::Key<std::string> title_error_key_;
  plainroot::state::Key<std::string> description_error_key_;

  plainroot_ui_context* context_ = nullptr;
  plainroot_ui_widget* dialog_content_ = nullptr;
  plainroot_ui_widget* form_heading_ = nullptr;
  plainroot_ui_widget* form_title_field_ = nullptr;
  plainroot_ui_widget* form_description_field_ = nullptr;
  plainroot_ui_widget* form_priority_dropdown_ = nullptr;
  plainroot_ui_widget* form_title_control_ = nullptr;
  plainroot_ui_widget* form_description_control_ = nullptr;
  plainroot_ui_widget* search_field_ = nullptr;
  plainroot_ui_widget* sort_by_dropdown_ = nullptr;
  plainroot_ui_widget* sort_order_dropdown_ = nullptr;
  plainroot_ui_widget* save_button_ = nullptr;
  plainroot_ui_widget* cancel_button_ = nullptr;
  plainroot_ui_widget* add_task_button_ = nullptr;
  plainroot_ui_widget* status_label_ = nullptr;
  plainroot_ui_widget* form_status_label_ = nullptr;
  plainroot_ui_widget* empty_label_ = nullptr;
  plainroot_ui_widget* no_results_label_ = nullptr;
  plainroot_ui_widget* todo_count_label_ = nullptr;
  plainroot_ui_widget* todos_container_ = nullptr;
  bool initializing_list_controls_ = false;
  bool dialog_open_ = false;
  bool dialog_save_completed_ = false;
  std::vector<plainroot_ui_widget*> todo_rows_;
  std::unordered_map<plainroot_ui_widget*, uint64_t> todo_ids_by_widget_;
};

}  // namespace todos
