#!/bin/bash

[ $(id -u) == 0 ] || {
	echo "require root privilege!"
	exit 2
}

env_opts() {
	rundir="/run/mirocast"
	conf_v4="${rundir}/dhcp_go.conf"
	lease_v4="${rundir}/dhcpd_v4.lease"
	fpid_v4="${rundir}/dhcpd_v4.pid"

	ip4_addr="10.201.10.1"
	ip4_mask="255.255.255.0"
	dns_fallback="114.114.114.114"
}

gen_dhcpd_conf() {
	ip4_net_prefix="${ip4_addr%.*}"
	cat - <<EOF
authoritative;

default-lease-time	3600;
max-lease-time		14400;

option routers				$ip4_addr;
option domain-name-servers	$ip4_addr, $dns_fallback;

subnet ${ip4_net_prefix}.0 netmask $ip4_mask {
	pool { range  ${ip4_net_prefix}.10  ${ip4_net_prefix}.50; }
}
EOF
}

dhcp_handle() {
	case "$1" in
	run)
		shift

		# kill existing dhcp server if exist
		[ -f "$fpid_v4" ] && pkill -F "$fpid_v4" && rm "$fpid_v4"

		# setup dirs
		mkdir -p "$rundir" && touch "$lease_v4"
		chown -R root:wheel "$rundir"

		# assign ip addr
		ip addr add dev "$1" ${ip4_addr}/24

		# generate config
		gen_dhcpd_conf >"${conf_v4}"

		# run dhcp server
		dhcpd -4 -group wheel -cf "$conf_v4" -lf "$lease_v4" -pf "$fpid_v4" "$@"
		;;
	stop)
		[ -f "$fpid_v4" ] && pkill -F "$fpid_v4" && rm "$fpid_v4"
		rm "$lease_v4" "$conf_v4"
		;;
	*)
		echo "args: run|stop ifname [dhcp_args]"
		exit 1
		;;
	esac
}

env_opts
dhcp_handle "$@"
