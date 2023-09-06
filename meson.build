project('mirocast', 'cpp', 'c',
  default_options: ['buildtype=debug', 'cpp_std=c++20'],
  version: '0.1', meson_version: '>=0.56')

subdir('data/')
subdir('src/')

if get_option('test')
  subdir('test/')
endif
