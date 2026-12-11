project(
  'plainroot-toolkit',
  ['c', 'cpp'],
  version: '0.32.4',
  license: 'LGPL-3.0-or-later',
  license_files: ['LICENSE', 'COPYING'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
    'default_library=shared',
  ],
)

ui_dep = dependency('plainroot-ui', version: '>= 0.54.0')
render_dep = dependency('plainroot-render', version: '>= 0.6.0')
core_dep = dependency('plainroot-core', version: '>= 0.5.0')
toolkit_i18n_dep = dependency('plainroot-i18n', version: '>= 0.1.0')
wayland_dep = dependency('plainroot-wayland', version: '>= 0.14.0')
gfx_vulkan_dep = dependency('plainroot-gfx-vulkan', version: '>= 0.5.1')
vulkan_dep = dependency('vulkan', version: '>= 1.2')
xkbcommon_dep = dependency('xkbcommon')
fontconfig_dep = dependency('fontconfig', version: '>= 2.13.0')
settings_client_dep = dependency('plainroot-settings-client', version: '>= 0.1.0')
state_dep = dependency('plainroot-state', version: '>= 0.1.0')
glib_dep = dependency('glib-2.0', version: '>= 2.66')
gio_dep = dependency('gio-2.0', version: '>= 2.66')
systemd_dep = dependency('libsystemd')
atk_bridge_dep = dependency('atk-bridge-2.0', version: '>= 2.56')
atk_dep = dependency('atk', version: '>= 2.56')
a11y_icu_dep = dependency('icu-uc')
toolkit_dl_dep = meson.get_compiler('cpp').find_library('dl', required: false)

subdir('po/accessibility')

toolkit_model_internal = static_library(
  'plainroot-toolkit-model-internal',
  ['src/model_collection.cpp', 'src/model_focus.cpp'],
  dependencies: ui_dep,
  include_directories: include_directories('include'),
  gnu_symbol_visibility: 'hidden',
)

toolkit_library = library(
  'plainroot-toolkit',
  [
    'src/application.cpp',
    'src/accessibility.cpp',
    'src/application_about.cpp',
    'src/application_theme.cpp',
    'src/application_outputs.cpp',
    'src/application_tasks.cpp',
    'src/application_state.cpp',
    'src/application_clipboard.cpp',
    'src/tray_item.cpp',
    'src/app_bar.cpp',
    'src/model_table.cpp',
    'src/model_repeat.cpp',
    'src/navigation_host.cpp',
    'src/navigation_host_adaptive.cpp',
    'src/font_resolver.cpp',
    'src/events.cpp',
    'src/pointer_gestures.cpp',
    'src/shortcuts.cpp',
    'src/shortcut_keys.cpp',
    'src/window_api.cpp',
    'src/window_animation.cpp',
    'src/window_metrics.cpp',
    'src/layer_window_api.cpp',
    'src/layer_popup_api.cpp',
    'src/window_image.cpp',
    'src/window_snackbar.cpp',
    'src/window_clear_color.cpp',
    'src/window_dialog.cpp',
    'src/window_transient.cpp',
    'src/window_file_chooser.cpp',
    'src/window_file_chooser_portal.cpp',
    'src/window_about.cpp',
    'src/window_sheets.cpp',
    'src/window_renderer.cpp',
    'src/window_render_worker.cpp',
  ],
  dependencies: [ui_dep, render_dep, core_dep, wayland_dep, gfx_vulkan_dep,
                 vulkan_dep, settings_client_dep, state_dep, glib_dep, gio_dep,
                 xkbcommon_dep, fontconfig_dep, atk_dep, atk_bridge_dep, a11y_icu_dep,
                 toolkit_i18n_dep, toolkit_dl_dep],
  link_with: toolkit_model_internal,
  include_directories: include_directories('include'),
  cpp_args: ['-DPLAINROOT_TOOLKIT_VERSION="' + meson.project_version() + '"', '-DPLAINROOT_TOOLKIT_BUILD', '-fvisibility-inlines-hidden'],
  version: meson.project_version(),
  soversion: '0',
  gnu_symbol_visibility: 'hidden',
  link_args: ['-Wl,--version-script=' +
    (meson.current_source_dir() / 'plainroot-toolkit.map')],
  link_depends: files('plainroot-toolkit.map'),
  install: true,
)

install_headers(
  'include/plainroot/toolkit/toolkit.h',
  'include/plainroot/toolkit/model.h',
  subdir: 'plainroot/toolkit',
)

pkg = import('pkgconfig')
pkg.generate(
  toolkit_library,
  name: 'plainroot-toolkit',
  description: 'Application lifecycle, windows, input, and rendering for PlainrootDE',
  version: meson.project_version(),
  subdirs: '.',
  # Propagate Wayland at link time as toolkit's versioned Wayland references
  # must resolve for consumers using --no-undefined, including uninstalled
  # workspace builds.
  requires: ['plainroot-ui >= 0.54.0', 'plainroot-wayland >= 0.14.0'],
  requires_private: [
    'plainroot-gfx-vulkan >= 0.5.1',
    'plainroot-core >= 0.5.0',
    'plainroot-i18n >= 0.1.0',
    'vulkan >= 1.2',
    'xkbcommon',
    'fontconfig >= 2.13.0',
    'plainroot-settings-client >= 0.1.0',
    'plainroot-state >= 0.1.0',
    'glib-2.0 >= 2.66',
    'gio-2.0 >= 2.66',
    'atk >= 2.56',
    'atk-bridge-2.0 >= 2.56',
    'icu-uc',
  ],
)

file_preview_feature = get_option('file_preview')
if not file_preview_feature.disabled()
  file_preview_version = '0.6.1'
  preview_ui_dep = dependency('plainroot-ui', version: '>= 0.49.1', required: file_preview_feature)
  preview_png_dep = dependency('libpng', required: file_preview_feature)
  preview_image_dep = dependency('plainroot-image', version: '>= 0.5.0', required: file_preview_feature)
  preview_document_dep = dependency('plainroot-ui-mdviewer', version: '>= 0.3.1', required: file_preview_feature)
  preview_source_dep = dependency('plainroot-source', version: '>= 0.2.0', required: file_preview_feature)
  video_deps = [
    dependency('libavformat', required: file_preview_feature),
    dependency('libavcodec', required: file_preview_feature),
    dependency('libavutil', required: file_preview_feature),
    dependency('libswscale', required: file_preview_feature),
  ]
  video_deps_found = true
  foreach video_dep : video_deps
    video_deps_found = video_deps_found and video_dep.found()
  endforeach
  if preview_ui_dep.found() and preview_png_dep.found() and preview_image_dep.found() and preview_document_dep.found() and preview_source_dep.found() and video_deps_found
    preview_data_sources = files('src/file_preview/preview_data.cpp',
      'src/file_preview/image_preview.cpp', 'src/file_preview/video_preview.cpp')
    preview_data_deps = [gio_dep, core_dep, preview_image_dep, preview_source_dep] + video_deps
    preview_lib = library('plainroot-toolkit-file-preview',
      'src/file_preview/pane.cpp', 'src/file_preview/actions.cpp', 'src/file_preview/file_copy.cpp',
      'src/file_preview/bookmarks.cpp', 'src/file_preview/directory_watch.cpp',
      'src/file_preview/tile_images.cpp',
      'src/file_preview/thumbnail.cpp', preview_data_sources,
      dependencies: preview_data_deps + [preview_ui_dep, preview_document_dep, preview_png_dep],
      include_directories: include_directories('include'), link_with: toolkit_library,
      cpp_args: ['-DPLAINROOT_TOOLKIT_BUILD', '-fvisibility-inlines-hidden'],
      version: file_preview_version, soversion: '0', gnu_symbol_visibility: 'hidden', install: true)
    install_headers('include/plainroot/toolkit/file_preview.h', 'include/plainroot/toolkit/file_actions.h',
      'include/plainroot/toolkit/directory_watch.h', 'include/plainroot/toolkit/tile_images.h',
      'include/plainroot/toolkit/browser_navigation.hpp', 'include/plainroot/toolkit/file_bookmarks.h',
      subdir: 'plainroot/toolkit')
    pkg.generate(preview_lib, name: 'plainroot-toolkit-file-preview',
      description: 'Asynchronous local file preview pane for Toolkit applications',
      version: file_preview_version, requires: ['plainroot-toolkit >= 0.30.0', 'plainroot-ui >= 0.49.1'],
      requires_private: ['plainroot-ui-mdviewer >= 0.3.1'], subdirs: '.')
    preview_data_test = executable('file-preview-data-test', 'tests/file_preview_data_test.cpp',
      preview_data_sources, include_directories: include_directories('src'),
      dependencies: preview_data_deps, build_by_default: get_option('build_tests'))
    test('File preview content classification and bounds', preview_data_test, timeout: 10)
    ffmpeg = find_program('ffmpeg', required: false)
    if ffmpeg.found()
      test('File preview decodes and scales a video frame', preview_data_test,
        args: [ffmpeg.full_path()], timeout: 10)
    endif
    thumbnail_test = executable('thumbnail-test', 'tests/thumbnail_test.cpp',
      'src/file_preview/thumbnail.cpp', preview_data_sources, include_directories: include_directories('src'),
      dependencies: preview_data_deps + [preview_png_dep], build_by_default: get_option('build_tests'))
    test('Thumbnail cache validation and MIME icon theme selection', thumbnail_test)
    file_copy_test = executable('file-copy-test', 'tests/file_copy_test.cpp', 'src/file_preview/file_copy.cpp',
      include_directories: include_directories('src'), dependencies: gio_dep,
      build_by_default: get_option('build_tests'))
    test('File actions copy and paste without overwriting', file_copy_test, timeout: 10)
    file_bookmarks_test = executable('file-bookmarks-test', 'tests/file_bookmarks_test.cpp',
      include_directories: include_directories('include'), dependencies: [ui_dep, render_dep, glib_dep],
      link_with: preview_lib, build_by_default: get_option('build_tests'))
    test('GTK bookmark order, local paths, and read bounds', file_bookmarks_test)
    preview_image_test = executable('file-preview-image-test', 'tests/file_preview_image_test.cpp',
      'src/file_preview/image_preview.cpp', include_directories: include_directories('src'),
      build_by_default: get_option('build_tests'))
    test('File preview image scaling', preview_image_test)
    preview_pane_test = executable('file-preview-pane-test', 'tests/file_preview_pane_test.cpp',
      include_directories: include_directories('include'), dependencies: [ui_dep, render_dep, glib_dep],
      link_with: [preview_lib, toolkit_library], build_by_default: get_option('build_tests'))
    test('File preview rendering and selection lifecycle', preview_pane_test, timeout: 15)
  endif
endif

# Native C++ Canvas2D example. It uses only the Render recorder and the
# existing UI custom-render callback; it remains available when Lua is off.
toolkit_cpp_canvas_demo = executable(
  'plainroot-toolkit-cpp-canvas-demo',
  'examples/cpp_canvas_demo.cpp',
  dependencies: [ui_dep, render_dep, wayland_dep, gfx_vulkan_dep, vulkan_dep],
  include_directories: include_directories('include'),
  link_with: toolkit_library,
  install: false,
)

# Small C++ graph consumer. Graph owns scale/layout/hit-test math; Canvas2D
# records the theme-aware drawing commands and UI supplies the focusable host.
toolkit_graph_demo_feature = get_option('toolkit_graph_demo')
if not toolkit_graph_demo_feature.disabled()
  graph_dep = dependency('plainroot-graph', version: '>= 0.1.0',
                         required: toolkit_graph_demo_feature)
  if graph_dep.found()
    toolkit_graph_demo = executable(
      'plainroot-toolkit-graph-demo',
      'examples/graph_demo.cpp',
      dependencies: [ui_dep, render_dep, graph_dep, wayland_dep,
                     gfx_vulkan_dep, vulkan_dep],
      include_directories: include_directories('include'),
      link_with: toolkit_library,
      install: false,
    )
  endif
endif

toolkit_graph_view_feature = get_option('toolkit_graph_view')
if not toolkit_graph_view_feature.disabled()
  graph_view_graph_dep = dependency(
    'plainroot-graph', version: '>= 0.1.0',
    required: toolkit_graph_view_feature)
  graph_view_graph_lua_dep = dependency(
    'plainroot-graph-lua', version: '>= 0.1.0',
    required: toolkit_graph_view_feature)
  if graph_view_graph_dep.found() and graph_view_graph_lua_dep.found()
    toolkit_graph_view_library = shared_library(
      'plainroot-toolkit-graph-view',
      'src/graph_view.cpp',
      dependencies: [ui_dep, render_dep, graph_view_graph_dep,
                     graph_view_graph_lua_dep],
      include_directories: include_directories('include'),
      cpp_args: ['-DPLAINROOT_TOOLKIT_GRAPH_VIEW_BUILD',
                 '-fvisibility-inlines-hidden'],
      version: '0.1.0',
      soversion: '0',
      gnu_symbol_visibility: 'hidden',
      link_args: ['-Wl,--version-script=' +
        (meson.current_source_dir() / 'plainroot-toolkit-graph-view.map')],
      link_depends: files('plainroot-toolkit-graph-view.map'),
      install: true,
    )
    install_headers(
      'include/plainroot/toolkit_graph/graph_view.h',
      'include/plainroot/toolkit_graph/graph_view.hpp',
      subdir: 'plainroot/toolkit_graph',
    )
    pkg.generate(
      toolkit_graph_view_library,
      name: 'plainroot-toolkit-graph-view',
      description: 'Theme-aware interactive graph widgets for Toolkit apps',
      version: '0.1.0',
      subdirs: '.',
      requires: [
        'plainroot-ui >= 0.28.0',
        'plainroot-render >= 0.6.0',
        'plainroot-graph >= 0.1.0',
        'plainroot-graph-lua >= 0.1.0',
      ],
    )
    toolkit_graph_view_tests = executable(
      'plainroot-toolkit-graph-view-tests',
      'tests/graph_view_test.cpp',
      dependencies: [ui_dep, render_dep, graph_view_graph_dep,
                     graph_view_graph_lua_dep],
      link_with: toolkit_graph_view_library,
      include_directories: include_directories('include'),
      cpp_args: ['-DPLAINROOT_TOOLKIT_SOURCE_DIR="' +
                 meson.current_source_dir() + '"'],
      build_by_default: get_option('build_tests'),
    )
    test('Toolkit graph view contract', toolkit_graph_view_tests,
         timeout: 20)
  endif
endif

toolkit_lua_feature = get_option('toolkit_lua')
toolkit_lua_showcase_link_with = []
toolkit_lua_showcase_cpp_args = []
toolkit_lua_showcase_dependencies = []
toolkit_lua_showcase_sources = []
todo_domain_source = files('examples/todo_domain/task_domain.cpp')
if not toolkit_lua_feature.disabled()
  config_dep = dependency(
    'plainroot-config', version: '>= 0.3.0', required: toolkit_lua_feature)
  validation_dep = dependency(
    'plainroot-validation', version: '>= 0.1.0',
    required: toolkit_lua_feature)
  lua_ui_dep = dependency(
    'plainroot-ui', version: '>= 0.49.0', required: toolkit_lua_feature)
  if config_dep.found() and validation_dep.found() and lua_ui_dep.found()
    toolkit_lua_library = shared_library(
      'plainroot-toolkit-lua',
      ['src/lua_view.cpp', 'src/application_manifest.cpp',
       'src/application_manifest_views.cpp'],
      dependencies: [lua_ui_dep, config_dep, core_dep, state_dep, validation_dep],
      link_with: [toolkit_library, toolkit_model_internal],
      include_directories: include_directories('include'),
      cpp_args: ['-DPLAINROOT_TOOLKIT_LUA_BUILD', '-fvisibility-inlines-hidden'],
      version: '0.12.0',
      soversion: '0',
      gnu_symbol_visibility: 'hidden',
      link_args: ['-Wl,--version-script=' +
        (meson.current_source_dir() / 'plainroot-toolkit-lua.map')],
      link_depends: files('plainroot-toolkit-lua.map'),
      install: true,
    )

    install_headers(
      'include/plainroot/toolkit_lua/toolkit_lua.h',
      subdir: 'plainroot/toolkit_lua',
    )

    pkg.generate(
      toolkit_lua_library,
      name: 'plainroot-toolkit-lua',
      description: 'Declarative Lua views for PlainrootDE toolkit applications',
      version: '0.12.0',
      subdirs: '.',
      requires: [
        'plainroot-toolkit >= 0.22.21',
        'plainroot-ui >= 0.49.0',
        'plainroot-state >= 0.1.0',
      ],
      requires_private: ['plainroot-config >= 0.3.0',
                         'plainroot-core >= 0.12.0',
                         'plainroot-validation >= 0.1.0'],
    )

    toolkit_lua_showcase_link_with += [toolkit_lua_library]
    toolkit_lua_showcase_dependencies += [config_dep, validation_dep]
    toolkit_lua_showcase_sources += [
      'examples/showcase/lua_view_hot_reload.cpp',
    ]
    showcase_lua_view_path = meson.current_source_dir() / \
      'examples/lua_ui/settings.ui.lua'
    toolkit_lua_showcase_cpp_args += [
      '-DPLAINROOT_TOOLKIT_SHOWCASE_HAS_LUA_UI',
      '-DSHOWCASE_LUA_VIEW_PATH="' + showcase_lua_view_path + '"',
    ]
    install_data(
      'examples/lua_ui/settings.ui.lua',
      install_dir: get_option('datadir') / 'plainroot-toolkit/examples/lua_ui',
    )

    lua_todos_view_path = meson.current_source_dir() / \
      'examples/lua_todos/tasks.ui.lua'
    lua_todos_editor_view_path = meson.current_source_dir() / \
      'examples/lua_todos/task_editor.ui.lua'
    lua_todos_i18n_dep = dependency('plainroot-i18n', version: '>= 0.1.0')
    subdir('examples/lua_todos')

    toolkit_lua_state_tests = executable(
      'plainroot-toolkit-lua-state-tests',
      ['tests/lua_state_test.cpp', 'src/application_tasks.cpp',
       'tests/renderer_completion_test_stub.cpp'],
      cpp_args: ['-DPLAINROOT_TOOLKIT_LUA_TODOS_VIEW_PATH="' +
                 lua_todos_view_path + '"',
                 '-DPLAINROOT_TOOLKIT_LUA_TODOS_EDITOR_VIEW_PATH="' +
                 lua_todos_editor_view_path + '"',
                 '-DPLAINROOT_TOOLKIT_LUA_TODOS_MANIFEST_PATH="' +
                 (meson.current_source_dir() /
                  'examples/lua_todos/application.lua') + '"'],
      dependencies: [ui_dep, config_dep, state_dep, validation_dep, wayland_dep,
                     gfx_vulkan_dep, vulkan_dep, xkbcommon_dep, fontconfig_dep],
      include_directories: [include_directories('include'),
                            include_directories('src')],
      link_with: [toolkit_library, toolkit_lua_library],
      build_by_default: get_option('build_tests'),
    )
    test('Toolkit Lua state bindings', toolkit_lua_state_tests)
    toolkit_lua_chrome_tests = executable(
      'plainroot-toolkit-lua-chrome-tests',
      'tests/lua_chrome_test.cpp',
      dependencies: [ui_dep],
      include_directories: include_directories('include'),
      link_with: toolkit_lua_library,
      build_by_default: get_option('build_tests'),
    )
    test('Toolkit Lua app bar and action menus', toolkit_lua_chrome_tests,
      args: files('tests/lua_chrome.ui.lua'))
  endif
endif

toolkit_lua_canvas_feature = get_option('toolkit_lua_canvas')
if not toolkit_lua_canvas_feature.disabled()
  canvas_lua_dep = dependency(
    'plainroot-canvas-lua', version: '>= 0.2.0',
    required: toolkit_lua_canvas_feature)
  if canvas_lua_dep.found()
    toolkit_lua_canvas_library = shared_library(
      'plainroot-toolkit-lua-canvas',
      'src/lua_canvas_view.cpp',
      dependencies: [ui_dep, render_dep, canvas_lua_dep],
      include_directories: include_directories('include'),
      cpp_args: ['-DPLAINROOT_TOOLKIT_LUA_CANVAS_BUILD',
                 '-fvisibility-inlines-hidden'],
      version: '0.1.0',
      soversion: '0',
      gnu_symbol_visibility: 'hidden',
      link_args: ['-Wl,--version-script=' +
        (meson.current_source_dir() / 'plainroot-toolkit-lua-canvas.map')],
      link_depends: files('plainroot-toolkit-lua-canvas.map'),
      install: true,
    )
    install_headers(
      'include/plainroot/toolkit_lua/canvas_view.h',
      subdir: 'plainroot/toolkit_lua',
    )
    pkg.generate(
      toolkit_lua_canvas_library,
      name: 'plainroot-toolkit-lua-canvas',
      description: 'Canvas Lua custom-widget adapter for PlainrootDE',
      version: '0.1.0',
      subdirs: '.',
      requires: [
        'plainroot-ui >= 0.26.0',
        'plainroot-render >= 0.6.0',
        'plainroot-canvas-lua >= 0.2.0',
      ],
    )
    toolkit_lua_canvas_tests = executable(
      'plainroot-toolkit-lua-canvas-tests',
      'tests/lua_canvas_view_test.cpp',
      dependencies: [ui_dep, render_dep, canvas_lua_dep],
      link_with: toolkit_lua_canvas_library,
      include_directories: include_directories('include'),
      build_by_default: get_option('build_tests'),
    )
    test('Toolkit Lua Canvas adapter', toolkit_lua_canvas_tests)

    toolkit_canvas_demo = executable(
      'plainroot-toolkit-canvas-demo',
      'examples/canvas_demo/main.cpp',
      dependencies: [ui_dep, render_dep, wayland_dep, gfx_vulkan_dep,
                     vulkan_dep, canvas_lua_dep],
      link_with: [toolkit_library, toolkit_lua_canvas_library],
      include_directories: include_directories('include'),
      cpp_args: [
        '-DPLAINROOT_TOOLKIT_CANVAS_DEMO_STATIC_PATH="' +
          (meson.current_source_dir() /
           'examples/canvas_demo/static.lua') + '"',
        '-DPLAINROOT_TOOLKIT_CANVAS_DEMO_ANIMATED_PATH="' +
          (meson.current_source_dir() /
           'examples/canvas_demo/animated.lua') + '"',
      ],
    )
  endif
endif

shortcut_config_feature = get_option('shortcut_config')
shortcut_config_dep = dependency('plainroot-config', version: '>= 0.2.0',
  required: shortcut_config_feature)
if shortcut_config_dep.found()
  shortcut_config_lib = library('plainroot-toolkit-shortcut-config',
    'src/shortcut_config.cpp',
    dependencies: [ui_dep, core_dep, shortcut_config_dep],
    include_directories: include_directories('include'), link_with: toolkit_library,
    cpp_args: ['-DPLAINROOT_TOOLKIT_BUILD', '-fvisibility-inlines-hidden'],
    version: '0.1.0', soversion: '0', gnu_symbol_visibility: 'hidden', install: true)
  install_headers('include/plainroot/toolkit/shortcut_config.h', subdir: 'plainroot/toolkit')
  pkg.generate(shortcut_config_lib, name: 'plainroot-toolkit-shortcut-config',
    description: 'Optional Lua shortcut configuration for Plainroot Toolkit',
    version: '0.1.0', requires: ['plainroot-toolkit'], subdirs: '.')
  shortcut_config_test = executable('plainroot-toolkit-shortcut-config-test',
    'tests/shortcut_config_test.c', dependencies: ui_dep,
    include_directories: include_directories('include'), link_with: shortcut_config_lib,
    build_by_default: get_option('build_tests'))
  test('Toolkit shortcut configuration', shortcut_config_test)
endif

if get_option('build_showcase')
  if not shortcut_config_dep.found()
    error('Toolkit Showcase requires the optional shortcut_config companion')
  endif
  showcase_ui_dep = dependency('plainroot-ui', version: '>= 0.47.0')
  subdir('po')
  system_info_dep = dependency('plainroot-system-info', version: '>= 0.1.0')
  i18n_dep = dependency('plainroot-i18n', version: '>= 0.1.0')
  mdviewer_dep = dependency('plainroot-ui-mdviewer', version: '>= 0.1.0')
  showcase_validation_dep = dependency('plainroot-validation', version: '>= 0.1.0')
  threads_dep = dependency('threads')
  showcase_readme_path = meson.current_source_dir() / 'README.md'
  showcase_stylesheet_path = meson.current_source_dir() / \
    'examples/showcase/styles/showcase.css'
  showcase_readme_define = '-DSHOWCASE_TOOLKIT_README_PATH="' + showcase_readme_path + '"'
  showcase_stylesheet_define = '-DSHOWCASE_STYLESHEET_PATH="' + \
    showcase_stylesheet_path + '"'
  showcase_version_define = '-DSHOWCASE_TOOLKIT_VERSION="' + \
    meson.project_version() + '"'
  executable(
    'plainroot-toolkit-showcase',
    [
      'examples/showcase/main.cpp',
      'examples/showcase/demo_ui.cpp',
      'examples/showcase/demo_adaptive_content.cpp',
      'examples/showcase/demo_app_bar.cpp',
      'examples/showcase/demo_datetime.cpp',
      'examples/showcase/demo_cards.cpp',
      'examples/showcase/demo_dialogs.cpp',
      'examples/showcase/demo_sheets.cpp',
      'examples/showcase/demo_menus.cpp',
      'examples/showcase/demo_motion.cpp',
      'examples/showcase/demo_status.cpp',
      'examples/showcase/demo_range_media.cpp',
      'examples/showcase/demo_markdown.cpp',
      'examples/showcase/demo_system_info.cpp',
      'examples/showcase/demo_tree.cpp',
      'examples/showcase/demo_styling.cpp',
      'examples/showcase/demo_icons_buttons.cpp',
      'examples/showcase/system_info_poller.cpp',
      'examples/showcase/shortcut_bindings.cpp',
    ] + toolkit_lua_showcase_sources,
    include_directories: [include_directories('include')],
    cpp_args: [showcase_readme_define, showcase_stylesheet_define,
               showcase_version_define] +
      toolkit_lua_showcase_cpp_args,
    link_with: [toolkit_library, shortcut_config_lib] + toolkit_lua_showcase_link_with,
    dependencies: [showcase_ui_dep, mdviewer_dep, system_info_dep, core_dep, i18n_dep,
                   state_dep, showcase_validation_dep, threads_dep] +
      toolkit_lua_showcase_dependencies,
    install: false,
  )
  adaptive_content_tests = executable(
    'plainroot-toolkit-adaptive-content-tests',
    [
      'tests/adaptive_content_showcase_test.cpp',
      'examples/showcase/demo_adaptive_content.cpp',
    ],
    dependencies: [ui_dep, i18n_dep, gfx_vulkan_dep, wayland_dep],
    include_directories: [include_directories('include'),
                          include_directories('src')],
    link_with: toolkit_library,
    build_by_default: get_option('build_tests'),
  )
  test('Toolkit adaptive content Showcase', adaptive_content_tests)
  showcase_status_tests = executable(
    'plainroot-toolkit-showcase-status-tests',
    ['tests/showcase_status_test.cpp',
     'examples/showcase/demo_status.cpp'],
    dependencies: [ui_dep, i18n_dep],
    build_by_default: get_option('build_tests'),
  )
  test('Toolkit Showcase feedback status', showcase_status_tests)
  install_data(
    'examples/showcase/shortcuts.lua',
    install_dir: get_option('datadir') / 'plainroot-toolkit/examples/showcase',
  )
  subdir('examples/todos')
endif

shortcut_tests = executable(
  'plainroot-toolkit-shortcut-tests',
  ['tests/shortcuts_test.cpp', 'src/shortcuts.cpp', 'src/shortcut_keys.cpp'],
  dependencies: [ui_dep, wayland_dep, gfx_vulkan_dep, vulkan_dep,
                 xkbcommon_dep, fontconfig_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  build_by_default: get_option('build_tests'),
)
test('Toolkit shortcuts', shortcut_tests)

task_tests = executable(
  'plainroot-toolkit-task-tests',
  ['tests/tasks_test.cpp', 'src/application_tasks.cpp',
   'src/application_state.cpp', 'tests/renderer_completion_test_stub.cpp'],
  dependencies: [ui_dep, wayland_dep, gfx_vulkan_dep, vulkan_dep,
                 xkbcommon_dep, fontconfig_dep, state_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  build_by_default: get_option('build_tests'),
)
test('Toolkit posted tasks', task_tests)

app_bar_tests = executable(
  'plainroot-toolkit-app-bar-tests',
  'tests/app_bar_test.cpp',
  dependencies: [ui_dep, render_dep],
  include_directories: include_directories('include'),
  link_with: toolkit_library,
  build_by_default: get_option('build_tests'),
)
test('Toolkit app bar', app_bar_tests)

model_repeat_tests = executable(
  'plainroot-toolkit-model-repeat-tests',
  'tests/model_repeat_test.cpp',
  dependencies: ui_dep,
  include_directories: include_directories('include'),
  link_with: toolkit_library,
  build_by_default: get_option('build_tests'),
)
test('Toolkit native repeat collection lifecycle', model_repeat_tests)

navigation_host_tests = executable(
  'plainroot-toolkit-navigation-host-tests',
  ['tests/navigation_host_test.cpp', 'src/app_bar.cpp',
   'src/navigation_host.cpp', 'src/navigation_host_adaptive.cpp',
   'src/pointer_gestures.cpp', 'src/window_sheets.cpp'],
  dependencies: [ui_dep, render_dep, core_dep, wayland_dep, gfx_vulkan_dep,
                 vulkan_dep, settings_client_dep, state_dep,
                 xkbcommon_dep, fontconfig_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  build_by_default: get_option('build_tests'),
)
test('Toolkit navigation host', navigation_host_tests)

navigation_host_consumer_tests = executable(
  'plainroot-toolkit-navigation-host-consumer-tests',
  'tests/navigation_host_consumer_test.cpp',
  dependencies: [ui_dep, render_dep],
  include_directories: include_directories('include'),
  link_with: toolkit_library,
  build_by_default: get_option('build_tests'),
)
test('Toolkit navigation host public consumer',
     navigation_host_consumer_tests)

window_metrics_tests = executable(
  'plainroot-toolkit-window-metrics-tests',
  'tests/window_metrics_test.cpp',
  dependencies: [ui_dep, wayland_dep, gfx_vulkan_dep, vulkan_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  link_with: toolkit_library,
  build_by_default: get_option('build_tests'),
)
test('Toolkit adaptive content bounds', window_metrics_tests)

window_clear_color_tests = executable(
  'plainroot-toolkit-window-clear-color-tests',
  ['tests/window_clear_color_test.cpp', 'src/window_clear_color.cpp'],
  dependencies: [render_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  build_by_default: get_option('build_tests'),
)
test('Toolkit themed window clear color', window_clear_color_tests)

theme_context_tests = executable(
  'plainroot-toolkit-theme-context-tests',
  ['tests/theme_contexts_test.cpp', 'src/application_theme.cpp'],
  dependencies: [ui_dep, render_dep, core_dep, wayland_dep, gfx_vulkan_dep, settings_client_dep],
  include_directories: include_directories('include', 'src'),
  build_by_default: get_option('build_tests'),
)
test('Toolkit explicit and window-owned theme contexts', theme_context_tests)

window_event_tests = executable(
  'plainroot-toolkit-window-event-tests',
  ['tests/window_event_test.cpp', 'src/events.cpp', 'src/pointer_gestures.cpp', 'src/shortcut_keys.cpp',
   'src/shortcuts.cpp', 'src/window_render_worker.cpp', 'src/window_transient.cpp'],
  link_with: toolkit_model_internal,
  dependencies: [ui_dep, render_dep, core_dep, wayland_dep, gfx_vulkan_dep, vulkan_dep,
                 xkbcommon_dep, fontconfig_dep, settings_client_dep, state_dep,
                 glib_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  build_by_default: get_option('build_tests'),
)
test('Toolkit window events and shortcut dispatch', window_event_tests)

window_animation_tests = executable(
  'plainroot-toolkit-window-animation-tests',
  ['tests/window_animation_test.cpp', 'src/window_animation.cpp'],
  dependencies: [ui_dep, core_dep, wayland_dep, gfx_vulkan_dep, vulkan_dep,
                 settings_client_dep, state_dep, glib_dep, systemd_dep,
                 xkbcommon_dep, fontconfig_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  build_by_default: get_option('build_tests'),
)
test('Toolkit external animation scheduling', window_animation_tests)

window_snackbar_tests = executable(
  'plainroot-toolkit-window-snackbar-tests',
  ['tests/window_snackbar_test.cpp', 'src/window_snackbar.cpp'],
  dependencies: [ui_dep, core_dep, render_dep, wayland_dep, gfx_vulkan_dep,
                 vulkan_dep, settings_client_dep, state_dep, glib_dep,
                 systemd_dep, xkbcommon_dep, fontconfig_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  build_by_default: get_option('build_tests'),
)
test('Toolkit snackbar lifecycle', window_snackbar_tests)

file_chooser_portal_tests = executable(
  'plainroot-toolkit-file-chooser-portal-tests',
  ['tests/file_chooser_portal_test.cpp', 'src/window_file_chooser.cpp',
   'src/window_file_chooser_portal.cpp', 'src/events.cpp', 'src/pointer_gestures.cpp',
   'src/shortcut_keys.cpp', 'src/window_transient.cpp'],
  link_with: toolkit_model_internal,
  dependencies: [ui_dep, render_dep, core_dep, wayland_dep, gfx_vulkan_dep,
                 vulkan_dep, settings_client_dep, state_dep, glib_dep, gio_dep,
                 systemd_dep, xkbcommon_dep, fontconfig_dep],
  include_directories: [include_directories('include'),
                        include_directories('src')],
  build_by_default: get_option('build_tests'),
)
dbus_run_session = find_program('dbus-run-session')
toolkit_tray_item_test = executable(
  'plainroot-toolkit-tray-item-test',
  'tests/tray_item_test.cpp',
  dependencies: [gio_dep, ui_dep],
  link_with: toolkit_library,
  include_directories: include_directories('include'),
  build_by_default: get_option('build_tests'),
)
test('Toolkit tray item publication', dbus_run_session,
     args: ['--', toolkit_tray_item_test])

test('Toolkit file chooser portal lifecycle', dbus_run_session,
     args: ['--', file_chooser_portal_tests], timeout: 20,
     env: ['G_DEBUG=fatal-criticals'])
