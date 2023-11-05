#include <algorithm>

#include "wfd_vea.h"

/* MS-MICE: Vendor Extension Attribute */

WPSVendorExtention::WPSVendorExtention(const IEConfig * conf) {

	wscvea = 0x1049;   // it's a WSC vendor extension
	len    = 4;        // calc: 4 + sum_len(subs)
	oui    = 0x000137; // Wi-Fi Protected Setup (WPS) OUI

	if (conf) {
		subs.push_back(WfdSubElement::new_device_info(conf));
		subs.push_back(WfdSubElement::new_device_info_r2());
		subs.push_back(WfdSubElement::new_coupled_sink_status(conf->cp_state));
		subs.push_back(WfdSubElement::new_ext_caps());

		// TDLS related, not ready at the time
		for (auto mac : conf->bssids)
			subs.push_back(WfdSubElement::new_associated_bssid(mac));
		for (auto mac : conf->macaddrs)
			subs.push_back(WfdSubElement::new_alternative_macaddr(mac));

		// sort the sub elem by id, not neccessary, it's auto sorted on server side
		std::ranges::sort(
			subs, [](WfdSubElement * a, WfdSubElement * b) { return (a->id) <= (b->id); });

		for (auto el : subs)
			len += el->nbytes();
	}
}

WPSVendorExtention::~WPSVendorExtention() {
	for (auto el : subs)
		delete el;
}
