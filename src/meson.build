src = [
  'args.cc',
  'config.cc',
  'log.cc',
  'utils_gio.cc',
  'utils_misc.cc',
  'main.cc',
  'mdns.cc',
  'service.cc',
  'dbus.cc',
  'wpas.cc',
  'wpas_p2p.cc',
  'wfd_ie.cc',
  'wfd_ve.cc',
  'wfd_p2p.cc',
  'wfd_peer.cc',
  'wfd_mice.cc',
  'wfd_rtsp.cc',
  'wfd_rtsp_stage.cc',
  'wfd_renderer.cc',
  ]

# processed on project setup only, update of input will trigger setup
const_vars = configure_file(
  input: 'const.h.in',
  output: 'const.h.vcs.in',
  configuration: {
    'NAME': meson.project_name(),
    'LIBEXEC_DIR': join_paths(get_option('prefix'), get_option('libexecdir')),
    })

# make sure it's up to date on every build
const_vcs = vcs_tag(
  command: 'git describe --long --tags'.split(),
  fallback: meson.project_version(),
  input: const_vars,
  output: 'const.h',
  replace_string: '<VERSION>')

src += const_vcs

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
  dependency('argparse', version: '>=3.0'),
  dependency('uuid'),
  dependency('gio-2.0', version: '>=2.50'),
  dependency('libnm', version: '>=1.16'),
  dependency('avahi-client'),
  dependency('avahi-glib'),
  dependency('gstreamer-1.0', version: '>=1.18'),
  dependency('gstreamer-plugins-base-1.0', version: '>=1.18'),
  dependency('gstreamer-rtsp-1.0', version: '>=1.18'),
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
