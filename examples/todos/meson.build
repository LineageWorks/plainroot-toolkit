subdir('po')

executable(
  'plainroot-toolkit-todos',
  ['main.cpp', 'todo_list.cpp'] + todo_domain_source,
  dependencies: [ui_dep, core_dep, i18n_dep, state_dep,
                 showcase_validation_dep],
  include_directories: include_directories('../../include'),
  link_with: toolkit_library,
  install: false,
)
