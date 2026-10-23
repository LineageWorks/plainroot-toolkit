subdir('po')

lua_todos_view_path = meson.current_source_dir() / 'tasks.ui.lua'

executable(
  'plainroot-toolkit-lua-todos',
  ['main.cpp', 'translation_strings.cpp'],
  cpp_args: ['-DLUA_TODOS_VIEW_PATH="' + lua_todos_view_path + '"'],
  dependencies: [ui_dep, core_dep, lua_todos_i18n_dep, validation_dep],
  include_directories: include_directories('../../include'),
  link_with: [toolkit_library, toolkit_lua_library],
  install: false,
)
