# UNVERIFIED build. Separate OPTIONAL RPM for the privileged Bluetooth helper. It is never pulled in
# by the main media-share package: Quick Share reports "Bluetooth receive needs the add-on" when it
# is missing, and sending over Bluetooth works without it.

Name:       mediashare-bluetooth
Summary:    Optional Bluetooth helper for Media Share
Version:    0.0.1
Release:    1
# hostap (wpa_supplicant, wpa_cli) is BSD licensed, see hostap-COPYING.
License:    BSD-3-Clause
URL:        https://github.com/minhdangphuoc/Sailfish-Media-Share
Source0:    %{name}-%{version}.tar.bz2
# Own P2P-enabled wpa_supplicant for Wi-Fi Direct offers (https://w1.fi/releases/).
Source1:    wpa_supplicant-2.12.tar.gz
BuildRequires:  cmake
BuildRequires:  pkgconfig(Qt5Core)
BuildRequires:  pkgconfig(Qt5DBus)
BuildRequires:  libnl-devel
Requires:       bluez5
# Wi-Fi offer lease (API version 3): iw creates the interface, udhcpd serves it, iptables opens UDP 67.
Requires:       iw
Requires:       busybox-symlinks-dhcp
Requires:       iptables

%description
mediashare-btd keeps the Bluetooth adapter connectable while Quick Share is receiving, so that an
Android phone can open the Bluetooth link to this device. It is a lease based D-Bus service on the
system bus and restores the previous adapter state when the last holder goes away.

%prep
%setup -q -n %{name}-%{version} -a 1

%build
mkdir -p build
cd build
cmake ../addons/bluetooth -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=%{_prefix} \
    -DMEDIASHARE_HOSTAP_SOURCE=$PWD/../wpa_supplicant-2.12
make %{?_smp_mflags}

%install
make -C build install DESTDIR=%{buildroot}
PKG=addons/bluetooth/packaging
install -D -m 644 $PKG/mediashare-btd.service %{buildroot}%{_unitdir}/mediashare-btd.service
install -D -m 644 $PKG/org.mediashare.Bluetooth.service \
    %{buildroot}%{_datadir}/dbus-1/system-services/org.mediashare.Bluetooth.service
install -D -m 644 $PKG/org.mediashare.Bluetooth.conf \
    %{buildroot}%{_sysconfdir}/dbus-1/system.d/org.mediashare.Bluetooth.conf

%post
systemctl daemon-reload

%postun
systemctl daemon-reload

%files
%{_bindir}/mediashare-btd
%{_libexecdir}/mediashare-btd/udhcpc-script
%{_libexecdir}/mediashare-btd/wpa_supplicant
%{_libexecdir}/mediashare-btd/wpa_cli
%license %{_datadir}/licenses/mediashare-bluetooth/hostap-COPYING
%{_unitdir}/mediashare-btd.service
%{_datadir}/dbus-1/system-services/org.mediashare.Bluetooth.service
%{_sysconfdir}/dbus-1/system.d/org.mediashare.Bluetooth.conf

%changelog
# Omitted intentionally.
