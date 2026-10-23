subdir('po')

lua_todos_view_path = meson.current_source_dir() / 'tasks.ui.lua'
lua_todos_editor_view_path = meson.current_source_dir() / 'task_editor.ui.lua'

executable(
  'plainroot-toolkit-lua-todos',
  ['main.cpp', 'translation_strings.cpp', 'task_search.hpp', 'task_sort.hpp'],
  cpp_args: ['-DLUA_TODOS_VIEW_PATH="' + lua_todos_view_path + '"',
             '-DLUA_TODOS_EDITOR_VIEW_PATH="' +
               lua_todos_editor_view_path + '"'],
  dependencies: [ui_dep, core_dep, lua_todos_i18n_dep, validation_dep],
  include_directories: include_directories('../../include'),
  link_with: [toolkit_library, toolkit_lua_library],
  install: false,
)

task_search_test = executable(
  'plainroot-toolkit-lua-todos-search-test',
  'task_search_test.cpp',
  install: false,
)
test('Lua todo filtering and sorting', task_search_test)
