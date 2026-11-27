# AWDL on the Jolla Phone (MT6858 / gen4m): what the driver must add

For a driver/kernel developer. Goal: enable AWDL (Apple Wireless Direct Link) so a userspace
stack (OWL/owly) can do AirDrop with iPhones/iPads/Macs. Findings below are from on-device
tests and static analysis of `wlan_drv_gen4m_6858.ko` on kernel 6.12.38-4k, aarch64.
VERIFIED = observed on device / in the binary. UNKNOWN = not yet tested.

## Why AWDL does not work today

AWDL needs: (1) monitor RX of 802.11 frames, (2) raw TX of 802.11 frames incl. DATA type,
(3) channel hopping on the AWDL schedule (social ch 6/44/149), (4) a BLE advert trigger.

- (1) RX — VERIFIED: no standard monitor iftype (`iw phy` lists managed/AP/P2P-GO/P2P-client
  only, no monitor, no NAN in nl80211). But a firmware sniffer exists: `priv_driver_sniffer` /
  `wlanoidSetIcsSniffer` / `kalProcessRadiotap`, delivering radiotap frames to char device
  `/dev/fw_log_ics`. Capability present, not exposed as a monitor interface.
- (2) TX — VERIFIED:
  - Management/action frames (AWDL sync/election/discovery are action frames) pass the
    `cfg80211` core and reach the driver. A test NL80211_CMD_FRAME action frame returned
    ENOTCONN (needs remain_on_channel + peer context), not a type rejection.
  - DATA frames are rejected by the **cfg80211 core** `ieee80211_is_mgmt` check (NL80211_CMD_FRAME
    with a data frame → EINVAL, before the module runs). The **module does not gate frame type**:
    disassembly of `_mtk_cfg80211_mgmt_tx` shows it copies caller bytes straight into the TX
    firmware command with no `ieee80211_is_mgmt`/type check. So the block is the generic core,
    not this driver.
- (3) Channel hop — VERIFIED feasible: nl80211 `remain_on_channel`, `set_channel`,
  `frame`/`frame_wait_cancel` all supported.
- (4) BLE — VERIFIED feasible from userspace: BlueZ `LEAdvertisingManager1` on hci1.

Net: the single missing primitive is **raw DATA-frame TX (injection)**. It can only be added in
the kernel driver. The firmware's willingness to transmit a data-typed frame to an arbitrary
address on the operating/hopped channel is UNKNOWN and is the key risk.

## Requested driver changes (gen4m)

1. **Raw TX / injection.** Add one of:
   - monitor-mode injection (a monitor netdev whose TX path sends the caller's 802.11 frame
     verbatim), or
   - a vendor nl80211 subcommand `INJECT_FRAME(channel, dwell, frame_bytes)` that calls the
     existing internal frame-TX worker with the caller's bytes and no frame-type check
     (the worker already accepts arbitrary bytes — likely a thin wrapper). Must accept DATA
     frames, not only management.
2. **Monitor RX to userspace.** Either expose a real monitor iftype, or document/stabilise the
   ICS sniffer (`/dev/fw_log_ics`) as an API: set band/channel via the sniffer command, enable
   ICS logging, read radiotap+802.11 frames in real time. Needed to hear AWDL peers.
3. **Firmware confirmation.** Confirm the firmware will transmit a data-typed 802.11 frame to an
   arbitrary RA/BSSID on the current channel (AWDL data frames use BSSID 00:25:00:ff:94:73 and
   LLC/SNAP-encapsulated IPv6). This is the make-or-break unknown.
4. **Concurrent channel control.** Allow fast `set_channel`/remain_on_channel for the AWDL
   channel sequence without dropping the main STA association (AWDL coexists with infra Wi-Fi).

With 1-4, AWDL and AirDrop are implemented in **userspace** (no further driver work): port OWL
(seemoo-lab/owl) / owly (t4t5/owly, the owly-awdl crate) onto these primitives, then AirDrop
(mDNS `_airdrop._tcp`, HTTPS /Discover /Ask /Upload, cpio/gzip) on top.

## Proof-of-concept plan (to justify the driver work)

- PoC-RX: drive the ICS sniffer, capture a real iPhone/iPad (AirDrop "Everyone") AWDL action
  frames. Proves the radio can hear AWDL. (Blocked today only by the sniffer's private-command
  ABI — commands likely route via the nl80211 vendor `iw_cmd` subcmds 0x000CE7/0x2455/0x2456,
  not SIOCDEVPRIVATE; needs the gen4m source to confirm.)
- PoC-TX: minimal driver patch adding INJECT_FRAME; transmit an AWDL action frame; confirm a
  monitor-capable laptop (or an Apple device) receives it. Then repeat with a DATA frame. If the
  data frame is received over the air, AWDL is achievable on this hardware.

## What cannot be done

- No app-only / unprivileged path: injection needs a kernel driver change (root + module load).
- The `brcmfmac-awdl` work does not apply (that is Broadcom firmware; this is MediaTek).
- Contacts-Only AirDrop is out of scope (needs Apple-signed credentials).

## Inputs a developer needs

- The matching kernel build kit (headers, .config, Module.symvers for 6.12.38-4k) and the gen4m
  GPL source (see docs/airdrop-kernel-source-request.md).
- Ideally MediaTek firmware contact to answer the data-frame-TX question (item 3).
