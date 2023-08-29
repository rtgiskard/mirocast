src = files([
  'args.cc',
  'config.cc',
  'dbus.cc',
  'handler.cc',
  'log.cc',
  'main.cc',
  'mdns.cc',
  'service.cc',
  'wfd_p2p.cc',

  'mdns/avahi_api_func.cc',
  'mdns/avahi_sdevent.cc',
  ])

deps = [
  dependency('fmt'),
  dependency('spdlog', version: '>=1.12',
    default_options: ['compile_library=true', 'tests=false']),
  dependency('tomlplusplus'),
  dependency('argparse'),
  dependency('glib-2.0', version: '>= 2.50'),
  dependency('libsystemd', version: '>=242'),
  dependency('libnm', version: '>=1.16.0'),
  dependency('gstreamer-1.0', fallback: 'gstreamer'),
  dependency('avahi-client'),
  ]

subdir('wfd')
deps += wfd_server_deps
link = [ wfd_server ]

exe = executable('mirocast',
  sources: src,
  dependencies: deps,
  link_with: link)

test('main', exe, args: ['dump'])
