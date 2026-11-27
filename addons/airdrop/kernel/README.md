# gen4m INJECT_FRAME patch — raw 802.11 TX for AWDL

## Patch series status (2026-11-12)

This file describes patch 0001. The series is now 0001–0015:

- 0015: Round 1 idle-station standalone MVP. Only new
  vendor 94 op 5; existing op formats stay unchanged. See the patch header and
  `docs/airdrop-no-network-test-plan.md`. No AP, ACK, aggregation or scheduler.
  The first build passed observed broadcast TX/RX, but E3 was preempted by a
  queued scan. Current revision adds a bounded scan gap with TX admission;
  revised E3 recovered one scan and stopped cleanly; E4 confirmed Mac discovery
  but stopped at 16 s after consecutive scans. Original driver restored and
  verified after final reboot. See BUILD.md for hashes and the ADR for limits.
  Current workspace 0015 adds stock-FIFO reacquisition to avoid the race between
  consecutive scans. This newest module passed two observed 60 s sessions
  (10/9 grants), clean Stop and Wi-Fi recovery; repeat visibility was confirmed
  as JollaPhone2026. Final reboot restored and verified the original driver.
  Longer sessions, hardware ACK and file transfer remain untested.

- 0001–0010: injection, host RX export, firmware monitor on the associated channel. `BUILD.md`
  and `TEST-PLAN.md` record which of them were device-tested.
- 0011–0014: **UNTESTED ON DEVICE.** TX batch with a rate per frame, a monitor session the driver
  ends by itself, RX metadata and a ring lock, and a bounded off-channel visit. They add vendor
  subcommand 94 (`MTK_SUBCMD_AWDL_CTRL`, vendor data `[u8 op][payload]`):

  | op | Purpose | Patch |
  |---|---|---|
  | 1 | TX_BATCH: 1–16 × `[flags][rate][le16 len][frame]`; reply = frames queued | 0011 |
  | 2 | SESSION: `[enable][lease_s][rx_format][flags]` | 0012 (rx_format 2: 0013, flag bit 0: 0014) |
  | 3 | STATUS: reply = state bytes | 0012 |
  | 4 | OFFCHANNEL: `[channel][0][le16 dwell_ms]` | 0014 |

  Exact formats are in each patch header. Feasibility, evidence and open questions:
  `docs/airdrop-kernel-next.md`. Build and artifacts: `BUILD.md`. Device steps: `TEST-PLAN.md`.
- `tests/`: host test of the validators the patches add. It needs a patched source tree and a C
  compiler, nothing else.

Never load one of these modules on a running phone; use the guarded boot procedure.

`0001-gen4m-add-INJECT_FRAME-vendor-command.patch` adds one nl80211 vendor command to the
MediaTek gen4m Wi-Fi driver that transmits a caller-supplied raw 802.11 frame — including a
**DATA-type** frame — on the current operating channel. This is the one missing primitive for
AWDL (see docs/airdrop-awdl-driver-spec.md and docs/airdrop-plan.md Phase 2).

It is a thin wrapper over the driver's existing `_mtk_cfg80211_mgmt_tx_via_data_path()`: it copies
the frame verbatim into an skb flagged `ENUM_PKT_802_11_MGMT` (so the TX engine keeps the caller's
header instead of rebuilding it) and sends it through `kalHardStartXmit` (the data TX path). Being
an internal call, it bypasses the `cfg80211` core's management-only check that rejects data frames
on the normal `NL80211_CMD_FRAME` path (verified on-device: that path returns EINVAL for data).

## What it adds (3 files, +83 lines)
- `os/linux/include/gl_vendor.h`: `MTK_SUBCMD_INJECT_FRAME = 90` and the handler prototype.
- `os/linux/gl_vendor.c`: `mtk_cfg80211_vendor_inject_frame()` — validates (24..2048 bytes, driver
  ready, valid BSS), copies the frame, flags it, calls `kalHardStartXmit`.
- `os/linux/gl_init.c`: registers it in `mtk_wlan_vendor_ops` (OUI_MTK 0x000CE7, subcmd 90,
  `VENDOR_CMD_RAW_DATA`, needs wdev+netdev+running).

Source baseline: Jolla `jp2601-vendor_mediatek_kernel_modules`, branch `m5810_bsp`, commit 4f82616.
Applies clean (`git apply --check` passed on the pristine tree).

## Apply
```
cd connectivity/wlan/core/gen4m
git apply -p1 /path/to/0001-gen4m-add-INJECT_FRAME-vendor-command.patch
```

## Build + load (needs the kernel build kit and PHYSICAL access to the device)
Building needs the matching kernel headers / `.config` / `Module.symvers` for `6.12.38-4k`
(see docs/airdrop-kernel-source-request.md). After building `wlan_drv_gen4m_6858.ko`:
- Do this **at the device, not over Wi-Fi/ssh** — reloading the Wi-Fi module drops the connection.
- Module signing is not enforced (permissive SELinux, no lockdown, SIG_FORCE unset — verified), so
  an unsigned rebuilt module loads (taints the kernel).
- Never live-reload this driver; calibration can fail. Use the guarded boot
  and rollback procedure in TEST-PLAN.md with the owner present.

## Invoke (userspace)
`NL80211_CMD_VENDOR`, `NL80211_ATTR_VENDOR_ID = 0x000CE7`, `NL80211_ATTR_VENDOR_SUBCMD = 90`,
`NL80211_ATTR_VENDOR_DATA = <raw 802.11 frame bytes>` (header included; the RAW_DATA policy means
the frame is the vendor data as-is). Needs CAP_NET_ADMIN (root). The existing scratch tool `vq`
already sends this shape:
```
vq wlan0 ce7 5a <frame-hex>      # 0x5a = 90 = MTK_SUBCMD_INJECT_FRAME
```

## Test sequence (Phase 2 → the make-or-break Phase 3 gate)
1. **Phase 2 — management frame.** Inject an AWDL action frame (vendor-specific action,
   category 0x7f, OUI 00:17:f2) addressed to the AWDL multicast 00:25:00:ff:94:73. On a second
   machine with a monitor-mode adapter, confirm the frame is captured. Gate: it is received.
2. **Phase 3 — DATA frame (decisive).** Inject a DATA-type frame (frame_control type=data) to the
   same BSSID. Confirm the monitor machine receives it over the air.
   - **PASS** → the firmware transmits data frames; AWDL is achievable on this hardware. Proceed to
     the sniffer RX validation and the userspace AWDL stack (plan Phases 4–6).
   - **FAIL** (firmware drops/ignores the data frame) → AWDL is not achievable on this hardware;
     stop and keep the "Unavailable — no AWDL" stub. This is the one unknown the patch exists to
     answer.

## Notes
- Experimental, for the AWDL add-on only. Not part of the main Media Share package.
- The patch does not set the channel; inject while the STA is on the target channel, or pair with a
  channel-set/remain-on-channel step in the AWDL stack.
- Licence: the driver is BSD-2-Clause/GPL (file headers); this change inherits the file licences.
