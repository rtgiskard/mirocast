project('mirocast', 'cpp', version: '0.1',
  default_options: ['buildtype=debug', 'cpp_std=c++20'],
  meson_version: '>=0.56')

src = files([
  'src/args.cc',
  'src/config.cc',
  'src/log.cc',
  'src/main.cc',
  'src/utils.cc',
  ])

deps = [
  dependency('fmt'),
  dependency('spdlog', default_options: ['compile_library=true', 'tests=false']),
  dependency('tomlplusplus'),
  dependency('argparse'),
  ]

exe = executable('mirocast',
  sources: src,
  dependencies: deps)

if get_option('test')
  subdir('test')
endif

test('main', exe, args: ['dump'])
