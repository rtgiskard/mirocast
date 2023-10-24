wfd_nd_sources = [
  'wfd-resolution.c',
  'wfd-audio-codec.c',
  'wfd-video-codec.c',
]

wfd_nd_deps = [
  dependency('gio-2.0', version: '>= 2.50'),
]

wfd_nd = static_library(
  'wfd_nd',
  wfd_nd_sources,
  dependencies: wfd_nd_deps,
)
