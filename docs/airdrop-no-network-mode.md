# AirDrop with no network: standalone AWDL on the Jolla phone

Prepared 2026-11-12. **Research and design only. Nothing here was run on the phone.** No module
was built, loaded or installed for this document. Driver line numbers refer to the patched tree
`~/Work/airdrop-work/buildenv/kernel-next/gen4m` (patches 0001–0014 applied); owly line numbers
to `~/Work/airdrop-work/owly` (patches 0001–0018 applied).

Evidence labels used throughout:

- **[SRC]** read in the driver or owly source (file:function:line given).
- **[DOC]** a result already recorded in this repository's docs (earlier device tests).
- **[INF]** inferred from source or docs; plausible, not observed.
- **[DEV]** unknown until a device experiment; the experiment is named.

Related: [airdrop-kernel-awdl-adr.md](airdrop-kernel-awdl-adr.md) ranks carriers for a wider
goal (speed, concurrency). This document covers the no-network case only and differs from the
ADR in one point, explained in "Relation to the ADR" at the end.

## Summary

**Verdict: probably feasible with one small kernel patch and matching user-space work; not
feasible with user space alone on the module installed today. Three firmware behaviours decide
it and none of them is known yet.**

Why "probably feasible":

- Nothing in the firmware command set that AirDrop uses refers to an access point. The monitor
  command carries only band, channel and hardware band [SRC]. Injection needs only a valid BSS
  index [SRC]. The requirement "station connected on that channel" is a guard in our own patches
  (0007, 0010, 0012) and in the owly backend, added because the association was the only
  channel source we had tested.
- The stock driver can already put the *disconnected* station on a chosen channel: a
  remain-on-channel request is accepted in the idle state, activates the station BSS with its
  own MAC address in the firmware and holds a channel grant [SRC]. The driver treats "transmit
  a management frame on the held channel" as a normal case (mgmt/ais_fsm.c:8543–8571).
- The driver also runs a hotspot (AP) and Wi-Fi Direct group owner, both of which hold a channel
  and an own MAC address without any infrastructure association [SRC]. Upstream owly does
  exactly this on laptops ("exclusive" mode: ad-hoc cell or hidden AP) [prior art].

Why "not with user space alone today": the monitor command (vendor 93, and SESSION in 94) is
refused with `-EINVAL` unless the station BSS is connected (`awdl_monitor_fill`,
os/linux/gl_vendor.c:1300–1311) [SRC], and the session watchdog ends a session whose station is
not associated on the monitored channel (gl_vendor.c:1249–1265, 1440–1451) [SRC]. Without the
monitor command the host has only ever received complete AWDL frames during scans [DOC].

The three unknowns, all [DEV]:

1. Does the firmware monitor deliver frames on a channel when no BSS is connected there?
2. Does a frame injected on an activated but unconnected BSS go out on that channel?
3. Does the firmware ACK unicast frames addressed to that BSS's MAC address (needed for Apple
   devices to send to the phone at a usable rate)?

**Recommended path:**

1. Run the cheap experiments E0–E4 (section 6) on the installed module. They use stock driver
   paths and existing tools, and answer unknown 2 and part of unknown 1 without a new build.
2. Build kernel patch 0015 (section 5.4): a "standalone session" that holds channel 44 with the
   station's own BSS while it is not connected, and enables the monitor there. Same MAC address
   and same TX/RX code paths as today.
3. If the station-role hold fails (no continuous channel, or no ACK), switch the same patch to
   an own AP BSS (hidden hotspot on 44), which is the ADR's first choice.
4. User space: a `standalone` presence in the MediaTek backend, a real `recover()`, add-on
   Probe reporting "available, Wi-Fi networks will be paused", and the app wording.

**Default channel 44**, then 149, then 6. Expected speed: unknown; by slot count it should be
close to "phone on a channel-44 router, Apple device on a different router", which is better
than today's channel-149 case and worse than both devices on the same channel-44 router.

**First experiment to run:** E0 (read-only inventory), then E2: with Wi-Fi on but disconnected,
hold 5220 MHz for 5 s with `iw dev wlan0 offchannel 5220 5000` and send one public action frame
with the existing `nlframe` tool while a Mac sniffs channel 44. It uses only stock driver code
and tells whether the disconnected station can be put on 44 and transmit there.

## 1. What needs the association today

| Item | Where the dependency is | Kind | Evidence |
|---|---|---|---|
| Channel source | owly backend reads the connected BSS frequency and refuses without one: `station_frequency` (mediatek.rs:400–421), `start_node` waits 15 s then fails with "Fixed mode requires a connected … channel" (mediatek.rs:462–481), `radio_for` (442–460). A supervisor ends the session when the frequency changes (331–347). | User-space policy | [SRC] |
| Channel in the firmware | The radio is on the AP's channel because the station BSS is connected there. No AirDrop code tunes the radio. | Side effect of the association | [SRC] |
| BSS for TX | `inject_raw` takes the BSS index of the netdev the command was sent on and only checks `IS_BSS_INDEX_VALID` (gl_vendor.c:1679–1681; mgmt/bss.c:243–246: index below the array size). `awdl_tx_batch` does the same (gl_vendor.c:1834–1836). **No connection check on the host.** The frame becomes an MMPDU on that BSS (`awdlQueueRawFrame`, gl_vendor.c:1614). The management TX path has no "BSS active" gate either (`nicTxProcessMngPacket`, nic/nic_tx.c:3803). | Firmware state, not host code | [SRC] |
| What the firmware does with an MMPDU for a BSS it has not activated | Not visible in host source. Every injection test so far ran while associated. | Unknown | [DEV] E5 |
| TX rate | Default rate comes from `prBssInfo->u2HwDefaultFixedRateCode` (`nicTxSetPktLowestFixedRate`, nic/nic_tx.c:4856), set from the connected BSS's basic rates (`nicTxUpdateBssDefaultRate`, nic/nic_tx.c:5026–5046). Without a connection the value is whatever was left there (initially OFDM 6 Mbit/s; CCK 1 Mbit/s after a 2.4 GHz non-OFDM BSS). TX_BATCH with an explicit rate does not depend on it (gl_vendor.c:1620–1622). | Stale state | [SRC] |
| ACK role | The firmware ACKs frames whose receiver address is an own MAC it was given. The host gives it one when a BSS is activated (`nicActivateNetwork` → BSS activate command). The connected station BSS is active, so today the station MAC ACKs. An idle station BSS is deactivated (`aisDeactivateAllLink`, mgmt/ais_fsm.c:10203–10218; called on the idle paths at 3590–3600). | Firmware state | [SRC] for activation, [INF] for "ACK follows activation" |
| RX monitor | `awdl_monitor_fill` requires: ICS on, the netdev's BSS is an AIS (station) BSS, `eConnectionState == MEDIA_STATE_CONNECTED`, supported channel, known hardware band (gl_vendor.c:1297–1318). The command itself, `CMD_ID_SET_MONITOR`, is filled with band, primary channel, S1, hardware band index and width only (1319–1325) and sent as is (`wlanoidAwdlMonitorProbe`, 770–779). | Host guard we added | [SRC] |
| Meaning of `context bss=0 state=0 rf=2 ch=149 hw=4 dbdc=0` | A debug print of the station BSS before the guard (gl_vendor.c:1304–1308): BSS index 0, connection state 0 = `MEDIA_STATE_CONNECTED` (include/wsys_cmd_handler_fw.h:2147), RF band 2 = 5 GHz, primary channel 149, hardware band 4 = `ENUM_BAND_AUTO`, DBDC mode 0 = disabled. Patch 0008 maps AUTO to hardware band 0 when DBDC is disabled (1312–1318). It describes where the monitor is pointed; it is not sent to the firmware. | Diagnostic | [SRC] |
| Monitor lifetime | Watchdog stops the monitor with reason 4 when the station is no longer connected on the monitored channel (`wlanoidAwdlLinkCheck`, gl_vendor.c:1249–1265; `awdl_watchdog`, 1440–1451). | Host guard we added (patch 0012) | [SRC] |
| ICS sniffer and RX export | `SNIFFER=…` private command and `/dev/fw_log_ics` are per adapter. `nicRxExportAwdl` is gated only by "ICS on" and by the frame's content (nic/nic_rx.c:2181–2217). No BSS or connection check. | None | [SRC] |
| Stock sniffer design | The stock monitor path (`wlanoidSetMonitor`, common/wlan_oid.c:16131) sends the same command with a user-chosen channel and no BSS; in one customer configuration it then activates network 0 so that frames can be transmitted in sniffer mode (16188–16193, `CFG_SUPPORT_TX_BEACON_STA_MODE`, off in this build, include/config.h:2792). It is not compiled for this chip (`CFG_SUPPORT_SNIFFER_RADIOTAP` is absent from Kbuild.6858), but it shows the command was designed to tune by itself and to coexist with an activated BSS 0. | Design hint | [SRC] for the code, [INF] for the firmware |
| Add-on Probe | `probe_report` (addons/airdrop/airdropd/src/main.rs:309–406) reads owlyd's capabilities. Note: its `associated` flag is taken from `caps.hardware` (line 338), so a disconnected phone is reported today as `wrong-channel` with owly's "Fixed mode requires a connected…" text (lines 374–377), and `not-associated` appears only when `wlan0` does not exist. | User-space policy | [SRC] |

Summary of item 1: the association provides four things at once — a channel the firmware stays
on, an activated BSS with an own MAC (TX context and ACK), a default TX rate, and the
precondition our monitor guard checks. Only the guard and the owly channel lookup are host
code. The rest is firmware state that other driver mechanisms can also produce.

## 2. Mechanisms that could replace the association

### 2.1 Ranking

| # | Mechanism | (a) BSS + own-MAC ACK on a chosen channel | (b) 91/94 injection on it | (c) Monitor/ICS RX | (d) Channel changes | Needs | Risk |
|---|---|---|---|---|---|---|---|
| A | **Station BSS held on a channel while disconnected** (the AIS remain-on-channel state, kept alive by the driver) | BSS activated with the station MAC [SRC]; ACK [INF]; hold longer than 5 s [DEV] | Same BSS index 0 and same code path as today [SRC]; on-air result [DEV] | Needs the guard lifted (kernel patch); frames during the hold without the monitor command [DEV] E3 | Release and re-request per channel; latency [DEV] | First tests: user space only. Product: small kernel patch | Medium |
| B | **Own AP BSS** (hidden hotspot / autonomous group owner) on 44 | Certain: this is ordinary AP operation; ACK for frames to the AP MAC is standard [INF, strong] | Inject on the AP netdev: its BSS index is the role BSS (os/linux/gl_p2p.c:1221) [SRC]; on-air result [DEV] E4 | Needs the guard lifted (kernel patch); monitor beside an AP BSS [DEV] | Stop/start AP or channel switch announcement; slow | hostapd/wpa_supplicant AP or a new vendor op, plus kernel patch for the monitor | Medium; beacons on air; regulatory limits on starting an AP |
| C | P2P device listen (remain-on-channel on `p2p0`) | P2P device BSS, 5 s per request | The `p2p0` netdev's BSS index is the *role* BSS, not the device BSS (gl_p2p.c:1184–1221), so 91 on `p2p0` does not use the listen context [SRC] | As A | As A | Kernel patch to select the device BSS | Medium–high, no advantage over A |
| D | Monitor command alone, no BSS | No own MAC, so no ACK [INF] | BSS not activated [DEV] | Possibly works alone [DEV] | Re-send the command with another channel [DEV] | Kernel patch | RX-only fallback; cannot receive files at a useful rate |
| E | NAN (Wi-Fi Aware) as the carrier | NAN BSS exists only in NAN windows | Unknown | Unknown | Firmware NAN schedule | Firmware features we cannot change | High; see 2.6 |
| F | IBSS / ad-hoc | Not offered by this driver | — | — | — | Not available | — |

A is ranked first because its first experiments cost nothing, it keeps the station MAC and the
code paths already proven while associated, and it puts no beacons on the air. B is ranked
second because it is the mechanism most certain to hold a channel and ACK, but it needs AP
bring-up from user space (or a new driver op), a different MAC address and care with the
regulatory domain. If A's unknowns fail, B is the fallback with the same user-space design.

### 2.2 Option A in detail: the disconnected station on a channel

Read in source:

- `NL80211_CMD_REMAIN_ON_CHANNEL` on `wlan0` → `mtk_cfg80211_remain_on_channel`
  (os/linux/gl_cfg80211.c:2823–2896) posts `MID_MNY_AIS_REMAIN_ON_CHANNEL`. Maximum duration
  advertised to cfg80211: 5000 ms (os/linux/gl_init.c:5625).
- `aisFsmRunEventRemainOnChannel` (mgmt/ais_fsm.c:8264) accepts the request in
  `AIS_STATE_IDLE`, i.e. disconnected (line 8285), and steps to `REQ_REMAIN_ON_CHANNEL`, which
  asks the channel manager for the channel (3954–4008).
- The channel manager activates the BSS in the firmware before the request if it is not active
  (`cnmChMngrRequestPrivilege`, mgmt/cnm.c:600–612). On the grant the AIS enters
  `REMAIN_ON_CHANNEL` and activates the network again if needed (ais_fsm.c:4010–4016).
- When the grant runs out the AIS releases the channel, reports expiry and returns to idle
  (`aisFsmRunEventChannelTimeout`, ais_fsm.c:8654–8686).
- The same state machine has `AIS_STATE_OFF_CHNL_TX` for management frames sent off channel on
  the station BSS, also from idle (4018–4041), and `aisFunNeedOffchnlTx` (8543–8571) sends a
  management frame directly when its channel equals the held remain-on-channel channel. So
  the host design expects MMPDUs of a disconnected station BSS to go out on a granted channel;
  this is the path for wpa_supplicant's public action frames (GAS, DPP). That the firmware
  does so on this phone is [INF] until E2.
- The channel request interval is a 32-bit millisecond value passed to the firmware
  (cnm.c:679). The driver itself asks for intervals of 60 s and more for radar checks
  (cnm.c:614–617; `P2P_AP_CAC_WEATHER_CHNL_HOLD_TIME_MS` = 600 s, include/nic/p2p.h:72). Whether
  the firmware honours a long interval for a remain-on-channel request type is [DEV].

Not known:

- Whether frames injected with vendor 91/94 during the hold go out on the held channel. They
  are MMPDUs of the same BSS as the stock off-channel frames, so [INF] yes; [DEV] E3.
- Whether the firmware ACKs unicast frames to the station MAC during the hold. P2P negotiation
  and GAS rely on ACKed action frames in this state, so [INF] yes for management frames; for
  DATA frames from a peer with no station record [DEV].
- Whether the host receives complete AWDL frames during the hold without the monitor command.
  Scans did deliver them [DOC, airdrop-findings.md "Passive on-channel scan comparison"]; a
  remain-on-channel hold may behave like a scan dwell [DEV] E3.
- Gaps between consecutive 5 s holds when requested from user space [DEV] E3. A driver-side
  hold (patch 0015) avoids the user-space round trip.
- wpa_supplicant and connman keep scanning and may connect while `wlan0` is idle. A scan
  request during a hold is queued by the AIS and runs when the hold ends; a connect request
  ends the idea of a standalone session. The session needs Wi-Fi management paused (section 4).

### 2.3 Option B in detail: own AP BSS

Read in source:

- Interface modes offered: station, AP, P2P client, P2P GO (os/linux/gl_init.c:5557,
  5726–5732). [DOC] confirms this from `iw phy`. Interfaces on the phone: `wlan0`, `p2p0`,
  `p2p1` [DOC].
- `wlan0` itself can be switched to AP type; the driver then removes the station role and
  creates an AP role on that netdev (os/linux/gl_cfg80211.c:8296–8365). `p2p0` can be AP or GO.
- `mtk_p2p_cfg80211_start_ap` (os/linux/gl_p2p_cfg80211.c:1962) takes channel and hidden-SSID
  setting from nl80211 (line 2397).
- After start the AP BSS is a normal operating BSS: activated with its own MAC, permanent
  channel, beacons.
- The host answers data frames from unknown stations with a deauthentication only when the
  frame has ToDS or FromDS set and address 3 equals the AP's MAC (`nicRxProcessDropPacket`,
  nic/nic_rx.c:1737–1790). AWDL data frames have neither bit and use the AWDL BSSID, so this
  path does not fire for them. A second, firmware-triggered path exists
  (nic/nic_cmd_event.c:5985–6007); its trigger is firmware behaviour [DEV].
- Default TX rate for an AP BSS on 5 GHz is OFDM 6 Mbit/s (mgmt/p2p_role_fsm.c:334–338).

Costs and unknowns:

- The AWDL address must be the AP interface's MAC, not `wlan0`'s. owly takes the address from
  the interface it is given, so this is a configuration matter.
- A hidden AP still sends beacons (owly upstream uses a 1000 TU interval).
- Starting an AP on 5 GHz needs a regulatory domain that permits initiating radiation on that
  channel. With no association and no country set, 5 GHz may be passive-only. Channel 6 is the
  safe fallback. [DEV] E0 reads the flags.
- The phone's own hotspot feature (Internet sharing) uses the same AP role; AirDrop standalone
  and the hotspot exclude each other.
- hostapd or a wpa_supplicant AP network must be started beside connman, or the AP role must
  be started by a new vendor op (the ADR's proposal).
- The monitor guard must be lifted for a non-station BSS (kernel patch). Monitor beside an AP
  BSS on the same channel is [DEV]; beside a connected station BSS it works [DOC].

### 2.4 Injection (b) on either BSS

`inject_raw` and `awdl_tx_batch` use the BSS of the netdev named in the command, with no
type or connection check [SRC]. So option A needs no change (`wlan0`, BSS 0) and option B
needs the command sent on the AP netdev. In standalone mode user space should always send an
explicit rate through TX_BATCH (op 1), action frames included, because the BSS default rate is
not maintained without a connection (section 1).

### 2.5 Channel switching (d) with no AP to protect

With no association there is no AP link to lose, no power-save signalling and no beacon to
miss, so the main risk of patch 0014 disappears. Mechanically a switch is "release the
channel, request the next one" (option A) or "send the monitor command with the next channel"
(if unknown 1 shows the monitor tunes by itself). The cost is firmware round trips of unknown
duration [DEV]; patch 0014's `0xa005` records were designed to measure exactly that. An AWDL
slot is about 65 ms, so following a master's sequence slot by slot is only worth it if a switch
takes clearly less than that. **Recommendation: version 1 stays on one channel for the whole
session and changes channel only by restarting the session. Per-slot following is a later step
and should reuse the scheduler work the ADR describes.**

### 2.6 NAN: honest assessment

- [SRC] NAN is compiled in (`-DCFG_SUPPORT_NAN=1` in Kbuild.6858). [DOC] The firmware answers
  NAN capability requests, and NAN enable/disable works with `wlan0` staying connected; a
  netdev `aware_data0` appears.
- [SRC] The firmware NAN scheduler uses the same three channels as AWDL: discovery on 6 and on
  149 or 44 (include/nan/nanScheduler.h:19–24). That is a coincidence of the standards (Wi-Fi
  Aware was derived from AWDL), not compatibility.
- [SRC] The NAN netdev has its own BSS index (os/linux/gl_nan.c:576, 614), so vendor 91 on
  `aware_data0` would pass the host checks and hand the firmware an MMPDU for the NAN BSS.
- [INF] A NAN device without a data path is on its discovery channel only during discovery
  windows, 16 TU out of every 512 TU (about 3% per band), on a clock set by the NAN cluster,
  not by the AWDL master. AWDL availability windows are 16 TU of each 64 TU slot on the
  master's clock. Riding on NAN windows would give a few percent of airtime at times unrelated
  to when Apple devices listen.
- [DOC] AirDrop to Apple devices runs over AWDL frames (NetSPI report on Google's bridge).
  NAN service discovery frames are a different frame format; an Apple device in AirDrop does
  not parse them as AWDL.
- Public reporting (heise, Ars Technica, 2025) says iOS 26 added Wi-Fi Aware under the EU's
  interoperability decision and that Apple is required to move AWDL features to it over time.
  Whether current AirDrop accepts a Wi-Fi Aware peer is reported inconsistently and no primary
  source was found. **Anecdotal.** If that changes, NAN becomes the right carrier for new Apple
  systems and needs no kernel work at all on this phone; it would be a separate transport, not
  a way to run AWDL.

Conclusion: NAN cannot carry AWDL here. The only possible use is as a firmware-supported way
to keep the radio on a social channel, and nothing in the host source lets us request an
arbitrary NAN schedule aligned to AWDL. Not pursued. The ADR reaches the same result.

### 2.7 IBSS / ad-hoc

The cfg80211 ops table has `join_ibss` (os/linux/gl_init.c:1359) and the AIS has ad-hoc code,
but `NL80211_IFTYPE_ADHOC` is not in the advertised interface modes (gl_init.c:5557,
5726–5732), so cfg80211 refuses the interface type before the driver is asked [SRC]; `iw phy`
on the phone lists no IBSS [DOC]. Enabling it needs a kernel patch plus firmware IBSS support
that this product build may not have. owly prefers an ad-hoc cell where a card has one, but
its hidden-AP path exists for cards like this one. Not pursued.

## 3. Phone connected to a router on a bad channel

Facts:

- The radio is single: the device log shows `dbdc=0` [DOC], and the driver sets DBDC disabled
  when the firmware reports no DBDC capability (nic/nic_cmd_event.c:2742–2746) [SRC]. Two
  channels at once means time sharing in the firmware, including "5 GHz router + channel 6".
- The wiphy advertises up to 4 different channels across station and P2P interfaces
  (os/linux/gl_p2p.c:201–212). The ADR notes, correctly, that this is an advertisement and not
  a measured duty-cycle guarantee.
- For a hotspot the driver's policy is the opposite of what we want: when a station is
  connected, the AP is moved to the station's channel with a channel switch announcement
  (`p2pFuncSwitchSapChannel`, mgmt/p2p_func.c:9858–10035, "Use sta ch info to do sap ch
  switch") [SRC]. A hidden AP on 44 beside a station on channel 36 would be pulled to 36
  unless that policy is off (`fgSapChannelSwitchPolicy`), which we should not change blindly.
- [DOC] The vendor concurrency matrix (0x000CE7/0x54) has four combinations; only the fourth
  was decoded, as "station + NAN", with the layout inferred. Station + P2P and station + AP
  entries were not decoded. Nothing in the docs shows station + own BSS on a *different*
  channel working on this phone.
- [DOC] One gateway ping failed during each 10 s monitor test even on the *same* channel, so
  coexistence is already not free.

Options for "associated, router not on 6/44/149":

| Option | What it is | Verdict |
|---|---|---|
| Keep today's behaviour | Fixed presence on the AP channel, `weak-channel` hint | Works poorly or not at all: Apple devices have no slot there |
| Off-channel visits (patch 0014) | Station stays associated, radio visits 44 for 20–250 ms | Already built, untested; the ADR's option 3. Best result if the firmware cooperates, highest firmware risk |
| Own BSS on 44 beside the station (multi-channel) | Firmware time-shares 44 and the AP channel | Unknown and fighting the driver's same-channel policy. Experiment only, after everything else |
| **Leave the router for the session and use standalone** | Disconnect, run standalone on 44, reconnect afterwards | **Recommended fallback.** Same machinery as no-network mode, no firmware concurrency involved. Cost: Wi-Fi is down during AirDrop; mobile data carries traffic |

Recommendation: the no-network machinery should be usable while a network is available, but
only by explicitly giving the network up for the session, never concurrently. Make it a user
choice (section 5.1). When the router is on 6, 44 or 149 the associated mode stays the default:
it keeps Wi-Fi and, with a Mac on the same router, has measured the best throughput.

## 4. Effects on normal phone use

- **Mobile data** is a different modem and is not touched. With Wi-Fi paused, connman routes
  through cellular if mobile data is on; the user may pay for data they expected to go over
  Wi-Fi. The UI must say so when a Wi-Fi connection is given up (section 3 fallback).
- **Wi-Fi while standalone is active**: the radio sits on channel 44 for AirDrop. The phone
  cannot scan properly or join a network. If connman or wpa_supplicant scans anyway, the radio
  leaves the channel for the scan and AWDL peers time out; if it auto-connects, the session
  must end. So Wi-Fi management has to be paused for the session and resumed afterwards.
  How to pause it on Sailfish without powering the chip down is [DEV] E0/E1 (candidates:
  connman technology kept powered with autoconnect and scanning inhibited; wpa_supplicant
  `autoscan` off and `disconnect`; as a last resort connman Wi-Fi off and owlyd bringing
  `wlan0` up itself, as upstream owly does with NetworkManager in
  crates/owly-radio/src/injection/setup.rs:155–165).
- **Wi-Fi switched off in Settings**: vendor commands need the interface up (flags 0x7 [DOC]).
  Whether `wlan0` exists at all with Wi-Fi off, and what powers the chip, is [DEV] E0. Version
  1 should require "Wi-Fi on, not connected" and report Wi-Fi off as its own reason.
- **Hotspot (Internet sharing) or Wi-Fi Direct active**: standalone must refuse to start
  (reason `hotspot-active`). The kernel side must refuse too; the existing "second connection"
  check only looks for a *connected* BSS and misses a hotspot without clients
  (airdrop-kernel-next.md, "Not fixed") — the standalone admission check must test "active",
  not "connected".
- **Bluetooth**: unchanged; BLE advertising is still needed for discovery. 2.4 GHz coexistence
  only matters on channel 6.
- **Lease and recovery (owlyd)**: the model is right and stays: one lease owns the radio; any
  end of the lease (release, owner gone from the bus, link lost) runs `down()`; at start-up
  owlyd calls `backend.recover()` before any lease (crates/owlyd/src/service.rs:343–344).
  The gap: the MediaTek `recover()` does nothing (mediatek.rs:535–538, "Nothing is changed
  outside the process"). That is already untrue today (the firmware monitor is enabled by the
  add-on with vendor 93) and becomes plainly wrong once a session pauses Wi-Fi management.
  Standalone requires:
  - a journal entry written before Wi-Fi is paused (what was paused, which network was
    connected), as the injection backend does (`journal.rs`);
  - `recover()` and `down()` that: end the driver session (SESSION/standalone disable, plus
    vendor 93 disable), read STATUS to confirm, resume Wi-Fi management, and trigger a
    reconnect to the journaled network;
  - the driver lease (patch 0012) always on in standalone, so a dead daemon cannot leave the
    radio parked on 44: the driver releases the channel and the monitor by itself.
- **What the user must see**:

  | State | Text (suggested) |
  |---|---|
  | Ready, not connected | "AirDrop ready. It uses Wi-Fi directly; Wi-Fi networks are paused while AirDrop is on." |
  | Active, standalone | "AirDrop is using Wi-Fi. Wi-Fi networks are paused." |
  | Connected to a router on a poor channel, standalone allowed | "AirDrop works poorly on this Wi-Fi network (channel N). Disconnect from Wi-Fi while sharing?" with the mobile-data note |
  | Ending | "Reconnecting to Wi-Fi…" until the journaled network is back or 30 s pass |
  | Wi-Fi off | "Turn on Wi-Fi to use AirDrop. No network is needed." |
  | Hotspot on | "AirDrop is not available while Internet sharing is on." |
  | Channel not permitted | "AirDrop's channels are not permitted here without a Wi-Fi network." |
  | Recovery failed | "Wi-Fi did not come back. Turn Wi-Fi off and on." |

## 5. Design proposal: `standalone` presence for the MediaTek backend

### 5.1 Selection

- `presence` in `/etc/owly/radio.toml` gains `"auto"` (new default) and `"standalone"`:
  - `auto`: associated on any supported channel → today's Fixed mode on that channel (plus the
    `weak-channel` hint). Not associated → standalone.
  - `standalone`: always standalone; if associated, the session first disconnects. Used for
    tests and for the "bad channel" user choice.
  - `fixed`, `shared`: unchanged.
- Automatic when not associated: yes, without a setting. There is no Wi-Fi connection to lose,
  and the only side effect (no scanning for networks while AirDrop is on) is shown in the UI.
- Giving up an existing connection: opt-in. An app setting "Pause Wi-Fi for AirDrop when the
  network's channel is unsuitable" (default off), or a per-session prompt. Never automatic.
- Until E6 passes on the phone, standalone is behind `allow_untested`-style configuration and
  the app shows it as experimental.

### 5.2 Channel choice

- Default order `[44, 149, 6]`, filtered by what the regulatory domain allows the phone to
  transmit on. This is upstream owly's order for exclusive modes (quirks.rs:56–57) and matches
  the captures here: a Mac's sequence `[44,44,149,0,0,0,0,0,6,44,44,0,…]` has four slots on 44,
  one on 149, one on 6 [DOC, airdrop-throughput-notes.md].
- Simple rule for peers on other channels, using data owly already logs (patch 0009, per-peer
  announced sequence and overlap count):
  1. Start on the first permitted channel of the list.
  2. After 8 s, for each social channel count the slots that valid peers announce there
     (for a session with a chosen receiver: that peer only).
  3. If the current channel has fewer than 2 slots and another permitted channel has at least
     twice as many, restart the session once on that channel. No further changes in the same
     session (prevents flapping).
  4. If no peer is heard at all after 8 s on 44, try 149, then 6, 8 s each, then stay on 44.
     Apple devices that are awake in AirDrop always visit 6 and one 5 GHz channel, so silence
     on all three means no peer, not a wrong channel.
- Region note: in Europe the Apple 5 GHz social channel is normally 44, in the US 149 [INF from
  captures and owly's notes]. The rule above covers both without a region table.

### 5.3 User-space changes

owly-radio (`addons/airdrop/owly-mediatek/0019-…`, against the owly tree):

- `config.rs`: `MediatekPresence::{Auto, Standalone}` and parsing; `channels` list for the
  MediaTek backend (default `[44, 149, 6]`).
- `mediatek.rs`:
  - `start_node`: if a connected frequency exists and presence allows it, unchanged. Else
    standalone: pick the channel (5.2), write the journal, pause Wi-Fi management, send the
    driver's standalone op, then build `RadioConstraints { channel, presence: Fixed }` as today
    (Fixed announcement, `no_ack` unicast TX as in today's Fixed mode).
  - `MediatekAir::send`: in standalone always use TX_BATCH with an explicit rate (action and
    multicast at OFDM 6 Mbit/s = code 0x01 on 5 GHz; on channel 6 also 0x01, never CCK).
  - Supervisor: in standalone, poll driver STATUS instead of `station_frequency`; renew the
    driver lease at one third of its length; `LinkState::Lost` when STATUS says the session
    ended (reason passed through).
  - `down()` / `recover()`: as in section 4. `recover()` must work with no in-process state:
    it reads the journal and STATUS.
  - `probe()`: when not connected and the driver reports standalone support, set
    `caps.mode = standalone`, `caps.channel` = planned channel, and no `radio` entry in
    `missing`. New `missing` ids: `regulatory` (no social channel may be transmitted on),
    `standalone-unsupported` (driver without the op).
- owlyd: no API change. `Probe()` JSON gains `mode: "standalone"`; `LastEnd` carries the
  driver's stop reason. The lease model is unchanged.

Add-on (`addons/airdrop/airdropd/src/main.rs`, `probe_report`):

- Read real association from the capability's channel source instead of `caps.hardware`.
- Not associated + standalone supported → `available: true`, `reasonCode: ""`, new additive
  fields `"mode": "standalone"` and `hintCode: "wifi-paused"` with the text from section 4.
- `not-associated` remains only for "not connected and standalone not possible", with a text
  that says why (`standalone-unsupported`, `regulatory`). New reason codes: `wifi-off`,
  `hotspot-active`. `weak-channel` logic stays for the associated case and its text gains the
  offer to pause Wi-Fi when the setting allows it.
- The add-on enables the monitor today with vendor 93; in standalone it must use the new op
  instead (93 keeps its connected-station meaning). Its start-up recovery sends both disables.
- `docs/airdrop-addon-api.md`: document the additive fields; bump the API minor version.

App (`src/transports/airdrop/`): map the new hint and reasons to the texts in section 4; show
the "Wi-Fi networks are paused" line on the AirDrop row and on the send page while a
standalone session runs; show "Reconnecting to Wi-Fi…" after stop.

### 5.4 Kernel patch outline: `0015-gen4m-awdl-standalone-session.patch`

All new behaviour behind a new op of vendor subcommand 94; 90, 91, 93 and ops 1–4 unchanged.

New op `AWDL_CTRL_OP_STANDALONE = 5`, payload `[u8 enable][u8 channel][u8 lease_s][u8 flags]`:
channel 6, 44 or 149; lease 1–60 s **mandatory**; flags 0 (bit 0 reserved for "AP role" if
option B is needed). Returns `-EBUSY` unless the admission check passes.

Functions to touch, all in `os/linux/gl_vendor.c` unless noted:

- `mtk_cfg80211_vendor_awdl_ctrl` (1985): dispatch op 5 to a new `awdl_standalone_ctrl`.
- New `awdl_standalone_fill` beside `awdl_monitor_fill` (1290): same hardware-band mapping
  (1312–1318) and ICS check, but the channel comes from the request, and the precondition is
  "station BSS exists and is **not** connected" instead of "connected". Also
  `rlmDomainIsLegalChannel` (as `wlanoidAwdlOffchanStart` does at 1011) so the regulatory
  rules are never bypassed.
- New main-thread `wlanoidAwdlStandaloneStart`, modelled on `wlanoidAwdlOffchanStart`
  (974–1069). Admission: AIS in `AIS_STATE_IDLE`, no pending AIS request, no join timer, no
  other BSS **active** (loop as at 1014–1020 but testing `IS_BSS_ACTIVE` alone), NAN not
  enabled. Then build the same `MSG_REMAIN_ON_CHANNEL` (1022–1033) with its own cookie prefix
  and a long duration, and call `aisFsmRunEventRemainOnChannel`.
- `awdlOffchanIndicate` (935): recognise the standalone cookie so cfg80211 hears nothing; on
  "ready" enable the monitor (`awdl_monitor_send`, 1276) for the held channel; on "expired"
  while the session is active, request the channel again at once and count the gap.
- `awdl_session_start_locked` / `awdl_session_stop_locked` (1380, 1334): a `standalone` flag in
  the `awdl` state; stop also cancels the hold (as `awdl_offchan_cancel_locked`, 1137).
- `awdl_watchdog` (1423) and `wlanoidAwdlLinkCheck` (1249): for a standalone session the
  check becomes "station still not connected, AIS in the remain-on-channel states for our
  cookie". New stop reason `AWDL_STOP_PREEMPTED` when the AIS left for a connect or scan.
  Policy: a connect request wins and ends the session; user space is responsible for not
  letting one arrive.
- `awdl_status` (1937): layout version 3 appends mode (0 associated, 1 standalone), hold state,
  number of re-grants, longest gap in ms. Version 3 is also how user space detects support.
- `awdlSessionTeardown` (1464): unchanged logic, covers the new state.
- `mgmt/ais_fsm.c`: no change planned. If the firmware limits the grant length, the re-request
  on expiry (above) handles it from gl_vendor.c through the existing hook in
  `kalRemainOnChannelExpired`. Only if E3 shows that the idle transition between two grants
  deactivates the network and costs too much time: a two-line guard in
  `aisFsmRunEventChannelTimeout` (8654) to re-enter the request state directly.
- Not touched: `nic/nic_rx.c` (export has no association dependency), `nic/nic_tx.c`.

Variant for option B (only if A fails): `awdl_standalone_fill` accepts the BSS of an AP-role
netdev that is active on the requested channel; no hold is needed because the AP BSS holds the
channel. The admission check then requires "no *other* BSS active". Everything else is shared.

Constraints from the existing build rules: no new kernel imports, no register writes,
additive only, header comment with the ABI and "UNTESTED ON DEVICE", host test for the payload
validator and the admission truth table.

### 5.5 Rollout order

1. Experiments E0–E5 on the installed module (no build).
2. Decide A or B from the results; write and build 0015; host tests.
3. Guarded boot stages S0–S3 (section 6) with a test tool only (extend `vq` usage or a 50-line
   helper): hold, monitor, inject. No owly changes yet.
4. owly patch 0019 with unit tests; discovery and IPv6 ping in standalone (S4).
5. Real `recover()` and Wi-Fi pause/resume; lifecycle tests (S6) before any transfer work is
   called done.
6. Transfers both ways with Mac, iPad, iPhone in the three placements (S5, S7).
7. Add-on Probe and app wording; only then make `auto` the default.

### 5.6 Expected throughput (estimates, nothing measured)

- TX rates are the same as today (TX_BATCH, rate adaptation), so the per-slot capacity should
  match the associated case.
- Airtime is set by how many slots the Apple device spends on the phone's channel. From the one
  recorded Mac sequence: 4 of 16 on channel 44, against 1 of 16 on 149. An Apple device that
  is itself on a router spends its unannounced slots on the router's channel; if that channel
  is 44, it is reachable far more often than the sequence says, which is the likely reason the
  measured associated transfers were faster than the slot count predicts
  (airdrop-kernel-next.md, "The rate finding").
- So: standalone on 44 ≈ associated on a channel-44 router with the Apple device on *another*
  network. Expect it to be clearly better than today's 149 case with a 44-based cluster, and
  clearly worse than "both on the same channel-44 router". Apple device on no network at all:
  unknown; its sequence was not captured in that state.
- Receiving depends on unknown 3 (ACK). Without ACKs Apple devices retry every frame and drop
  their rate; owly's notes report about 5 kB/s in a comparable failure on another card.
- The phone has no AP to serve, so no airtime is lost to infrastructure traffic, and gateway
  ping failures seen with the monitor on are irrelevant.

## 6. Experiment plan for the phone

General rules, as in addons/airdrop/kernel/TEST-PLAN.md: owner at the phone, USB connected,
each step approved separately, no module reload, results recorded (commands, output, `dmesg`
lines containing `AWDL`, Wi-Fi state before and after). Hotspot and Wi-Fi Direct off. Mac side:
Wireless Diagnostics → Window → Sniffer, the channel under test, 20 MHz, or
`tcpdump -I` on a Mac whose Wi-Fi is on that channel.

**Recovery ladder for every step:** (1) stop the tool; `vq wlan0 ce7 5d 00` (monitor off) and,
on a 0012+ module, SESSION disable `vq wlan0 ce7 5e 0200000100`; (2) toggle Wi-Fi in Settings;
(3) reboot; (4) for a candidate module, the boot-test rollback restores the previous module.
**Stop conditions for every step:** a firmware assert or chip reset in `dmesg`, `wlan0`
disappearing, Wi-Fi not reconnecting after step 2 of the ladder, any kernel warning naming
the wlan driver. On a stop, do not continue to later experiments the same day.

### E0 — inventory, read-only

- Commands: `iw list` (interface combinations, and for 2437/5220/5745 MHz the flags
  disabled / no IR / radar), `iw reg get`, `iw dev`, `vq wlan0 ce7 5e 03 1` (STATUS),
  `which hostapd wpa_cli`, `iw help | grep -i -e roc -e offchannel`. Repeat `iw dev`, `iw reg get` and the
  channel flags in three states: connected; Wi-Fi on but disconnected (forget or disable
  auto-connect for the test network); Wi-Fi off in Settings.
- Expected: three netdevs; 2437 usable in every state; 5220 and 5745 possibly "no IR" when
  disconnected (decides whether B can start on 5 GHz and whether a country must be set);
  whether `wlan0` exists and is up with Wi-Fi off.
- Also note how often `dmesg`/journal show scans while disconnected (how aggressive connman is).
- Risk: none.

### E1 — confirm the guard while disconnected

- Wi-Fi on, disconnected. `icsdump` running (single reader). `vq wlan0 ce7 5d 01`.
- Expected: `-EINVAL` (22) and a `dmesg` line `AWDL monitor context bss=0 state=1 …`
  (state 1 = disconnected; band/channel show stale or zero values). No monitor is enabled.
- This confirms the document's reading of the code and shows the idle BSS context.
- Risk: none (the command is refused on the host).

### E2 — stock off-channel TX from the disconnected station (first radio experiment)

- Wi-Fi on, disconnected. Mac sniffing channel 44.
- Step 1, hold the channel for 5 s with a stock remain-on-channel request:
  `iw dev wlan0 offchannel 5220 5000` (or `iw dev wlan0 roc start 5220 5000`, whichever this
  `iw` has, see E0). If it has neither, add `NL80211_CMD_REMAIN_ON_CHANNEL` to a scratch copy
  of `nlframe.c` (about 30 lines; not a repository change).
- Step 2, inside those 5 s, send one **public** action frame (category 4; cfg80211 refuses
  other action categories on a disconnected station with `ENOTCONN`, which is the error
  recorded in airdrop-awdl-driver-spec.md) with the existing tool and no frequency argument:
  `nlframe tx wlan0 <hex>` — frame control `d000`, addr1 broadcast, addr2 = `wlan0` MAC,
  addr3 broadcast, body `04 09 00 17 f2 08 00` (public vendor-specific action). Repeat with
  addr1 = the Mac's Wi-Fi MAC.
  (`nlframe tx … 5220` alone is not enough: the tool does not set
  `NL80211_ATTR_OFFCHANNEL_TX_OK`, and without it the driver sends on the current channel,
  os/linux/gl_cfg80211.c:3044–3053.)
- Expected: the hold command returns 0; the frame is in the Mac capture on channel 44, sent
  from the `wlan0` MAC at 6 Mbit/s. For the unicast copy: an ACK from the Mac right after it,
  and no long retry train.
- Tells: unknown 2 for the stock path (the disconnected station BSS can be put on a requested
  channel and transmits there), and that 5220 MHz is permitted without an association.
- If the hold fails with a regulatory error: repeat on 2437 MHz with the Mac on channel 6;
  note that 5 GHz standalone then needs a country setting.
- Risk: low; wpa_supplicant uses the same driver states for GAS/DPP.

### E3 — hold the channel and listen

- Same hold command as E2.
- Mac or iPad in AirDrop "Everyone", share sheet open (AWDL active). `icsdump` with the host
  export counters visible.
- Run the hold three times back to back. Record: time from request to "ready" event, the
  `0xa002` counters before and after (AWDL matched/exported), number of full AWDL frames
  (`0xa001`), and the gap between holds.
- Expected, unknown 1: either full AWDL action frames arrive during the hold (as they did during
  scans), or only the 64-byte firmware snapshots do. Both are useful: the first means RX may
  work even without the monitor command; the second means patch 0015 must enable the monitor.
- Then, during a hold: inject one AWDL action frame and one short AWDL DATA frame with vendor
  91 (`vq wlan0 ce7 5b 00<frame hex>`; frames as built by `addons/airdrop/awdl/awdl_frame.py`),
  Mac sniffing 44. Expected: both on air on 44 from the `wlan0` MAC. This is unknown 2 for the
  AirDrop TX path.
- Risk: low to medium (vendor TX on a BSS in a state it was never tested in). Stop on any
  firmware complaint.

### E4 — own AP BSS with user-space means only (option B check)

- Wi-Fi disconnected. Turn on Internet sharing in Settings (the phone's normal hotspot).
- Record `iw dev` (which netdev became the AP, its MAC, its channel), then
  `vq <ap-netdev> ce7 5b 00<AWDL action frame hex>` with the Mac sniffing the hotspot's channel.
- Expected: the frame on air from the AP's MAC at the AP's lowest basic rate; the hotspot keeps
  beaconing. `vq <ap-netdev> ce7 5d 01` is expected to fail with `-EINVAL` (guard).
- Tells: injection through an AP BSS works; which netdev and MAC option B would use; the
  hotspot's channel choice (if it is not 6/44/149, option B needs its own AP bring-up).
- Risk: low. Turn Internet sharing off afterwards.

### E5 — injection on the idle station BSS (optional, last on the stock module)

- Wi-Fi disconnected, no hold, no scan running. One broadcast AWDL action frame with vendor 91,
  Mac sniffing 44 and 6.
- Expected: nothing on air, return code 0, no firmware complaint. This only establishes that
  an MMPDU for a non-activated BSS is harmless, which the standalone teardown path relies on.
- Risk: medium (firmware behaviour unknown). Skip if E3 already gave a clear TX result and the
  owner prefers not to probe this.

### S0–S7 — candidate module with patch 0015 (guarded boot, rollback armed)

| Stage | What | Pass | Fail / stop |
|---|---|---|---|
| S0 | Regression while associated: discovery and one small transfer each way with unchanged user space | Same as the installed module | Roll back |
| S1 | Disconnected: standalone on 44, lease 10 s renewed for 60 s; STATUS every 5 s | Session active, hold state "on channel", re-grants and gaps recorded, no firmware errors | Session never active, or gaps above about 100 ms each second → consider option B |
| S2 | RX during S1 with an Apple device in AirDrop | Full AWDL action frames exported continuously (compare count with the associated run: 66–74 in 10 s [DOC]); DATA frames seen when the peer sends | No frames → unknown 1 is "no"; try option B |
| S3 | TX during S1: action, multicast DATA, unicast DATA at explicit rates; Mac sniffing 44 | Frames on air at the requested rate from the station MAC | Not on air → option B |
| S4 | owly standalone build: discovery 60 s, then IPv6 ping both ways | Peer becomes valid and stays; pings answered; in the Mac capture, frames to the phone are ACKed and not retried in long trains (unknown 3) | Peer valid but its unicast frames retried many times → no ACK → option B |
| S5 | 5 MiB each way, Mac then iPad then iPhone; record time and SHA-256 | Completes; compare with the associated-149 and associated-44 numbers | — |
| S6 | Lifecycle: stop → Wi-Fi reconnects by itself within 30 s; `kill -9` owlyd → driver ends the session at lease expiry, owlyd restart runs `recover()`, Wi-Fi back; start a connect from Settings during a session → session ends with the preempted reason; reboot during a session → normal Wi-Fi after boot | All four | Any case leaving Wi-Fi unusable without a reboot blocks release |
| S7 | Placements: Apple device on the same router the phone *would* use, on another router (try AP channels 44, 149, 36, 1), on no network; channels 149 and 6 for the phone; the channel rule of 5.2 | Discovery and a transfer in each; table of time-to-valid, overlap slots and speed | Record, do not tune during the test |

## Risk table

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| Firmware asserts or resets when the monitor is enabled with no connected BSS | Unknown | Wi-Fi restarts or needs a reboot | Guarded boot; S1 before anything else; lease so the state cannot persist |
| Monitor delivers nothing without a connected BSS on the channel | Unknown | Option A dead for RX | E3 shows the non-monitor behaviour early; option B variant of the same patch |
| No ACK from the unconnected station BSS | Unknown | Receiving from Apple devices unusably slow | S4 measures it; option B (AP BSS ACKs by design) |
| Channel hold is not continuous (grant limits, re-request gaps) | Medium | Lost slots, peers time out | Driver-side re-request; measure in S1; option B holds permanently |
| connman/wpa_supplicant scans or connects during a session | High unless handled | Session interrupted | Pause Wi-Fi management with a journal; kernel ends the session on preemption instead of fighting |
| Wi-Fi not restored after a crash | Medium today (`recover()` is empty) | User must toggle Wi-Fi or reboot | Real `recover()`, mandatory driver lease, S6 as a release gate |
| Regulatory: 5 GHz not permitted without an association | Medium (E0 answers) | Only channel 6 usable: one or two slots in sixteen | Never override; use the country the system already knows if the driver accepts it; fall back to 6 and say so |
| Calibration or power state differs after long holds / mode changes (seen before as a Bluetooth-off recalibration issue [DOC]) | Low–medium | Degraded Wi-Fi until reboot | Compare link quality before and after in S6; keep sessions bounded |
| Stale default TX rate (CCK on 5 GHz) | Certain if unhandled | Frames not sent or sent at 1 Mbit/s | Always explicit rate in standalone |
| Hotspot started while standalone runs, or the reverse | Low | Either feature breaks | Admission check on "active" BSS in the kernel; Probe reason `hotspot-active` |
| Beacons from a hidden AP visible to others (option B only) | Certain for B | Cosmetic; a hidden network appears in scans | Random SSID, long beacon interval, session-bounded |
| Mobile data used unexpectedly when a Wi-Fi connection is given up | Certain in that mode | Cost to the user | Opt-in, clear wording, never automatic |
| Throughput lower than hoped | Likely versus same-router case | Slow transfers | Set expectations in the UI; per-slot channel following later |
| Two documents (this and the ADR) lead to two different patches numbered 0015 | Medium | Wasted work | One patch with a role flag; agree before coding |

## Prior art

Authoritative (project documentation or source):

- **OWL** (seemoo-lab/owl, README): needs a card with active monitor mode and injection;
  channel chosen with `-c` from 6, 44, 149; "OWL does not allow a concurrent connection to an
  AP"; the interface is used exclusively for AWDL. The original no-network design.
- **OpenDrop** runs AirDrop on top of OWL's `awdl0`; it adds nothing at the radio level.
- **owly** (t4t5/owly README, `crates/owly-radio`): three placements. *Shared* keeps Wi-Fi and
  needs the AP on 6, 44 or 149. *Exclusive* takes Wi-Fi down for the session and puts "an
  ad-hoc cell on AWDL's BSSID" or, on cards without ad-hoc mode, "a hidden AP (hostapd)" in
  the station's place so that its MAC ACKs the phone's frames; channels tried in the order 44,
  149, 6. *Active monitor* for cards with neither. Its quirks table (`drivers.toml`) records
  per-card results, including firmware resets on ad-hoc start for some Intel cards and cards
  that only work on channel 6. This is the closest model for standalone mode, and its teardown
  journal is the model for `recover()`.
- **NetSPI review of Google's Quick Share–AirDrop bridge** (linked from Google's security
  blog; already analysed in airdrop-findings.md): the Pixel's logs show AirDrop HTTP over an
  AWDL peer address and BLE discovery; no Wi-Fi Aware. So Google's bridge implements AWDL in
  its own Wi-Fi stack; it works with no router because AWDL never needed one. It gives no
  design detail we can reuse on MediaTek.

Anecdotal or secondary:

- Press reports (9to5Google, Android Authority, Ars Technica, heise) on the Pixel feature and
  on iOS 26's Wi-Fi Aware support disagree on whether AirDrop itself uses Wi-Fi Aware. No
  primary source.
- A MediaTek Genio forum answer by a MediaTek engineer: station and SoftAP on different
  channels put the chip in multi-channel mode and hurt the AP, and their products avoid it.
  Consistent with the same-channel policy read in the gen4m source (section 3), but for a
  different product line.
- NXP's mwifiex mailing-list thread ("avoid AP and STA running on different channel"): another
  vendor enforcing the same rule in the driver. Background only.
- No public documentation of gen4m hotspot or P2P channel control was found; the statements in
  this document come from the source tree.

Sources: <https://github.com/seemoo-lab/owl>, <https://github.com/t4t5/owly>,
<https://www.netspi.com/wp-content/uploads/2025/11/google-feature-review-report.pdf>,
<https://9to5google.com/2025/11/21/googles-airdrop-support-for-pixel-10-likely-exists-because-of-the-eus-apple-ruling/>,
<https://heise.de/-11118775>,
<https://genio-community.mediatek.com/t/wi-fi-access-point-hostapd-not-stable-after-reboot-on-genio-510-evk/1291>,
<https://lkml.iu.edu/hypermail/linux/kernel/2408.3/08407.html>.

## Relation to the ADR

[airdrop-kernel-awdl-adr.md](airdrop-kernel-awdl-adr.md) picks an own AP/P2P BSS started by a
new vendor op as its first experiment and lists a "second AIS" as a reserve. This document
agrees that the AP BSS is the mechanism most certain to hold a channel and ACK, and keeps it
as option B. It differs in the order of work for the no-network case:

- In the no-network case the *primary* station BSS is idle and free. Its remain-on-channel
  state already activates the BSS with the station MAC and holds a channel, and can be tried
  today with existing tools (E2, E3). The ADR's reserve option considers a second station
  interface, not this one.
- Option A changes less: same netdev, same MAC, no beacon, no AP start-up, no BSSID override
  in AP initialisation (which the ADR needs, `bssInitForAP`).
- Both options need the same thing from the kernel first: the monitor and the session watchdog
  no longer tied to a connected station. One patch with a role flag serves both.

If E2/E3 are disappointing, go straight to the ADR's option 1.

## Next steps

1. Owner: approve and run E0, E1, E2 (about 20 minutes, no build, lowest risk). Then E3, E4.
2. Record the results in airdrop-findings.md and mark each of the three unknowns.
3. Agree with the ADR author on one patch 0015 (role flag) before any code is written.
4. Build 0015 and the host tests; guarded boot S0–S3.
5. owly patch 0019 (standalone presence, real `recover()`, Wi-Fi pause/resume), S4–S7.
6. Add-on Probe fields and app wording; API document update.
7. Later, separately: per-slot channel following in standalone (no AP to protect), reusing the
   visit timing measurements.

## Appendix: E0 read-only results from the phone (2026-11-12 17:35, Wi-Fi connected on channel 36)

Run on the phone with only read-only commands; nothing was changed.
- `iw --version`: 6.17. `iw help` lists `dev <devname> offchannel <freq> <duration>` and `cac channel ...`: E2 can use
  `iw dev wlan0 offchannel 5220 5000`.
- `iw phy phy0 info` supported commands include `start_ap`, `join_ibss`, `remain_on_channel`, `frame`, `frame_wait_cancel`,
  `set_channel`, `channel_switch`. Supported TX frame types on `managed` include 0xd0 (action) and the other management types.
- Supported interface modes: managed, AP, P2P-client, P2P-GO (no IBSS, no monitor, no NAN listed).
- Valid interface combinations: `{ managed } <= 3, { P2P-client, P2P-GO } <= 3, total <= 4, #channels <= 4`. NOTE: the
  driver ADVERTISES up to 4 channels at once. The analysis above treats the radio as single-channel (dbdc=0). The advertised
  limit does not prove that the firmware can serve two channels at the same time (it may time-slice), but it is a reason not to
  rule out running a standalone/own-BSS channel next to an associated station without testing it (device experiment needed).
- Interfaces present: wlan0 (managed, 50:56:a8:07:00:4e), p2p0 and p2p1 (type P2P-client, 02:56:a8:... addresses).
- Regulatory domain (global): FI. 2400-2483 @ 40 MHz (20 dBm); 5150-5250 @ 80 (23 dBm, NO-OUTDOOR); 5250-5350 DFS (20 dBm);
  5470-5725 DFS (26 dBm); 5725-5875 @ 80 (13 dBm); 6 GHz allowed. The phy line reads `country 99: DFS-UNSET`.
  Channel 44 (5220 MHz) is allowed at 23 dBm; channel 149 (5745 MHz) at 13 dBm only: another reason to prefer 44.
- At the time of the check the phone was associated on channel 36 (5180 MHz) because the router had moved off 44.
