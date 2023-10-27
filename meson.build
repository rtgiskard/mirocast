project('mirocast', 'cpp', 'c',
  default_options: ['buildtype=debug', 'cpp_std=c++20'],
  version: 'v0.1', meson_version: '>=0.58')

conf = configuration_data()
conf.set('NAME', meson.project_name())
conf.set('VERSION', run_command(
  'git describe --long --tags'.split(),
  check: true).stdout().strip())

subdir('data/')
subdir('src/')

if get_option('test')
  subdir('test/')
endif
