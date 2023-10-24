name = meson.project_name()

install_data('config.toml',
  install_dir: join_paths(get_option('sysconfdir'), name))

install_data('dbus_policy.conf',
  rename: name + '.conf',
  install_dir: join_paths(get_option('datadir'), 'dbus-1/system.d'))

dep_systemd = dependency('systemd', version: '>=230')
sysunit_dir = dep_systemd.get_variable('systemdsystemunitdir')

install_data(
  sources: ['mirocast.service'],
  install_dir: sysunit_dir
)
