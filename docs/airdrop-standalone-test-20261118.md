# Standalone (no router) AirDrop on the installed stack — 18 November 2026

**Result: not started.** The single approved attempt did not reach a standalone session. The
phone left the router, but connman reconnected it to the same network about 3.4 s later, and
the driver correctly refused the standalone hold on all three channels while the station was
scanning and then connected. No AWDL frames were sent or received. The phone is back on the
router and fully restored (see "Phone state after the test").

Standalone AirDrop has not been tested in this round. Nothing here says that standalone works
or is stable.

## What the installed stack supports when disconnected (read-only analysis)

Installed: driver 0032 (Build ID `6051cbac…`), `/usr/bin/owlyd` `017b75af…`,
`/usr/bin/mediashare-airdropd` `3122a9d5…` with `MEDIASHARE_AWDL_STATION_RF=1`,
`/etc/owly/radio.toml` `presence = "auto"`, `channels = [44, 149, 6]`.

- **Kernel 0032.** Op 6 (station RF role) and the old op 2 / vendor 93 monitor still require
  a connected station (`awdl_monitor_fill`, `wlanoidAwdlLinkCheck`, `awdl_watchdog` in
  `os/linux/gl_vendor.c`). Standalone does not use them. It uses op 5 (`awdl_st_ctrl` →
  `wlanoidAwdlStandalone`), which is still in 0032 and does not require an association. It
  refuses only when op 2 or op 6 is active (`-EBUSY`), when no ICS reader exists (`-EAGAIN`),
  or when `awdlStAdmit` fails (`-EBUSY`). `awdlStAdmit` requires the station **not connected,
  AIS state IDLE, no pending AIS request, no join timer, no channel request**.
  Before the test, op 5 and op 6 were both idle.
- **owlyd (auto).** When disconnected, Probe reports `presence: standalone`, `associated:
  false`, `channel: 44` (seen on the phone). Startup tries 44, 149 and 6, retrying `EBUSY`
  for up to 5 s.
- **Add-on.** With `presence: standalone` the add-on reports `available: true` (seen on the
  phone). owlyd returns a link with `managed_monitor = true`, so the add-on does not send the
  op 6 RF command. `MEDIASHARE_AWDL_STATION_RF=1` does not block standalone.
- The A3 controller (`run-awdl-auto-standalone-test.py` / `run-awdl-auto-cleanup-test.py`) is
  out of date for this stack. It expects the 0015-era module hash `7ddcaaff…`, stages a bundle
  under `/opt/awdl-auto-start-retry` and swaps the service binaries. Staging is not allowed
  for this test, so the controller was not used. Instead, a small detached phone-side script
  drove the installed programs directly:
  `addons/airdrop/tools/awdl-standalone-once.sh`. It disconnects through connman, calls
  add-on Start, samples for 60 s, then stops. Its cleanup always runs: it stops the add-on,
  checks op 5 and op 6, reconnects the same connman service, and checks association,
  gateway, services and the kernel.

## What happened (16:52:14–16:52:27 UTC)

Evidence: `scratchpad/out/awdl-standalone-20261118T165214Z/` (`session.log`,
`journal-dmesg.txt`, the script).

```
16:52:14.187 wpa_supplicant: CTRL-EVENT-DISCONNECTED ... reason=3 locally_generated=1   (connman Service.Disconnect)
[2962.4876] aisFsmSteps: [DISCONNECTING] -> [IDLE]
[2962.5002] aisFsmSteps: [IDLE] -> [SCAN]          (full scan requested right after the disconnect)
OWLY_PROBE  presence=standalone associated=false channel=44
ADDON_PROBE available=true station.associated=false channel=44 channelQuality=good
16:52:17    add-on Start
[2965.5504] aisFsmSteps: [SCAN] -> [IDLE]
[2965.5613] wlanoidSetConnect: CONN_START ... bssid_hint=28:d1:..:a8 freq=5180   (automatic reconnect)
16:52:17.389 wpa_supplicant: CTRL-EVENT-CONNECTED - Connection to 28:d1:27:5a:70:a8 completed
16:52:22.309 owlyd: Channel 44 startup failed: Resource busy (os error 16)
16:52:22.394 owlyd: Channel 149 startup failed: Resource busy (os error 16)
16:52:22.473 owlyd: Channel 6 startup failed: Resource busy (os error 16)
start_rc=1  "Couldn't start AWDL: Resource busy (os error 16)"
```

- Channel hold: **no**. Op 5 stayed idle (`1c 00 03 00 01 00`) and the hold was never
  granted. `awdlStAdmit` refused because the AIS was in SCAN and then CONNECTED.
- awdl0: owlyd created awdl0 for a moment (connman logged `awdl0 no DEVTYPE` at 16:52:17 and
  16:52:22), then removed it after startup failed. awdl0 was absent after cleanup.
- AWDL TX: **none**. The session never started, so no frames were injected.
- AWDL RX (`rx_action`): **none**. There was no session and no STATS lines.
- No Apple device was operated by the automation.
- Kernel: no BUG, panic or firmware assert since the start of the test.

## Cause

`net.connman.Service.Disconnect` does not keep this phone disconnected. connman (with
wpa_supplicant) scans at once and reconnects the saved network, which is favourite,
auto-connect and in range, within about 3.4 s. Every standalone start then hits the
driver's admission check, which is correct to refuse while the station is scanning or
connected. **This is not a kernel or add-on defect. The kernel already supports standalone
while disconnected; no 0033 driver patch is needed.** The 12 November A3 preflight refusal
("phone was associated on router ch36 despite readiness reply") is probably the same
behaviour.

## Smallest change to get a real standalone attempt (not run)

Keep Wi-Fi management from reconnecting during the session. Two options:

1. **Owner disconnects in Settings, with Wi-Fi left on and Settings closed.** This is how the
   13 November A3 run stayed disconnected for 60 s. It needs the owner and no new code. I then
   run the same script without its own disconnect.
2. **Automation pauses auto-connect for the session.** Over USB: `SetProperty("AutoConnect",
   false)` on the CatchMelfYouCan service, then `Disconnect`. Cleanup sets `AutoConnect` back
   to `true` before `Connect`. This changes a saved connman setting for the length of the
   session, so it needs the owner's approval. This is also the "pause Wi-Fi management" step
   the product design already expects (docs/airdrop-no-network-mode.md, section 4).

**Recommendation: option 2.** It is a two-line script change, it needs no owner action at the
phone, and the cleanup restores the setting before reconnecting.

## Rerun with auto-connect paused: prepared, not run

`addons/airdrop/tools/awdl-standalone-once.sh` now does the following:

- Before disconnecting, it records the service's original `AutoConnect` value and sets it to
  `false`. The cleanup (EXIT, HUP, TERM, INT or PIPE trap) puts back exactly that value before
  it calls `Connect`.
- It waits 5 s after disconnecting.
- It saves owlyd's STATS, peer and channel lines.

The script passes a shell syntax check. The phone was not touched for this rerun because the
launch was refused at the PC's permission check: changing a saved connman setting needs the
owner's own approval. The phone state below is unchanged.

## Phone state after the test

Reconnected and verified by the cleanup (16:52:23–27 UTC). Wi-Fi had already reconnected on
its own, so the cleanup's own `Connect` call returned "Already connected".

- `wlan0` connected to 28:d1:27:5a:70:a8, SSID CatchMelfYouCan, 5180 MHz (channel 36);
  connman service `online`.
- Gateway 192.168.31.1: 3/3 pings, 10–14 ms.
- `owlyd` and `mediashare-airdropd` active. owly radio `idle`, add-on `idle`.
- Op 5 idle, op 6 inactive, awdl0 absent.
- Driver, programs and `radio.toml` unchanged. Nothing was installed or staged, and there was
  no reboot or module reload. The only file left on the phone is the session log
  `/tmp/awdl-standalone-20261118.log` (tmpfs).
