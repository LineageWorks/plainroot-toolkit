subdir('po')

lua_todos_manifest_path = meson.current_source_dir() / 'application.lua'
lua_todos_view_path = meson.current_source_dir() / 'tasks.ui.lua'
lua_todos_editor_view_path = meson.current_source_dir() / 'task_editor.ui.lua'

executable(
  'plainroot-toolkit-lua-todos',
  ['main.cpp', 'translation_strings.cpp', 'task_search.hpp', 'task_sort.hpp'],
  cpp_args: ['-DLUA_TODOS_MANIFEST_PATH="' + lua_todos_manifest_path + '"'],
  dependencies: [ui_dep, core_dep, state_dep, lua_todos_i18n_dep,
                 validation_dep],
  include_directories: include_directories('../../include'),
  link_with: [toolkit_library, toolkit_lua_library],
  install: false,
)

task_search_test = executable(
  'plainroot-toolkit-lua-todos-search-test',
  'task_search_test.cpp',
  install: false,
  build_by_default: get_option('build_tests'),
)
test('Lua todo filtering and sorting', task_search_test)

resource_path_test = executable(
  'plainroot-toolkit-lua-todos-resource-path-test',
  'resource_path_test.cpp',
  install: false,
  build_by_default: get_option('build_tests'),
)
test('Lua todo bundle resource paths', resource_path_test)
