# UNVERIFIED build. Separate OPTIONAL RPM for the privileged AirDrop add-on. It
# is never pulled in by the main media-share package: the app reports AirDrop as
# "unavailable (missing-addon)" when this is absent, so a plain device is
# unaffected. Install this only on a device prepared for AirDrop (patched driver
# + owlyd), with the owner present.
#
# Building needs a Rust toolchain in the build target and the owly sources pinned
# beside this crate (see README.md: owly is a pinned Source, not a live path dep,
# for release builds). The %build below assumes a vendored offline cargo tree.

Name:       mediashare-airdrop
Summary:    Optional AirDrop add-on for Media Share (experimental)
Version:    0.0.1
Release:    1
License:    BSD-3-Clause AND MIT
URL:        https://github.com/minhdangphuoc/Sailfish-Media-Share
Source0:    %{name}-%{version}.tar.bz2
# owly (MIT) pinned, vendored for an offline cargo build.
Source1:    owly-%{owly_commit}.tar.bz2
Source2:    vendor.tar.bz2

BuildRequires:  rust
BuildRequires:  cargo
BuildRequires:  pkgconfig(dbus-1)

# The radio owner. The add-on is useless without it.
Requires:       owly
Requires:       media-share
# Patched gen4m driver + Fixed-mode userspace are a device-prep step, not an RPM
# dependency; see README.md and docs/airdrop-app-implementation-handoff.md.

%description
The privileged session add-on (mediashare-airdropd) that lets Media Share send
and receive over AirDrop. It owns the radio session lifecycle by leasing the
radio from owlyd and running the owly AirDrop protocol stack. Off by default and
marked experimental in the app. Hardware support must be confirmed on device.

%prep
%setup -q -n %{name}-%{version}
# unpack pinned owly + vendored crates next to the daemon crate (layout per README)

%build
cd addons/airdrop/airdropd
# Offline, reproducible: deny network, use the vendored tree.
export CARGO_HOME=%{_builddir}/cargo
cargo build --release --offline

%install
install -D -m 0755 addons/airdrop/airdropd/target/release/mediashare-airdropd \
    %{buildroot}%{_bindir}/mediashare-airdropd
install -D -m 0644 addons/airdrop/packaging/mediashare-airdropd.service \
    %{buildroot}%{_unitdir}/mediashare-airdropd.service
install -D -m 0644 addons/airdrop/packaging/dbus-1/org.mediashare.AirDrop.service \
    %{buildroot}%{_datadir}/dbus-1/system-services/org.mediashare.AirDrop.service
install -D -m 0644 addons/airdrop/packaging/dbus-1/org.mediashare.AirDrop.conf \
    %{buildroot}%{_sysconfdir}/dbus-1/system.d/org.mediashare.AirDrop.conf
install -D -m 0644 addons/airdrop/packaging/polkit-1/org.mediashare.airdrop.policy \
    %{buildroot}%{_datadir}/polkit-1/actions/org.mediashare.airdrop.policy
install -D -m 0644 addons/airdrop/packaging/firewall.d/90-mediashare-airdrop-tcp-firewall.conf \
    %{buildroot}%{_sysconfdir}/connman/firewall.d/90-mediashare-airdrop-tcp-firewall.conf
install -D -m 0644 addons/airdrop/packaging/firewall.d/91-mediashare-airdrop-mdns-firewall.conf \
    %{buildroot}%{_sysconfdir}/connman/firewall.d/91-mediashare-airdrop-mdns-firewall.conf

%post
systemctl daemon-reload
systemctl enable mediashare-airdropd.service >/dev/null 2>&1 || :

%preun
if [ "$1" = 0 ]; then
    systemctl disable --now mediashare-airdropd.service >/dev/null 2>&1 || :
fi

%postun
systemctl daemon-reload

%files
%{_bindir}/mediashare-airdropd
%{_unitdir}/mediashare-airdropd.service
%{_datadir}/dbus-1/system-services/org.mediashare.AirDrop.service
%{_sysconfdir}/dbus-1/system.d/org.mediashare.AirDrop.conf
%{_datadir}/polkit-1/actions/org.mediashare.airdrop.policy
%{_sysconfdir}/connman/firewall.d/90-mediashare-airdrop-tcp-firewall.conf
%{_sysconfdir}/connman/firewall.d/91-mediashare-airdrop-mdns-firewall.conf

%changelog
# Omitted intentionally.
