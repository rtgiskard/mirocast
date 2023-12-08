project('mirocast', 'cpp', 'c',
  default_options: ['buildtype=debug', 'cpp_std=c++20'],
  version: 'v0.2', meson_version: '>=0.58')

subdir('data/')
subdir('src/')
subdir('tools/')

if get_option('test')
  subdir('test/')
endif
