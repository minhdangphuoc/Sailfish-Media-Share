# AWDL / AirDrop enablement plan — Jolla Phone 2026 (jp2601)

Date: 2026-11-11. Device: jp2601, MediaTek MT6858 (Dimensity 7100), aarch64, kernel
`6.12.38-4k`, Wi-Fi driver `wlan_drv_gen4m_6858.ko` (gen4m, "Dual BSD/GPL").

This is a sequenced, go/no-go action plan for getting **AWDL** working on the phone's own
radio — the one transport that reaches iPhones/iPads and current macOS for AirDrop. It builds on
and does not repeat the evidence in:

- `docs/airdrop-findings.md` — all verified on-device evidence.
- `docs/airdrop-awdl-driver-spec.md` — what the driver must add + PoC plan.
- `docs/airdrop-kernel-source-request.md` — the GPL source / build-kit request.

Read those for the raw proof. This document is the plan and the honest risk picture.

---

## Latest milestone — real transfers in both directions passed (2026-11-12)

Phone→Mac returned the72419-byte PNG successfully after enabling normal BLE wake-up
and receiver discovery. Sender accepted/delivered and both exit statuses0; owner
received and viewed image. Owner confirmed checksum correct; raw Mac hash output not captured, so no
independent byte-for-byte comparison claim.
Earlier Mac→phone PNG transfer validated saved size/PNG structure. Same Fixed149
kernel/userspace, no new build; phone recovered to working driver/Wi-Fi/Bluetooth,
no temporary controls/timer. No same-router requirement on the Mac.
Next: optional-addon monitor lifecycle/live receiver selection,
larger/reliability/coexistence tests. Main app remains experimental, no permanent
feature enabled. Earlier milestones/progress below are historical.

## Latest milestone — real Mac-to-phone AirDrop transfer passed (2026-11-11)

Finder visibility and a real72419-byte PNG transfer passed using the guarded
Fixed149 receiver. Offered/saved size matches, PNG chunk checksums and compressed
stream validate; original Mac hash not supplied. Working driver, Wi-Fi and gateway
traffic restored; temporary receiver rules/settings removed. No persistent feature
installed. Detailed hashes/evidence are in the current handoff. Same kernel and
Fixed-only userspace; no rebuild was needed for receiver tests.
Next engineering work: monitor lifecycle/optional-addon integration, reverse and
larger transfers, reliability/coexistence testing. Main app remains experimental.
Older milestone/progress sections below are historical.

## Latest milestone — bidirectional IPv6 confirmed (2026-11-11)

Fixed149 peer discovery and IPv6 round trips now pass. Phone16-byte/384-byte pings
both2/2,0% loss; owner observed actual Mac-initiated384-byte ping replies after a
narrow temporary echo-request firewall rule was added. Rule accepted49 packets;
ConnMan excludes new echo requests by default, explaining earlier reverse failure.
Rule removed and baseline/Wi-Fi/gateway recovery verified. No persistent changes
or new kernel build. Detailed counters and limitations are in the current handoff.
Next: AirDrop receiver advertisement/Finder visibility, then small actual transfer.
Mac loss rate, throughput, long-duration stability and Wi-Fi coexistence remain
unproven. Older progress sections below retain historical results.

## Latest milestone — live Fixed149 AWDL peer discovery passed (2026-11-11)

Same peer present in all6 samples during30-second owly/monitor test. Last periodic
RX236 action/8 DATA/1 malformed, delivered0; controller_rc0. Working driver/Wi-Fi
and gateway traffic restored, temporary test controls removed. Userspace patches
0005/0006 fixed missing GET_INTERFACE frequency and empty ICS ring EOF handling;
Fixed-only static rebuild succeeds with40 radio tests. No kernel rebuild needed.
Next: verify directed DATA and bidirectional IPv6, then receiver advertisement and
transfer. Finder visibility, long-DATA integrity and actual AirDrop remain unproven.
Detailed results and artifact hashes are in the current handoff; earlier progress
sections below are history wherever they conflict with this milestone.

## PROGRESS (2026-11-11) — current gates and next experiment

This section supersedes the historical phase bodies below. Command output and
captures are in `docs/airdrop-findings.md`; resume from `docs/airdrop-codex-handoff.md`.

- **Phase 0: DONE.** Sources and build environment preserved under
  `~/Work/airdrop-work/{src,buildenv}`.
- **Phase 1: build/load/boot operation VERIFIED.** Genuine Android clang r536225
  CRCs require stable symbol generation, CONFIG_MODULE_SCMVERSION and the adaptor
  dependency rebuild. Both 390-entry version tables match. 0002 and 0003 work
  when loaded at boot. Live reload leaves calibration state inconsistent; use a
  guarded boot-time test with preserved working module and automatic recovery.
- **Phase 2: injection implemented and tested.** Vendor commands 90/91 use the
  management queue after patch 0002, avoiding the AP station encryption key.
- **Phase 3: phone TX checks PASS; independent integrity gate still PARTIAL.**
  0002 phone TX records show one unencrypted action and DATA frame each, unchanged
  true length, no retry storm. The original external DATA capture demonstrated
  transmission but was encrypted; it did not establish usable AWDL. Corrected
  decoder shows only 60 valid TX snapshot bytes. Long DATA payload integrity
  needs an independent Mac capture; do not claim full AWDL is achievable yet.
- **Phase 4: PARTIAL — ICS snapshots insufficient; monitor action RX verified below.** 0003 permits the
  promiscuous-filter bit. A 30-second capture on channel 149 saw 32 Mac AWDL
  frames, each caplen 64 / true length 1124, zero complete. This proves the ICS
  snapshot interface is insufficient; it does not prove firmware ignored the
  filter or that full normal host RX is unavailable.
- **0004 host RX candidate: BUILT AND DEVICE-TESTED; gate NOT PASSED.** Adds opt-in AWDL-only
  copies from validated normal host management/raw DATA RX before later station
  forwarding, and six ingress/export counters. It uses separate versioned records
  on the existing capture stream; it does not enlarge firmware snapshots. Driver
  CRCs match in both tables. Guarded boot worked. A 30-second capture saw 26
  validated management / 9 data packets but zero AWDL matches, full host exports
  or drops; ICS saw 34 truncated AWDL frames. Remaining boundary: firmware
  delivery/filtering or earlier host validation. See latest findings.
- **Phase 5: backend/parser BUILT, live AWDL NOT TESTED.** ICS reassembly and
  bounded full-host-frame decoding implemented; four targeted backend tests pass,
  offline C-decoder regression passes, static aarch64 owlyd/owly build succeeds.
  Firmware snapshots of incomplete frames are rejected. owly uses rustls.
- **Phase 6: NOT STARTED.** No discovery, IPv6 link or real file transfer proven.

Latest result: corrected monitor probe (kernel patches0001–0009) exports66 full
1124-byte AWDL MIFs in10s WITHOUT requested scans. Owly validates all19 TLVs in
each. Full action RX is now proven in firmware monitor mode. Management packets
arrive through the raw-data callback; patch0009 handles actual MAC frame types.
Normal promiscuity and action subscription alone were insufficient.

Coexistence is unproven: association remained but gateway ping failed during the
probe and recovered afterward. Fixed-only MediaTek userspace builds are now the
owner requirement (Presence::Fixed, Announce::FIXED, channel149 enforced).38 unit
tests pass and aarch64 builds succeed. No live daemon/discovery run yet.

Next: owner-approved bounded Fixed149 discovery and TX-in-monitor tests, then
AWDL DATA RX/IPv6 and actual file transfers. Use the corrected monitor probe only
with rollback/recovery; it is not yet production radio-mode lifecycle integration.
The phone has been rebooted to the preserved working driver. No register writes.

Do not turn a failed implementation/capture-path test into a hardware-impossibility
verdict. Likewise, do not call AirDrop working without a real Apple file transfer.

---

## Historical starting assumptions — superseded by progress above

Everything AWDL needs is already on this phone **except one primitive: the ability to transmit a
raw 802.11 DATA frame** (injection). Management/action-frame TX reaches the driver, channel
hopping works, a firmware RX sniffer exists (`/dev/fw_log_ics`), and BLE advertising works. The
data-frame block lives in the **generic Linux `cfg80211` core** (`ieee80211_is_mgmt` → `EINVAL`),
**not** in the MediaTek module — the module's TX worker forwards arbitrary caller bytes with no
frame-type check (confirmed by disassembly). SELinux is permissive, there is no kernel lockdown,
and module signing is not enforced, so a rebuilt/modified module loads as root. That makes the
work *possible in principle*. But it is gated on three things outside our control: (a) Jolla must
hand over the kernel build kit + GPL source (nothing starts without it); (b) every module-load
test needs **physical access** to the phone, because it drops Wi-Fi and the ssh link; and
(c) the single make-or-break unknown — **whether the closed MediaTek firmware will actually
transmit a data-typed frame to an arbitrary BSSID** — cannot be answered until after the injection
patch is built and run. If (c) fails, AWDL is impossible on this hardware and the project stops at
the stub. Plan for *many weeks* of specialist kernel work with a real chance of a dead end at
Phase 3.

---

## Ground rules that hold for every phase

- **Distribution.** The AWDL/driver components are a **separate, optional, root add-on**
  (`addons/airdrop/`), never part of the main app. The main app only *detects* them at runtime via
  `AirDropTransport::probe()`. AirDrop stays experimental, off by default, and shows "Unavailable"
  with a specific reason until it genuinely works.
- **Physical access.** Any step that loads or reloads a Wi-Fi module must be done with the phone
  in hand (USB serial / recovery reachable), because a bad module drops Wi-Fi *and* the
  ssh-over-Wi-Fi link, and recovery may need a cable. Never do a first module-load test remotely.
- **No silent breakage of the daily driver.** The phone is someone's actual phone. Keep a known-good
  copy of the stock `wlan_drv_gen4m_6858.ko` and a tested rollback (reflash / `modprobe` the
  original) before each load.
- **Firmware is closed.** We can patch the host driver and the kernel; we cannot change what the
  MediaTek Wi-Fi firmware agrees to do. That asymmetry is the whole risk of this project.

---

## Phase 0 — Obtain the build kit + GPL source from Jolla

**Prerequisite for everything.** No module can be built against this exact kernel without it:
`/usr/src/kernels` and `/usr/src/debug` are empty, there is no `/lib/modules/*/build`, no
`Module.symvers`, no headers, no gen4m source on the device (VERIFIED). `CONFIG_MODVERSIONS=y`
means an out-of-tree build needs matching symbol CRCs, which come only from this build's
`Module.symvers`.

**Steps**
1. Send the request in `docs/airdrop-kernel-source-request.md` to Jolla care/support, citing
   GPL-2.0 source availability for the shipped kernel and the gen4m module. Ask specifically for:
   kernel headers + `.config` + `Module.symvers` for `6.12.38-4k`, the matching arm64
   cross-toolchain, and the GPL source for the kernel **and** the out-of-tree
   `connectivity/wlan/core/gen4m` tree with its `Makefile`/`Kbuild`.
2. In parallel, look for public mirrors: `github.com/mer-hybris`, `github.com/sailfishos`
   (kernel-adaptation-<device>), the Sailfish forum jp2601 thread, the postmarketOS wiki
   `Jolla_Phone_2026_(jp2601)`. (As of this writing no jp2601 kernel repo was found public — the
   device is new.)
3. Confirm the module-signing policy in writing (we already read `SIG_FORCE` unset + permissive
   SELinux + no lockdown on-device, so unsigned modules should load and taint the kernel; a written
   confirmation or a dev signing key removes all doubt).

**Who/what is needed:** Jolla's cooperation (GPL obligation is on our side); a maintainer email
thread; patience for a reply from a new-device vendor.

**Fallback if Jolla will not provide it**
- Reconstruct headers from `/proc/config.gz` if present, plus a vanilla `6.12.38` tree patched to
  match `vermagic`. This is *fragile*: without the real `Module.symvers`, MODVERSIONS CRCs will
  mismatch and the module may refuse to load or crash. Usable only as a last resort and only
  because signing is not enforced.
- Build the gen4m module from the **closest public MediaTek gen4m source** (the driver embeds the
  path `vendor/mediatek/kernel_modules/connectivity/wlan/core/gen4m`; versions are public in
  Android vendor kernel trees). Risk: ABI/struct drift from this exact build.
- Decompile-guided micro-patch: since the cfg80211 *core* is the gate (not gen4m), a very small
  binary patch of the loaded `cfg80211.ko` to relax `ieee80211_is_mgmt` is conceivable, but
  rebuilding `cfg80211` properly still needs the kit. Treat as research, not a plan.

**GATE 0:** We have either (i) the real build kit + source from Jolla, or (ii) a deliberately
accepted fallback toolchain that produces a loadable module. **If neither, stop here.** Document
the request status and keep the stub.

**Honest likelihood:** medium. Jolla is GPL-bound for the kernel; the out-of-tree gen4m tree is
also GPL-licensed per the module's own `license=Dual BSD/GPL`, so the request is well founded. The
main risk is time and a new-vendor support queue, not legal standing.

---

## Phase 1 — Reproduce a clean, unmodified build and load it

Prove the toolchain before changing anything.

**Steps**
1. With the kit from Phase 0, build `wlan_drv_gen4m_6858.ko` **unmodified**. Confirm its
   `vermagic` is exactly `6.12.38-4k SMP preempt mod_unload modversions aarch64` and its MODVERSIONS
   CRCs match the running kernel.
2. With the phone **physically in hand**: back up the stock module; unload the running Wi-Fi module;
   `insmod` the freshly built one.
3. Verify Wi-Fi comes back fully: associate to an AP, `iw dev wlan0 link`, run a ping/throughput
   check, reboot, confirm it re-loads cleanly.

**Who/what is needed:** physical access; a serial/recovery path ready; the stock-module rollback
tested *first*.

**GATE 1:** The clean rebuilt module loads and Wi-Fi works normally (incl. after reboot).
**If it does not load or Wi-Fi is unstable, stop** — the toolchain/kit is wrong; go back to
Phase 0 (likely a `Module.symvers`/config mismatch).

**Honest likelihood:** medium-high *if* the kit is genuine; low with the reconstructed fallback.
This phase exists precisely to catch a bad kit before we blame later failures on the patch.

---

## Phase 2 — Add the injection primitive

Now add raw frame TX. Two implementation options; both need the Phase 0 kit, both are kernel work.

### Option A — new gen4m vendor subcommand `INJECT_FRAME`
Add a vendor nl80211 subcommand `INJECT_FRAME(channel, dwell, frame_bytes)` that calls the module's
existing internal frame-TX worker with the caller's bytes and **no** frame-type check. Disassembly
shows `_mtk_cfg80211_mgmt_tx` already forwards arbitrary bytes into the TX firmware command without
an `ieee80211_is_mgmt` check, so this is likely a **thin wrapper** around an existing path.
- *Pros:* change is contained to the GPL-friendly out-of-tree module; no touching the generic
  kernel; easy to ship as part of the add-on; leaves stock `cfg80211` intact.
- *Cons:* must define a userspace ABI for the subcommand; must handle channel/dwell plumbing
  ourselves.

### Option B — `cfg80211` core patch
Relax the `ieee80211_is_mgmt` check on `NL80211_CMD_FRAME` so data frames pass through to the module
(which already accepts them).
- *Pros:* reuses the *existing* nl80211 `frame` + `remain_on_channel` path OWL/owly expect;
  minimal new ABI; closest to how AWDL tooling already talks to Linux.
- *Cons:* patches the generic kernel, so it ships a modified `cfg80211.ko` (bigger blast radius,
  affects all Wi-Fi); more invasive to distribute; must be rebuilt on every kernel bump.

**Recommendation:** try **Option A first** (contained, add-on-friendly, matches the "separate root
add-on" rule). Keep Option B as the fallback if the internal worker turns out to be awkward to reach
from a vendor subcommand. Either way the *same* firmware question in Phase 3 decides success.

**Steps**
1. Implement the chosen option; rebuild; load with physical access (as Phase 1).
2. Write a minimal userspace injector that sends an **AWDL action (management) frame** via the new
   path, with `remain_on_channel` on a social channel (6/44/149).
3. Put a **monitor-capable laptop** on that channel and confirm it receives the injected frame.

**Who/what is needed:** physical access; a Linux laptop with a monitor-mode Wi-Fi card on the same
channel; a packet capture (Wireshark).

**GATE 2:** A management/action frame injected from the phone is captured by the laptop. This proves
the injection ABI and the TX path work end to end for *management* frames (which the core already
allowed anyway — the point here is to prove our *new path* carries caller bytes over the air).
**If the laptop never sees it, stop and debug the TX path** before spending the Phase 3 attempt.

**Honest likelihood:** medium-high that management injection works (management TX already reaches
the firmware today). The suspense is entirely Phase 3.

---

## Phase 3 — THE critical firmware test: inject a DATA frame

This is the make-or-break gate of the whole project.

**Steps**
1. Using the same injection path, transmit an 802.11 **DATA** frame (type 2) to the AWDL BSSID
   `00:25:00:ff:94:73` on the current/hopped channel, with an LLC/SNAP-encapsulated IPv6 payload
   (the shape AWDL uses).
2. Observe the monitor laptop: is the data frame received over the air, with the right addresses and
   payload intact? Repeat across the social channels and with the main STA both idle and associated.
3. If a cooperative Apple device is available, additionally watch whether it reacts, but the laptop
   capture is the authoritative signal.

**Who/what is needed:** physical access; the monitor laptop; ideally a MediaTek firmware contact to
explain or unblock a refusal (we cannot patch firmware ourselves).

**GATE 3 (make-or-break):**
- **PASS:** the data frame is received over the air. AWDL is *achievable* on this hardware →
  proceed to Phase 4.
- **FAIL:** the firmware silently drops data frames, mangles them, or only sends in test/ATE mode
  (which kills normal Wi-Fi). Then **AWDL is impossible on this phone's radio.** Stop the driver
  route. Keep the stub and the "Unavailable — no AWDL" reason. Record the result so no one repeats
  the effort.

**Honest likelihood:** **unknown and genuinely risky.** The host driver will happily build and
queue the frame; the firmware's willingness to transmit a data-typed frame to an arbitrary BSSID on
the operating channel is undocumented and closed. This single unknown is why the whole project is
speculative. Treat a FAIL here as a plausible, not unlikely, outcome.

---

## Phase 4 — Expose/validate the sniffer RX path (`/dev/fw_log_ics`)

Injection (TX) is half of AWDL; we must also *hear* peers. A firmware sniffer exists
(`priv_driver_sniffer` / `wlanoidSetIcsSniffer` / `kalProcessRadiotap`) delivering radiotap frames
to the char device `/dev/fw_log_ics`. It was not yet drivable on-device because the private-command
ABI did not respond (the gen4m priv commands likely route through the nl80211 vendor `iw_cmd`
subcmds `0x000CE7/0x2455/0x2456`, not `SIOCDEVPRIVATE`). With the Phase 0 **source in hand**, this
ABI can be read directly instead of reverse-engineered.

**Steps**
1. From the gen4m source, identify the exact command to set band/channel and enable ICS sniffing,
   and the `/dev/fw_log_ics` framing.
2. Drive the sniffer; put a real **iPhone/iPad in AirDrop "Everyone"** nearby; capture its AWDL
   action frames (sync/election/discovery) and confirm they decode as AWDL.
3. Confirm the sniffer can run **concurrently** with the main STA association, or document the
   constraint (AWDL must coexist with infra Wi-Fi; if the sniffer forces a mode that drops STA, note
   it as a limitation to solve in Phase 5's channel scheduling).

**Who/what is needed:** a real Apple device in discoverable mode; the gen4m source (makes this
straightforward rather than guesswork).

**GATE 4:** We capture and decode a real iPhone's AWDL frames via `/dev/fw_log_ics`. **If RX cannot
be made to work, AWDL cannot complete** (election and synchronization need to hear peers) — stop or
escalate to the firmware contact. Note: Phase 3's TX result is the harder gate; RX capability is
already strongly indicated by the sniffer's presence.

**Honest likelihood:** medium-high, *given the source*. The sniffer clearly exists; the open
question is concurrency with the STA link.

---

## Phase 5 — Port the AWDL userspace stack onto these primitives

With injection (Phase 3 PASS) + sniffer RX (Phase 4 PASS), AWDL itself is **userspace work, no more
driver changes**.

**Steps**
1. Port **OWL** (`seemoo-lab/owl`, GPL-3.0) or **owly** (`t4t5/owly`, MIT, the `owly-awdl` crate)
   onto our two primitives: our injection path as its TX, `/dev/fw_log_ics` as its RX. owly's
   MIT license is friendlier for the add-on; OWL is the reference and more battle-tested.
2. Implement the AWDL mechanics these libraries already encode: **synchronization** (AWDL
   availability windows / timing), **master election**, and the **channel sequence** hopping across
   social channels 6/44/149 on schedule, driven from userspace at ms precision (using
   `remain_on_channel`/`set_channel`).
3. Bring up an `awdl0`-equivalent interface carrying IPv6 (link-local), so standard IPv6 sockets
   work over AWDL.
4. Validate: two-way AWDL link-local IPv6 reachability with a real Apple device (ping6 over the
   AWDL interface), and stable coexistence with the normal Wi-Fi association.

**Who/what is needed:** a real Apple device for interop; careful timing work; the GPL-3.0 vs MIT
licensing decision recorded for the add-on (OWL being GPL-3.0 affects how the add-on is
distributed — keep it in the separate root add-on, not the main app).

**GATE 5:** Link-local IPv6 works over AWDL to a real Apple device, concurrent with infra Wi-Fi.
**If sync/election never stabilizes**, this is tuning, not a dead end — but budget real time.

**Honest likelihood:** medium. The algorithms are known and implemented upstream; the risk is
timing precision from userspace on this scheduler and firmware, and STA coexistence.

---

## Phase 6 — AirDrop on top + integrate as the root add-on

AirDrop is a protocol over the AWDL IPv6 link — and our userspace AirDrop/LAN server already works
(the hackdrop-go validation showed our mDNS + HTTPS side is correct; macOS 27 just won't talk to
LAN peers and iPhones need AWDL, which Phases 1–5 now provide).

**Steps**
1. Run the existing AirDrop server stack over the `awdl0` interface: mDNS `_airdrop._tcp` announced
   on AWDL, HTTPS endpoints `/Discover` `/Ask` `/Upload`, cpio/gzip payloads.
2. BLE trigger: advertise the Apple manufacturer-data beacon via BlueZ `LEAdvertisingManager1`
   (already works) so Apple devices wake AWDL and discover us, matching real AirDrop discovery.
3. Package everything as the **separate optional root add-on** under `addons/airdrop/`: the patched
   module / vendor subcommand, the AWDL userspace daemon, and the AirDrop glue. Ship it **outside**
   the main app.
4. Wire runtime detection: `AirDropTransport::probe()` detects the add-on's presence and the live
   AWDL capability, and only then flips AirDrop from "Unavailable" to available. Keep it
   **experimental, off by default**, with a precise reason string when unavailable.
5. End-to-end test: send a file **phone → iPhone** and **iPhone → phone**; send to/from a Mac;
   confirm transfers complete and files are intact.

**Who/what is needed:** a real iPhone and ideally a Mac for interop; integration with the existing
`AirDropTransport`.

**GATE 6:** A real bidirectional AirDrop transfer with an Apple device succeeds. Ship the add-on as
experimental; keep the main app's behavior unchanged for users without the add-on.

**Honest likelihood:** medium-high *if* Phases 3–5 passed — the AirDrop layer itself is already
validated on our side; the hard parts were the radio primitives beneath it.

---

## Effort vs. likelihood summary

| Phase | Effort | Needs physical access | Needs Apple device | Likelihood of passing its gate | Kills project if it fails? |
|---|---|---|---|---|---|
| 0 — build kit / GPL source | Low effort, possibly long wait | No | No | Medium (Jolla cooperation) | Yes — hard prerequisite |
| 1 — clean rebuild + load | Low–medium | **Yes** | No | Medium-high (real kit) / low (fallback) | Yes — toolchain gate |
| 2 — injection primitive | Medium (kernel dev) | **Yes** | No | Medium-high | Yes — no TX path, no AWDL |
| 3 — **DATA-frame firmware test** | Low effort, **highest risk** | **Yes** | Optional | **Unknown — the make-or-break** | **Yes — the decisive gate** |
| 4 — sniffer RX | Medium | **Yes** (if reloading) | Yes (iPhone) | Medium-high (with source) | Yes — need to hear peers |
| 5 — AWDL userspace stack | High (timing/porting) | For driver reloads | Yes | Medium | Possibly — tuning vs. dead end |
| 6 — AirDrop + integration | Medium | No | Yes | Medium-high (our side already works) | No — final polish/interop |

**Overall:** this is **many weeks of specialist kernel + wireless work**, gated on (1) Jolla handing
over the build kit/source, (2) multiple physical-access module-load sessions with recovery risk, and
(3) one **unknown firmware behavior** (Phase 3) that cannot be tested until much of the work is
already done.

---

## Current decision point

Phase 0 is resolved; do not repeat missing-kit searches or CRC transplantation.
Use the current handoff's 0004 host-RX test, not the historical Phase-0-first
recommendation. Keep the app unavailable until full host RX, usable TX, live AWDL
and actual transfers pass their respective gates. Preserve the separate optional
root add-on, physical-access approval and rollback requirements throughout.
