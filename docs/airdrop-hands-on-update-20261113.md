# Hands-on AirDrop program update — installed2026-11-13

**Subsequent driver update approved and completed:**0018 now retained on disk,
matching the already loaded/boot-verified image. The earlier across-reboot
limitation described below is resolved. No reboot/reload/service restart was
needed; Wi-Fi3/3, backup preserved.
[Driver retention evidence and rollback](airdrop-driver-retained-20261113.md).

Owner explicitly requested the newest AirDrop implementation for manual use.
Installed from `/home/minhdang/Work/jolla-media-share/scratchpad/out/awdl-hands-on-update-20261113T135400Z`. This updates the AirDrop services used by the
existing Media Share app; root src/, ui/ and share-plugin/ were not changed.
No module installation, reboot, Wi-Fi toggle, AirDrop session or transfer was
performed during installation. An initial launcher invocation omitted its
required approval arguments and refused before any device mutation; the
corrected approved invocation completed normally.

New installed programs:

- `/usr/bin/owlyd`: `017b75afaccc9ab6041cc1fe1e6730aca18033ade83c27848261396c61afa8ce` (existing auto/cleanup candidate).
- `/usr/bin/mediashare-airdropd`: `509b3f78e9d24400a8691d54c7e1ae1a68b286a33fa1489108a4e157e17a00e5`
  (RF-preserving lifecycle plus automatic-standalone Probe correction).

`/etc/owly/radio.toml` now selects backend mediatek, station wlan0, presence auto,
channels44/149/6. Persistent drop-in
`/etc/systemd/system/mediashare-airdropd.service.d/awdl-station-rf.conf` sets
MEDIASHARE_AWDL_STATION_RF=1. Associated mode uses the tested36/80MHz RF profile;
disconnected auto mode delegates monitor ownership to the standalone backend.
Unsupported connected RF profiles fail closed; no legacy-monitor fallback.

14 add-on tests and a static AArch64 build passed; the follow-up Probe patch
replays exactly on the F1 source. Installed program/configuration hashes,
active/idle service state, roles inactive/no reader, unchanged driver identities,
and gateway3/3 at4.035/9.353/9.998ms passed. Connected Probe reports available=true,
associated=true, channel36, with the existing weak-channel advisory. No new
standalone hardware run or file transfer was performed on this pair.

## What remains experimental

F1 previously confirmed fresh connected discovery but stopped around26.5s under
the20ms timer diagnostic and showed peer churn. This update does not fix that
warning/continuity issue or establish stability. Manual file tests are owner-led.

Driver0018 remains loaded in memory; working FIFO0015 remains on disk, SHA256
7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c.0015 lacks
op6, so the initial app-only installation did not retain associated mode across
reboot. The subsequent owner-approved retention above resolves this. Automatic standalone mode retains its
compatible path. No driver persistence/reboot approval is inferred from the app
update request. Do not claim the new connected mode survives reboot yet.

Close/reopen Media Share to refresh its connection and cached availability. Start
AirDrop through the existing app when ready; no manual sniffer is needed for use.
Record direction, approximate time, connected/disconnected Wi-Fi state and the
visible error when reporting a problem. File sending/receiving and long sessions
are not claimed verified by this installation.

## Rollback files and procedure

Fresh backup `/opt/awdl-hands-on-update-20261113T135400Z/backup` contains the original two installed
programs and radio.toml; had-env/env.conf preserve any preceding environment
drop-in. The installation script restores them automatically on verification
failure; no rollback was needed. Earlier factory/kernel backups are unchanged.

For a separately owner-approved rollback over the established USB root shell,
finish transfers and stop AirDrop first. The following changes services/programs
but does not change the kernel or reboot:

```sh
set -eu
b=/opt/awdl-hands-on-update-20261113T135400Z/backup
envfile=/etc/systemd/system/mediashare-airdropd.service.d/awdl-station-rf.conf
systemctl stop mediashare-airdropd.service owlyd.service
cp -p "$b/owlyd" /usr/bin/owlyd.awdl-restore
mv -f /usr/bin/owlyd.awdl-restore /usr/bin/owlyd
cp -p "$b/mediashare-airdropd" /usr/bin/mediashare-airdropd.awdl-restore
mv -f /usr/bin/mediashare-airdropd.awdl-restore /usr/bin/mediashare-airdropd
cp -p "$b/radio.toml" /etc/owly/radio.toml
if test -e "$b/had-env"; then cp -p "$b/env.conf" "$envfile"; else rm -f "$envfile"; fi
systemctl daemon-reload
systemctl start owlyd.service mediashare-airdropd.service
systemctl is-active owlyd.service mediashare-airdropd.service
iw dev wlan0 link
ping -I wlan0 -c 3 -W 2 -w 10 192.168.31.1
```

Verify program hashes against original f0c28be5…/85dcfac7…, idle ownership and
normal Wi-Fi afterward. Never rmmod/insmod. Preserve installation/result logs.
