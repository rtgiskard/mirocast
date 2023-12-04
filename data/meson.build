name = meson.project_name()

install_data('config.toml',
  rename: 'config.toml.sample',
  install_dir: join_paths(get_option('sysconfdir'), name))

## dbus policy to access wpas for wheel group
install_data('dbus_policy.conf',
  rename: name + '.conf',
  install_dir: join_paths(get_option('datadir'), 'dbus-1/system.d'))

dep_systemd = dependency('systemd', version: '>=230')
userunit_dir = dep_systemd.get_variable('systemduserunitdir')

install_data(
  sources: ['mirocast.service'],
  install_dir: userunit_dir
)

install_data(
  sources: ['mirocast-p2p.service'],
  install_dir: userunit_dir
)

install_data(
  sources: ['mirocast-mice.service'],
  install_dir: userunit_dir
)
