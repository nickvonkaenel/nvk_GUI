test_src = files([
  'api_test.cpp',
  'assert_context_test.cpp',
  'color_test.cpp',
  'compstr_test.cpp',
  'draw_batch_test.cpp',
  'draw_profile_test.cpp',
  'draw_stamp_test.cpp',
  'environment.cpp',
  'error_recovery_test.cpp',
  'event_mouse_test.cpp',
  'frame_snapshot_test.cpp',
  'function_test.cpp',
  'image_test.cpp',
  'imgui_upgrade_test.cpp',
  'native_region_test.cpp',
  'nine_slice_test.cpp',
  'opengl_texture_test.cpp',
  'resource_proxy_test.cpp',
  'resource_test.cpp',
  'test_input_test.cpp',
  'timer_rate_test.cpp',
  'types_test.cpp',
  'vernum_test.cpp',
  'window_rescue_test.cpp',
])

eel_dep   = dependency('EEL2')
gmock_dep = dependency('gmock_main')

tests = executable('tests', test_src,
  cpp_args: ['-DTEST_FONT_PATH="' + meson.project_source_root() + '/subprojects/imgui/imgui/misc/fonts/ProggyClean.ttf"'],
  dependencies: [common_dep, eel_dep, gmock_dep],
  link_whole: [src], build_by_default: false) # whole: image decoders self-register

test(meson.project_name(), tests,
  args: ['--gtest_color=yes'], protocol: 'gtest')
