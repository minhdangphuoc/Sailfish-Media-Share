# Daemon packaging fragments

These files are fragments for the main RPM spec (`rpm/media-share.spec`). Nothing here has
been installed or tested on a device.

The spec must install:

| Source | Destination |
|---|---|
| build output `media-shared` | `/usr/bin/media-shared` |
| build output `mediashare-ctl` | `/usr/bin/mediashare-ctl` (optional, handy for support) |
| `org.mediashare.MediaShare.service` | `/usr/share/dbus-1/services/org.mediashare.MediaShare.service` |
| `media-shared.service` | `/usr/lib/systemd/user/media-shared.service` |
| `90-media-share.firewall.conf` | `/etc/connman/firewall.d/90-media-share.conf` (UNVERIFIED, see below) |

`cmake --install` already installs the two binaries to `bin/`; set `CMAKE_INSTALL_PREFIX=/usr`.

Build requirements: `Qt5DBus`, `Qt5Sql` (plus the `libqsqlite` plugin at run time, part of
qt5-plugin-sqldriver-sqlite), `Qt5Network`, and optionally `nemonotifications-qt5-devel`
(Accept/Decline notification actions; without it the daemon falls back to
`org.freedesktop.Notifications`, which Lipstick handles without action buttons).
Run-time requires: `nemo-qml-plugin-notifications-qt5` (provides `libnemonotifications-qt5`).

## Activation

- D-Bus activation starts the daemon on the first call. `SystemdService=` hands the start
  to systemd, so the `media-shared.service` user unit must be installed too.
- The unit has `WantedBy=user-session.target` so receive mode "always" works after a reboot.
  `%post` may run `systemctl --user enable media-shared.service` (or `%systemd_user_post`) if
  that is wanted; a daemon with receive mode off or "app" and no UI exits after 60 s.
- Restart policy is `on-failure`: the idle exit has code 0 and must not restart.

## Firewall (UNVERIFIED)

`90-media-share.firewall.conf` allows LocalSend TCP+UDP 53317, Quick Share TCP 53318 and
mDNS UDP 5353, on `wlan0` only. The install path and file syntax for the connman drop-in
are an unverified assumption to be checked on a device (plan section 3.6, spike S1).
Fallback if connman ignores the drop-in: in `%post`, run
`iptables -I INPUT -i wlan0 -p tcp --dport 53317 -j ACCEPT` (and the other three rules) and
make them persistent in the way Sailfish does it; remove them in `%postun`.

## Sailjail

No profile is provided here. Per the plan the daemon runs unsandboxed unless spike S1 shows
multicast and the listening ports work inside Sailjail.

## Data

State lives in `~/.local/share/org.mediashare/media-share/`: `config.ini` (settings,
per-protocol switches), `history.sqlite`, the LocalSend certificate, and a
`tmp/` folder for text messages. `$MEDIASHARE_DATA_DIR` overrides the location (tests).
