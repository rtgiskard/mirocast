src = files([
  'args.cc',
  'config.cc',
  'log.cc',
  'main.cc',
  'utils.cc',
  'wfd_p2p.cc',
  'service.cc',
  ])

deps = [
  dependency('fmt'),
  dependency('spdlog', default_options: ['compile_library=true', 'tests=false']),
  dependency('tomlplusplus'),
  dependency('argparse'),
  dependency('glib-2.0', fallback: 'glib'),
  dependency('gstreamer-1.0', fallback: 'gstreamer'),
  dependency('libnm', version: '>=1.30.6'),
  dependency('avahi-client'),
  dependency('avahi-gobject'),
  dependency('gio-2.0', version: '>= 2.50'),
  ]

subdir('wfd')
deps += wfd_server_deps
link = [ wfd_server ]

exe = executable('mirocast',
  sources: src,
  dependencies: deps,
  link_with: link)

test('main', exe, args: ['dump'])
