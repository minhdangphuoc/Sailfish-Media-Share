# Keep the tested FIFO build installed

**Current retained driver:** owner-approved0018 disk update completed; target
SHA1c8a5e83… matches the already loaded/guarded-boot-verified candidate. Working0015
backup preserved. No reboot/reload/services/config change; Wi-Fi3/3. Newest
AirDrop programs remain installed with auto mode. The earlier persistence
limitation is resolved; stability/transfer remain experimental.
[Driver state and rollback](airdrop-driver-retained-20261113.md).

**Latest program update2026-11-13:** owner-approved hands-on update installed the
RF-preserving add-on509b3f78… and owlyd017b75af… with presence auto. Services idle,
Probe available on associated36, Wi-Fi3/3. Backup preserved.0018 remains temporary
in memory and0015 on disk; connected op6 is not retained across reboot. No new
radio/file test or stability claim. [Current installation and rollback](airdrop-hands-on-update-20261113.md).
The earlier permanent-install description below is historical.

Installed with owner approval, 2026-11-12, verified at 23:21–23:22 EET.
This supersedes the earlier MVP instruction to always restore the original file
after each experiment. Reboot still needs explicit owner approval.

The FIFO module is loaded and kept on disk; both installed programs match the
tested bundle, services are enabled/active, and normal router Wi-Fi passed 3/3.
Boot guard inactive/disabled with its next-boot hook removed; no captured kernel
assert/panic/symbol error. Standalone was inactive during installation checks.
Probe while router-associated correctly reports radio-busy/disconnect Wi-Fi.
Evidence: `scratchpad/out/awdl-fifo-permanent-20261112T211959Z`.

Install the already staged/tested FIFO module (SHA256
`7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c`)
and its bundled owlyd/add-on; retain existing service definitions and identity.
The old install-permanent.sh targets a different module and must not be used.
No rebuild, firmware change, live module reload or new radio test is needed.

One guarded reboot verifies loaded build ID
`c5cd31a688004719420b44f8d9b416d9eff8c208` and normal Wi-Fi. Install the tested
programs into /usr/bin only after that baseline. Preserve old programs/config
and module in a fresh root-only backup, verify new programs and another normal
Wi-Fi baseline, then use the guard's keep operation. Stop/disable its next-boot
hook so it cannot restore over the chosen installation on a future boot.
On userspace installation/check failure restore old programs/config and leave
the module rollback available. No standalone hold is part of these boot checks.

Persistent radio configuration:

```toml
backend = "mediatek"
station = "wlan0"
presence = "standalone"
channels = [44, 149, 6]
```

This selects the off-grid backend; it does not hold a channel until a session is
requested. AirDrop in this mode requires Wi-Fi on but disconnected. Normal router
Wi-Fi keeps working; AirDrop reports busy while associated. It is not automatic
switching between Fixed and standalone. Longer sessions, hardware unicast ACK and
file transfer remain unverified; observed evidence is in airdrop-kernel-awdl-adr.md.

Verified fresh backup:
`/opt/awdl-mvp/permanent-backup-20261112T211811Z`.
The original /opt/awdl-mvp/backup and off-device backups are retained too.
The controller was /tmp/install-awdl-fifo-permanent.py; its remote shell blocks
and Python syntax were checked before the approved execution. Module and program
hashes, loaded note and final service/config checks are saved in the evidence.

For an owner-approved rollback, replace BACKUP below with the recorded successful
install backup, run through the USB root connection from the observed runbook:

```sh
set -eu
b=/opt/awdl-mvp/permanent-backup-20261112T211811Z
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
test "$(sha256sum "$b/module.ko" | awk 'NR==1 {print $1}')" = b2fc2ab0f03b11ef66605222461529c87aa6fedee5887036674c949cb9f406f1
systemctl stop mediashare-airdropd.service owlyd.service
cp -p "$b/owlyd" /usr/bin/owlyd
cp -p "$b/mediashare-airdropd" /usr/bin/mediashare-airdropd
if test -e "$b/radio.toml"; then cp -p "$b/radio.toml" /etc/owly/radio.toml
else rm -f /etc/owly/radio.toml; fi
cp -p "$b/module.ko" "$m.restore"
mv -f "$m.restore" "$m"
sync
```

Then reboot only with owner approval; verify the original loaded note/hash,
services and normal Wi-Fi. Never unload/reload the module on a running phone.
