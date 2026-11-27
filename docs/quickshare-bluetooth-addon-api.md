# Bluetooth connectable add-on API (system bus)

Why: Android opens the Quick Share Bluetooth link by paging our adapter. A phone adapter that is not
discoverable does not answer pages from unknown devices, and BlueZ refuses the `Discoverable` write
from the unprivileged user (`AuthFailed`). Measured 2026-11-20: a PC adapter got "Host is down" paging
the Jolla phone, while the same probe reached an Android phone. The privileged add-on keeps the adapter
connectable while Quick Share receives.

- Bus: **system**. Service `org.mediashare.Bluetooth`, object `/org/mediashare/Bluetooth`,
  interface `org.mediashare.Bluetooth1`. Binary `mediashare-btd`, runs as root.
- Property `ApiVersion` (u) = 4. Version 2 added `JoinWifi` and `LeaveWifi`. Version 3 added `OfferWifi` and `ReleaseWifiOffer`. Version 4: `JoinWifi` is frequency-directed (same signature). The Bluetooth methods are unchanged.
- `Probe() -> s`: JSON `{apiVersion, available, reasonCode, reasonText, adapter, discoverable, holders, offering}`.
  Read only, never changes the adapter.
- `AcquireConnectable()`: the caller (identified by its unique bus name) holds the adapter connectable.
  The first holder saves `Discoverable` and `DiscoverableTimeout`, sets the timeout to 0 and
  `Discoverable` to true. Calling it again is a no-op. Error `org.freedesktop.DBus.Error.Failed` with the reason
  when BlueZ refuses or there is no adapter.
- `ReleaseConnectable()`: drops the caller's hold. The last release restores the saved values.
- A hold also ends when the holder's bus connection closes (daemon crash or exit).
- The saved values are written to `/var/lib/mediashare-btd/previous-adapter-state` and restored on the
  next start, so a crash of the add-on itself does not leave the phone visible.

## Wi-Fi join lease (version 2)

Why: the Quick Share Wi-Fi upgrade must join the Android's Wi-Fi Direct group. connman answers
`SetProperty("Passphrase")`, `Connect()`, `Disconnect()` and `Remove()` on `net.connman.Service` with
`net.connman.Error.PermissionDenied` for an unprivileged caller (measured 2026-11-20 on the phone;
`Scan` and `GetServices` work). The root add-on does the join instead.

- `JoinWifi(s ssid, s passphrase, u frequencyMHz)`: the reply is sent when the join ends (the call
  needs a client timeout of 40 s; the add-on gives up after 37 s). Steps:
  1. Validation, before anything else: the SSID must be 1 to 32 bytes (UTF-8); the passphrase must be
     empty, 8 to 63 printable ASCII characters, or exactly 64 hex digits. Otherwise the call fails with
     "network name must be 1 to 32 bytes" or "invalid passphrase". The passphrase is never logged and
     nothing from the caller reaches a shell. The frequency is never rejected: a value outside 2412-2484
     and 5160-5885 MHz means unknown (0).
  2. Remember the connected Wi-Fi service (`Type` wifi, `State` online or ready).
  3. `GetInterface` of the station interface on wpa_supplicant, then directed active scans with
     `Interface.Scan({Type: active, SSIDs: [ssid], Channels: [(freq, 20), ...], AllowRoam: false})`,
     at most 9 channels each. First the offered channel alone (up to 8 scans, about 5 s), then the
     fallback batches in turn: 2412-2442, 2447-2472, for a 5 GHz or unknown frequency also 5180-5240 and
     5745-5825, then the offered channel again, cycling. A `Scan` rejected because another scan is
     running is retried after 300 ms. `ScanDone` ends a scan (2 s limit); `BSSAdded` tells whether
     wpa_supplicant saw the SSID.
  4. After each scan the connman service list is searched for `Name` == ssid. When wpa_supplicant saw the
     SSID but connman does not list it yet, wait up to 1 s, then up to 2 connman `Technology.Scan`
     nudges.
  5. Scanning stops after 27 s (the total stays 37 s). Then set `Passphrase` (skipped when empty),
     `Connect()` (right after the scan, inside wpa_supplicant's 5 s scan-result validity), wait for
     `State` ready or online (25 s). Error `org.freedesktop.DBus.Error.Failed` with a readable reason;
     on give-up: `network <ssid> not found (<n> directed scans, <f> MHz and the fallback channels)`.
  6. When wpa_supplicant's interface cannot be found the old connman procedure runs instead: `Scan()` up
     to 4 times, 2 s apart, until the service appears.
  Directed scans add no persistent state: no network is added to wpa_supplicant, connman is not
  reconfigured, nothing is saved. After a failed join the joined network is already forgotten; the
  previous one is reconnected, unless it is still connected (then no `Connect` is sent).
- `LeaveWifi()`: ends the caller's lease: `Disconnect()` and `Remove()` (forget) the joined service,
  then `Connect()` the remembered previous service. During a running `JoinWifi` it cancels it (that call
  fails with "join cancelled").
- One join at a time. A second `JoinWifi` while one is held or running fails. The lease belongs to the
  caller's unique bus name and also ends when that connection closes, or when the add-on exits
  (SIGTERM).
- The previous and joined service paths are written to `/var/lib/mediashare-btd/wifi-join-state`
  and undone on the next start, so a crash does not leave the network saved.
- Power save: once the join is up, the add-on switches client power save off on the station interface
  (`Ethernet.Interface` of the service, else `wlan0`) with `iw dev <if> set power_save off`, and
  restores the previous value on leave, before the previous network is reconnected. The previous value
  and the interface are kept in the state file for the crash repair. Reason: to avoid power save wake-up
  latency while the group carries data. No throughput throttle has been measured to come from power
  save (the 0.42 MB/s seen in an early run was bound by the receiving phone). A missing or failing `iw`
  is logged and does not fail the join. The offer lease (access point mode) is not affected.

Driver scan behaviour (MediaTek, measured 2026-11-20): while associated, a full scan is turned into a
partial one (full2partial) for about 60 s; a scan request of 10 or more channels is answered from the
driver's scan cache for about 7 s. Channel lists therefore stay at 9 or fewer. Never test `JoinWifi`
with the SSID of a saved network (a later leave would `Remove` it).

Client: `QuickShare::ConnmanJoiner` (`connmanjoiner.*`); `unavailableReason()` is empty only when the
helper answers `Probe` with `apiVersion` >= 2.

## Wi-Fi offer lease (version 3)

Why: when the Jolla phone receives over Bluetooth it is the bandwidth upgrade initiator and must offer a
Wi-Fi network for the data. wpa_supplicant on Sailfish has no P2P support in use, connman ignores `p2p*`
interfaces, and creating an interface and an access point needs root. The add-on therefore starts an
autonomous WPA2-PSK access point on its own virtual interface and offers it to the peer as WIFI_DIRECT
(a legacy client sees an ordinary access point named `DIRECT-xx-...`).

- `OfferWifi() -> (s ifname, s ssid, s passphrase, u frequencyMHz, s address)`. No arguments, so no caller
  supplied string reaches any command. The reply is delayed: the client timeout is 30 s, the add-on gives
  up after 25 s. On success the group is beaconing, `address` (always `192.168.49.1`) is set on `ifname`
  and DHCP runs. Errors are all `org.freedesktop.DBus.Error.Failed` with a readable text: "cannot identify
  the caller", "another Wi-Fi offer is active", "Wi-Fi is off (no wlan0 phy)", "<tool> is not installed",
  "cannot create p2p-ms0: ...", "wpa_supplicant CreateInterface failed: ...", "access point did not start
  (state ...)", "cannot set the address: ...", "cannot open the DHCP port: ...", "DHCP server did not
  start", "timed out starting the group", "offer cancelled". After any failure everything is already torn
  down.
- `ReleaseWifiOffer()`: ends the caller's lease (teardown). A no-op without one. During a running
  `OfferWifi` it cancels it ("offer cancelled").
- One offer at a time, independent of the join and connectable leases. The lease belongs to the caller's
  unique bus name and also ends when that connection closes, on SIGTERM/SIGINT, and after a crash (the
  repair at the next start).

Mechanism (the interface is named `p2p-ms0`; the name must start with `p2p` because connman's
`NetworkInterfaceBlacklist` contains `p2p`, any other name would be adopted by connman):

1. Remove leftovers (`/sys/class/net/p2p-ms0` exists: teardown first).
2. Read the phy from `/sys/class/net/wlan0/phy80211/name` (`^phy[0-9]+$`, else "Wi-Fi is off").
3. Generate the credentials: ssid `DIRECT-` + 2 random alphanumerics + `-MediaShare`, passphrase 16 hex
   characters from `/dev/urandom`. The passphrase is never logged.
4. Frequency: wlan0's current frequency when it is 2412..2472 or 5180/5200/5220/5240, else 2437.
5. Write the state file `/var/lib/mediashare-btd/wifi-offer-state` (interface, wpa_supplicant object path,
   firewall flag, udhcpd pid) before creating anything, and rewrite it after each later step.
6. `iw phy <phy> interface add p2p-ms0 type __p2pgo`.
7. wpa_supplicant `CreateInterface` (`Ifname` p2p-ms0, `Driver` nl80211).
8. `AddNetwork` (`mode` 2, `frequency`, `key_mgmt` WPA-PSK, `proto` RSN, CCMP) and `SelectNetwork`; poll
   `State` every 500 ms for up to 10 s until `completed`. If it does not complete and the frequency was
   not 2437: `RemoveAllNetworks` and retry once on 2437.
9. `ifconfig p2p-ms0 192.168.49.1 netmask 255.255.255.0 up` (after `completed`, the mode switch may reset
   the interface).
10. `iptables -I INPUT -i p2p-ms0 -p udp --dport 67 -j ACCEPT` (TCP above 1023 is already accepted by
    connman's chain).
11. A second `udhcpd -f` with `/var/lib/mediashare-btd/udhcpd-p2p.conf` (range 192.168.49.2 to .20, no router or
    DNS option, lease and pid files in the same directory). It is checked 500 ms after the start.
12. Reply with the result.

Teardown order (release, failure, repair): udhcpd (our process, or the pid from the state file or pid
file, killed only when `/proc/<pid>/cmdline` contains `udhcpd-p2p.conf`), the iptables rule (`-C` then
`-D`, up to 3 times, regardless of the flag), wpa_supplicant `RemoveInterface`, `iw dev p2p-ms0 del`, then
the state, conf, pid and lease files. The add-on never touches `p2p1`, `wlan0` (nor `p2p0`, except in the Wi-Fi Direct mode below) or the usb0 udhcpd
and `/etc/udhcpd.conf`. If wpa_supplicant was ever attached to `p2p0` or `p2p1` by mistake, the restore is
`iw dev p2pX set type __p2pcl`. The repair at start-up runs when the state file or `p2p-ms0` exists.

Packages: `iw`, `busybox-symlinks-dhcp` (udhcpd) and `iptables` (the add-on spec requires them).

### Wi-Fi Direct group owner (own wpa_supplicant)

Android joins a WIFI_DIRECT offer as a P2P client, and its wpa_supplicant skips any network without a P2P
IE. The access point above has none (the MediaTek driver drops extra vendor IEs in AP mode). The add-on
therefore ships its own wpa_supplicant built with P2P (hostap 2.12, BSD, configuration
`addons/bluetooth/p2p/wpa_supplicant.config`, installed as `/usr/libexec/mediashare-btd/wpa_supplicant`
and `wpa_cli`). When both binaries exist and `p2p0` has type `P2P-client`, `OfferWifi` uses them instead of
steps 3 and 6 to 8:

- Start a separate instance: `wpa_supplicant -i p2p0 -D nl80211 -c /var/lib/mediashare-btd/p2p-supplicant.conf
  -P .../p2p-supplicant.pid` (control directory `/run/mediashare-btd-p2p`, SSID postfix `-MediaShare`).
- `p2p_group_add freq=<frequency>` once `ping` answers; wpa_supplicant creates `p2p-p2p0-<n>` as P2P-GO.
  Poll its `status` for up to 10 s (`wpa_state=COMPLETED`, `mode=P2P GO`), retry once on 2437. The ssid,
  frequency and `p2p_get_passphrase` of the group are the offer's credentials (8 characters).
- Steps 9 to 12 then run on `p2p-p2p0-<n>`; the reply's `ifname` is that interface.

The state file gets two more lines (P2P flag, wpa_supplicant pid). Teardown: `p2p_group_remove`, stop the
instance (only a pid whose cmdline contains `p2p-supplicant.conf`), delete any leftover `p2p-p2p0-*`
(the system wpa_supplicant has no P2P, so only this instance creates them), set `p2p0` back to
`__p2pcl` (wpa_supplicant leaves it `managed`), remove the control directory, conf and pid file.
Verified on the MediaTek phone: the group's beacons carry the P2P IE (`dd .. 50 6f 9a 09`).

Client: `QuickShare::WifiGroupProvider` (`wifigroupprovider.*`). `unavailableReason()` is empty only when
the helper answers `Probe` with `apiVersion` >= 3. `offer()` makes the asynchronous `OfferWifi` call,
listens on the returned address and emits `ready(path)`; `stop()` closes the socket and calls
`ReleaseWifiOffer`.

Side effect to be aware of: while held, the phone is visible to other Bluetooth devices (that is what
makes it connectable). A connectable-only mode through the kernel management interface would avoid that
and is a possible refinement.

Access: the D-Bus policy lets any local user call the interface. Tightening to a polkit action like the
AirDrop add-on is possible; the lease and the restore on exit bound the effect.

Client: `QuickShare::BtConnectable` (`src/transports/quickshare/btconnectable.*`), used by
`QuickShareTransport` while receiving.
