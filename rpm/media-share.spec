Name:       media-share
Summary:    Media Share
Version:    0.0.1
Release:    1
License:    BSD-3-Clause
URL:        https://github.com/minhdangphuoc/Sailfish-Media-Share
Source0:    %{name}-%{version}.tar.bz2
Requires:   sailfishsilica-qt5 >= 0.10.9
Requires:   sailfish-components-pickers-qt5
Requires:   qt5-qtdeclarative-import-qtquick2plugin
Requires:   nemo-qml-plugin-dbus-qt5
Requires:   nemo-qml-plugin-notifications-qt5
Requires:   qt5-plugin-sqldriver-sqlite
BuildRequires:  cmake
BuildRequires:  pkgconfig(sailfishapp) >= 1.0.2
BuildRequires:  pkgconfig(Qt5Core)
BuildRequires:  pkgconfig(Qt5Gui)
BuildRequires:  pkgconfig(Qt5Qml)
BuildRequires:  pkgconfig(Qt5Quick)
BuildRequires:  pkgconfig(Qt5DBus)
BuildRequires:  pkgconfig(Qt5Network)
BuildRequires:  pkgconfig(Qt5Sql)
BuildRequires:  pkgconfig(Qt5Test)
# Qt 5.6 on SFOS 5.x links libcrypto.so.1.1. Link Quick Share against the same OpenSSL 1.1 so that
# only one libcrypto is loaded in the process (openssl-devel would give libcrypto.so.3, and the
# two would clash in the daemon). openssl1.1-devel and openssl-devel conflict; do not add both.
BuildRequires:  openssl1.1-devel
BuildRequires:  pkgconfig(nemonotifications-qt5)
BuildRequires:  pkgconfig(nemotransferengine-qt5)
BuildRequires:  qt5-qttools-linguist
BuildRequires:  desktop-file-utils

%description
Send and receive files with nearby devices over the local network.
Contains the Silica UI (media-share), the background daemon
(media-shared), its command line tools and the system share plugin.

%prep
%setup -q -n %{name}-%{version}

%build
mkdir -p build
cd build
cmake .. \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=%{_prefix}
make %{?_smp_mflags}

%install
rm -rf %{buildroot}
make -C build install DESTDIR=%{buildroot}
# Optional privileged helper: packaged separately by mediashare-bluetooth.spec.
rm -f %{buildroot}%{_bindir}/mediashare-btd %{buildroot}%{_libexecdir}/mediashare-btd/udhcpc-script
rmdir --ignore-fail-on-non-empty %{buildroot}%{_libexecdir}/mediashare-btd 2>/dev/null || true

# CLI test tool (no install rule in src/CMakeLists.txt)
install -D -m 755 build/src/mediashare-cli %{buildroot}%{_bindir}/mediashare-cli

# Daemon packaging fragments from src/daemon/packaging (D-Bus activation
# file, systemd user unit, firewall drop-in).
# mb2 (sfdk build) runs from a build directory below the source tree, rpmbuild from the source root.
SRC=.
[ -f src/daemon/packaging/org.mediashare.MediaShare.service ] || SRC=..
PKG=$SRC/src/daemon/packaging
install -D -m 644 $PKG/org.mediashare.MediaShare.service \
    %{buildroot}%{_datadir}/dbus-1/services/org.mediashare.MediaShare.service
install -D -m 644 $PKG/media-shared.service %{buildroot}/usr/lib/systemd/user/media-shared.service
install -D -m 644 $PKG/90-media-share.firewall.conf \
    %{buildroot}%{_sysconfdir}/connman/firewall.d/90-media-share.conf

desktop-file-validate %{buildroot}%{_datadir}/applications/media-share.desktop

%files
%defattr(-,root,root,-)
%{_bindir}/media-share
%{_bindir}/media-shared
%{_bindir}/mediashare-ctl
%{_bindir}/mediashare-cli
%{_datadir}/media-share
%{_datadir}/translations/media-share*.qm
%{_datadir}/applications/media-share.desktop
%{_datadir}/icons/hicolor/*/apps/media-share.*
%{_datadir}/dbus-1/services/org.mediashare.ui.service
%{_datadir}/dbus-1/services/org.mediashare.MediaShare.service
%{_libdir}/nemo-transferengine/plugins/sharing/libmediashareshareplugin.so
%{_datadir}/nemo-transferengine/plugins/sharing/MediaShareShare.qml
%{_sysconfdir}/sailjail/permissions/MediaShare.permission
/usr/lib/systemd/user/media-shared.service
%config(noreplace) %{_sysconfdir}/connman/firewall.d/90-media-share.conf
