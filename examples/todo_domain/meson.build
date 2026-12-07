project('plainroot-todo-domain-fixture', 'cpp',
  meson_version: '>= 1.3.0', default_options: ['cpp_std=c++20'])

validation_dep = dependency('plainroot-validation', version: '>= 0.1.0')
todo_domain_library = static_library('plainroot-todo-domain', 'task_domain.cpp',
  dependencies: validation_dep,
  install: false)
todo_domain_dep = declare_dependency(
  link_with: todo_domain_library,
  include_directories: include_directories('.'),
  dependencies: validation_dep)
domain_test = executable('todo-domain-test', 'task_domain_test.cpp',
  dependencies: todo_domain_dep,
  install: false)
test('Todo domain validation, mutations and list ordering', domain_test)
