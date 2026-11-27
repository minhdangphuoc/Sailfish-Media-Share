# Driver0018 retained for hands-on use

2026-11-13. Owner explicitly requested the driver update after the program update.
The already guarded-boot-verified0018 image is now retained at
`/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko`. Its SHA256 is
`1c8a5e830043fff5894b698790700c3b6b2a5a015d99f41e87fc5d088ef53225`, matching the
previously verified candidate and current loaded build ID
`bae9b11cac07f6097b3c090155b50cfa43e5a76e`.

Evidence: `/home/minhdang/Work/jolla-media-share/scratchpad/out/awdl-driver-keep-20261113T135843Z`.
Fresh working0015 backup: `/opt/awdl-driver-keep-20261113T135843Z/working0015.ko`, SHA256
`7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c`.
Backup hash was checked before the atomic disk replacement; final target hash
and unchanged loaded note were checked afterward. Existing module ownership/mode
were preserved. Rollback guard was verified inactive with no next-boot hook/keep
marker. Programs, radio configuration and service state remained unchanged.

No reboot, live reload, service restart, Wi-Fi toggle or AirDrop session was
performed. The identical driver had already passed its guarded boot; no new
post-retention reboot was performed or claimed. Normal router36 association and
gateway3/3 passed (7.316/9.710/133.074ms). The last reply is slower; this is not a
latency or stability PASS.

The [newest AirDrop programs](airdrop-hands-on-update-20261113.md) remain installed
with presence auto and RF-preserving opt-in. The earlier persistence limitation
from leaving0015 on disk is now resolved: the boot path points at0018. Connected
support remains limited to the tested36/80MHz profile and experimental; the F1
60s stability gate did not pass. Keeping the same driver on disk does not fix
peer churn, scan/context limitations or the timer warning. Manual use/testing
was requested by the owner; do not present it as completed transfer validation.

Historical test controllers that require disk0015 should now refuse. Update their
preflight and rollback assumptions before future separately approved experiments;
do not bypass their identity guards.

## Driver-only rollback

Requires owner authorization. It changes the next-boot disk driver only, not
the already loaded module. Do not live unload/reload. Over the established USB
root shell, after owner approval:

```sh
set -eu
b=/opt/awdl-driver-keep-20261113T135843Z
m=/lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko
test "$(sha256sum "$b/working0015.ko" | awk '{print $1}')" = 7ddcaaff695a2374e9a1e82a754a82e957b9f241107a7fe11a81b9c4ca1fc14c
cp -p "$b/working0015.ko" "$m.restore"
mv -f "$m.restore" "$m"
sync
sha256sum "$m"
```

A reboot into that restored image needs separate approval. Programs/configuration
have their own saved backup in the hands-on update document; associated op6 mode
requires0018, so reverting only the driver would make connected mode unavailable
with the RF-preserving setting. Original standalone mode/program restoration is
documented separately. Keep earlier factory and FIFO backups intact.
