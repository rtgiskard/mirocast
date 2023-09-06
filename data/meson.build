name = meson.project_name()

install_data('config.toml',
  install_dir: join_paths(get_option('sysconfdir'), name))

install_data('dbus_policy.conf',
  rename: name + '.conf',
  install_dir: join_paths(get_option('datadir'), 'dbus-1/system.d'))
