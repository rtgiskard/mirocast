src = files([
  'args.cc',
  'config.cc',
  'dbus.cc',
  'log.cc',
  'main.cc',
  'mdns.cc',
  'service.cc',
  'wfd_p2p.cc',
  'wfd_mice.cc',
  'wfd_rtsp.cc',
  'wfd_rtsp_stage.cc',
  'wfd_renderer.cc',
  'wfd_types.cc',
  ])


# make sure it's up to date on every build
const_vcs = vcs_tag(
  command: 'git describe --long --tags'.split(),
  fallback: meson.project_version(),
  input: 'const.h.in',
  output: 'const.h.vcs',
  replace_string: '@VERSION@')

const_vars = configure_file(
  input: const_vcs[0].full_path(),
  output: 'const.h',
  configuration: {'NAME': meson.project_name()})

src += const_vars

deps = [
  dependency('fmt',
    version: '>=8.1.1',
    default_options: [
      'default_library=static',
      ]),
  dependency('spdlog',
    version: '>=1.12',
    default_options: [
      'compile_library=true',
      'default_library=static',
      'tests=false']),
  dependency('tomlplusplus',
    default_options: [
      'default_library=static']),
  dependency('argparse'),
  dependency('uuid'),
  dependency('gio-2.0', version: '>= 2.50'),
  dependency('libnm', version: '>=1.16.0'),
  dependency('avahi-client'),
  dependency('avahi-glib'),
  dependency('gstreamer-1.0'),
  dependency('gstreamer-plugins-base-1.0'),
  dependency('gstreamer-rtsp-1.0'),
  ]

subdir('wfd_nd')
deps += wfd_nd_deps
libs = [ wfd_nd ]

exe = executable('mirocast',
  sources: src,
  dependencies: deps,
  link_with: libs,
  install: true)

test('main', exe, args: ['dump'])
