# Prompt for Codex: make the Jolla Phone Wi-Fi driver support AWDL fully, including off-grid

Copy everything below the line into Codex. It is self-contained. The working directory should be
`/home/minhdang/Work/jolla-media-share` (the other trees are under `/home/minhdang/Work/`).

---

## ROLE AND MISSION

You are a senior Linux kernel and Wi-Fi driver engineer with firmware/vendor-command experience. Your mission is to
write the kernel-side changes (patches against the MediaTek gen4m Wi-Fi driver of the Jolla Phone 2026) that make
**Apple Wireless Direct Link (AWDL, the transport under AirDrop) work fully and seamlessly, including completely
off-grid**: with the phone connected to NO network, with the phone connected to a router on any channel, and with the
Apple peer (iPhone, iPad, Mac) on the same router, on another router, or on none. Do the real engineering. Do not stop at a
design document, do not hand back a stub, and do not declare something impossible until you have read the relevant
driver code and shown, with file/function/line evidence, why it cannot work. When one design fails, move to the next
one on the ranked list below and continue until something works or every option is exhausted and proven blocked.

The owner's words, which define done: *"Make it support AWDL fully. Work seamlessly off-grid."*

## THE DEVICE AND THE STACK

- Phone: Jolla Phone 2026, SoC MediaTek MT6858, Sailfish OS 5.1, kernel `6.12.38-4k` (aarch64, vermagic
  `6.12.38-4k SMP preempt mod_unload modversions aarch64`). Wi-Fi driver: MediaTek **gen4m**, module
  `wlan_drv_gen4m_6858.ko` (`/lib/modules/6.12.38-4k/`). Interfaces: `wlan0` (station), `ap0`/p2p interfaces may exist.
  The phone has BLE (BlueZ, advertising works) and cellular data.
- AirDrop's AWDL is implemented in USERSPACE by the **owly** stack plus a root add-on:
  `/home/minhdang/Work/airdrop-work/owly` (Rust; patched through `addons/airdrop/owly-mediatek/0001-0018`):
  `crates/owly-awdl` (AWDL node: sync, election, channel sequence, TLVs, unicast/multicast scheduling, per-peer rate
  control), `crates/owly-radio` (the MediaTek backend `mediatek.rs`: opens `/dev/fw_log_ics`, injects frames through
  the driver's vendor commands, Fixed or Shared presence), `crates/owlyd` (system D-Bus radio lease daemon),
  `crates/owly-airdrop` (the AirDrop HTTP/TLS protocol, mDNS, sender, receiver). The add-on `mediashare-airdropd`
  (`addons/airdrop/airdropd`) drives them for the app. The protocol facts are in
  `/home/minhdang/Work/airdrop-work/owly/docs/SPEC.md` (AWDL-* requirements).
- Driver source with every current patch applied: `/home/minhdang/Work/airdrop-work/buildenv/kernel-next/gen4m`
  (pristine upstream tree reference and build kit: `addons/airdrop/kernel/BUILD.md`).
  Existing kernel patches (read all of them, they are your starting point and your API contract):
  `addons/airdrop/kernel/0001..0014*.patch` plus `buildkit/gen4m-buildfix-pkt-cookie.patch`, with `README.md`,
  `BUILD.md`, `TEST-PLAN.md`, `RX-sniffer.md`, and `docs/airdrop-kernel-next.md`. In short, they provide:
  vendor OUI `0x000CE7`: subcmd 90/91 raw frame inject (91 carries a flags byte: bit0 = no ACK), 93 firmware monitor
  enable/disable (the RX path through the ICS sniffer, `/dev/fw_log_ics`), 94 AWDL control (op 1 TX_BATCH with per-frame
  rate, session/watchdog ops, STATUS, off-channel visit), RX metadata records (channel/band/RSSI/timestamps).
- Hardware facts you must respect (all measured on the real phone): every injected frame left at the lowest basic
  rate of the BSS until patch 0011 added per-frame rates; the firmware accepts OFDM 6..54 and HT MCS0-7 rates for
  injected frames (MCS7 works with an Apple receiver); the monitor RX path delivers full 802.11 frames including AWDL
  action frames and data; calibration breaks if the module is live-reloaded (never `rmmod`/`insmod` on the running
  phone; changes take effect after a reboot); the driver module must keep importing ONLY symbols that the stock module
  already imports (390 imports, 0 mismatches in `__versions` and `__version_ext_crcs`; see `BUILD.md`).
- Measured today: with the station associated on the router's channel (channel 44 gives the most overlap with Apple's
  schedule), phone to Mac 0.6-0.8 MB/s, Mac/iPad to phone 2-4 MB/s, because the phone cannot hop channels while
  associated and Apple peers visit its channel only for some of 16 slots.

## WHAT DOES NOT WORK YET (the gaps you must close)

1. **No association, no AWDL.** The radio daemon takes the channel from the associated BSS; frame injection needs a valid
   BSS index; the station MAC provides the hardware ACK; the monitor context assumes the connected AIS. With no network
   there is nothing to ride on.
2. **Single channel.** While associated, the phone stays on the AP channel. Apple peers hop 6/44/149 on a shared 16-slot
   schedule (64 TU per slot, synchronised availability windows); the phone only overlaps when the AP is on one of
   those channels, and then only for the slots the peer spends there. On any other AP channel there is no overlap at all.
3. **No hardware AWDL services.** No kernel/firmware-assisted timing: userspace does sync, scheduling and timing over a
   D-Bus/netlink round trip, no precise availability-window alignment, no hardware ACK/retry for the AWDL address, no
   aggregation, no kernel-side channel schedule.
4. **Recovery model.** Monitor and session lifecycle are partly owned by userspace; the radio daemon's `recover()` is a
   no-op; a crash can leave the monitor on.

## TARGET BEHAVIOUR (acceptance criteria)

A. **Off-grid:** with Wi-Fi not connected to any network (and with the Wi-Fi switch on), a userspace daemon can bring AWDL up
   on channel 44 (default; 6 and 149 selectable), discover and exchange AirDrop with an iPad and a Mac, both ways, at
   least as fast as the associated case, and tear it down so that normal Wi-Fi connects again without a reboot.
B. **Concurrent with an infrastructure link:** with the station associated to a router on ANY channel (including 36, 100,
   etc.), AWDL still reaches Apple peers by visiting the social channels in the peer's schedule slots via bounded
   off-channel visits (extend patch 0014) or a second BSS, with the infrastructure link kept alive (power-save
   signalling to the AP, no disconnect, no data stall longer than a stated bound). Document the maximum measured
   impact on the internet connection and make it configurable.
C. **Hardware-level ACK/retry for the AWDL MAC address** so unicast data is not sent fire-and-forget (today: no-ACK).
D. **Throughput:** per-peer rate selection support from the kernel (rate and retry control per frame, transmit status
   feedback to userspace: delivered/failed counters or per-frame completion where the firmware reports it), frame
   aggregation if the firmware allows (A-MPDU/A-MSDU), batch submit. Target: phone to Apple device >= 2 MB/s on the
   associated channel-44 case and the same off-grid.
E. **Timing:** a kernel-assisted channel schedule: userspace hands the driver a 16-slot sequence and a clock reference
   once; the driver/firmware follows it (channel switching at slot boundaries, TX held to the shared windows), so that
   hopping does not depend on 100 ms userspace latency. If the firmware cannot switch channels at that precision, say
   exactly what precision it can reach (measure with the RX timestamps from patch 0013) and design to it.
F. **Safety:** every mode has a watchdog that restores the normal Wi-Fi state if userspace dies or stops renewing; no mode
   can leave the radio off-channel, the AP link without TX permission, or the monitor on; all new vendor commands
   validate input strictly; nothing runs when the radio is not initialised; behaviour is unchanged unless a new vendor
   command is used (default OFF). The device must always be recoverable by the guarded boot procedure.
G. **Compatibility:** the new module still has `vermagic` `6.12.38-4k SMP preempt mod_unload modversions aarch64`, zero
   modversion mismatches, and zero imports that the stock module lacks. Existing userspace (owly 0001-0018) keeps working
   with the new module unchanged.

## DESIGN OPTIONS TO EVALUATE AND IMPLEMENT (ranked; stop at the first that meets A-G, but prove each rejection)

You must start with a short architecture decision record (ADR) at `docs/airdrop-kernel-awdl-adr.md` that analyses each
option from the driver source, with evidence, then implement the winner. Options:

1. **Own BSS on a social channel (hidden SoftAP / P2P GO / virtual interface) as the AWDL host.** Use the driver's
   AP/P2P/hotspot BSS (the firmware owns it, has a valid BSS index, ACKs frames to its MAC, and can run on a channel
   chosen by us) as the carrier: use its MAC as the AWDL address, inject through it (extend `wlanoidInjectRawFrame` to
   accept a BSS selector), monitor through it, and set its channel to 6/44/149. This is the most promising off-grid path.
   Investigate: concurrency matrix (docs mention STA + P2P / STA + NAN combinations at `docs/airdrop-findings.md` ~L103,
   vendor `MTK 0x54` capability blob), the AP/P2P channel selection code (cnm/CNM channel management, `cnmUpdateDbdcSetting`,
   `p2pFuncStartGO`/hotspot start, DBDC and MCC/time-sliced multi-channel behaviour), how to bring it up without hostapd
   from the kernel (a vendor command that starts the BSS directly, because userspace tooling on Sailfish is minimal),
   and how TX/RX of non-beacon frames to a non-associated peer works on that BSS (the peer is not a station of our BSS).
2. **Virtual station interface with its own MAC and channel context (second AIS/virtual STA)** if the driver supports it.
3. **Extend the existing 0014 off-channel visit into a full scheduler** for the associated case (criterion B): the
   firmware's AIS remain-on-channel with proper PS-NULL signalling, bounded dwell, return-to-home guarantees, a slot table
   from userspace, and an in-kernel timer to hit slot boundaries.
4. **Ride on the driver's NAN stack** (the module contains Wi-Fi Aware: discovery, data path, `NanEnableNDPE`, `NanEnable6g`,
   a NAN netdev). NAN has its own synchronised discovery windows on channel 6/44/149 and a firmware-handled data path.
   Evaluate honestly whether NAN's SDF/NDP frames can carry or schedule AWDL, or whether NAN's synchronisation could be
   used only as a channel/timing mechanism with raw injection. If AWDL cannot interoperate with NAN, say so with evidence.
5. **Monitor-only receive plus injected transmit on a plain monitor/ad-hoc interface with software ACK**: only as a
   last resort and only if you can show the firmware can ACK in time (SIFS is microseconds: almost certainly not
   feasible in software; prove or discard).
6. **Anything else the driver offers that you find in the source** (IBSS/ad-hoc support in `iw list`, Wi-Fi Direct
   with a fixed operating channel, `CMD_ID_*` firmware commands for channel/ROC/PS), with the same evidence standard.

For every option record: required driver functions to touch (file:function), firmware commands used (name and id as in
the source), what it needs from userspace (new vendor command layout), risks (firmware asserts, calibration, recovery),
expected performance, and a cheap on-device experiment that would validate the key assumption.

## HOW TO WORK

1. **Read first, then plan.** Read every existing patch and doc listed above and the driver files they touch. Map the
   driver paths that matter: `os/linux/gl_vendor.c` (vendor commands), `os/linux/gl_cfg80211.c`, `gl_init.c`,
   `mgmt/ais_fsm.c`, `mgmt/p2p_*`, `mgmt/cnm*.c` (channel/DBDC management), `mgmt/rlm*.c`, `nic/nic_tx.c`, `nic/nic_rx.c`
   (ICS export `nicRxExportAwdl`), `common/wlan_oid.c`, the NAN sources, and the firmware command definitions. Use
   `rg`/`grep` heavily; cite file, function and line numbers in the ADR.
2. **ADR before code** (see above), with a go/no-go gate for each option, then implement. Keep changes minimal and
   additive; every new behaviour sits behind a NEW vendor subcommand or op, default OFF. Do not alter the behaviour of
   existing commands 90/91/93/94 ops that userspace uses today.
3. **Numbered patches.** New kernel patches `addons/airdrop/kernel/0015-...patch`, `0016-...`, one logical change each,
   applying cleanly in order on top of 0001-0014 (and the buildfix) against the pristine gen4m tree (verify with
   `patch -p1 --dry-run` on a pristine checkout; the builds must be reproducible from the patch series). Each patch has
   a header comment describing the vendor ABI (command id, op, payload layout, replies), validation rules, watchdog and
   recovery behaviour, and `UNTESTED ON DEVICE` until a device test passes.
4. **Build** with the kit exactly as `addons/airdrop/kernel/BUILD.md` says (Android clang r536225,
   `KBUILD_GENDWARFKSYMS_STABLE=1`, `CONFIG_MODULE_SCMVERSION=y`, genuine matching `__versions` and
   `__version_ext_crcs` tables, no CRC transplants), produce stripped candidate modules under
   `/home/minhdang/Work/airdrop-work/out/kernel-next-<topic>/` with SHA-256s and verify: vermagic, 390-entry tables with
   0 mismatches, **zero undefined symbols that the stock module does not import** (avoid new kernel API calls whose
   symbols the stock module lacks; check every new function against the stock module's import list; use only
   facilities already imported). Compile warnings in code you touched must be fixed.
5. **Host tests.** Where logic is pure (payload validation, slot-table maths, rate maps, timer arithmetic), extract it to
   a host-compilable test (as the existing patches' host test of the TX validator did: ASan/UBSan run) and run it.
6. **Userspace support.** The kernel is useless without a client. Provide the owly-side changes as new numbered owly patches
   in `addons/airdrop/owly-mediatek/0019+` (against `/home/minhdang/Work/airdrop-work/owly`): a `standalone` presence for
   the MediaTek backend (mediatek.rs / owlyd probe: available when not associated, channel selection with default 44),
   use of the new vendor commands (BSS selector, slot table, TX status, ACK control), and add-on probe/reason updates
   (`addons/airdrop/airdropd/src/main.rs`: replace `not-associated` with an available standalone state; keep the weak-channel
   hint logic). Add unit tests (`cargo test --offline -p owly-awdl -p owly-radio -p owly-airdrop`). The two
   `tests/native` and `tests/rtnl` tests fail on the development PC only because unprivileged user namespaces are blocked.
7. **Device tests, only with the owner's explicit approval each time.** The phone is reachable over USB (root@192.168.2.16;
   the USB interface name on the host changes after every reboot: find the `enx...` interface that answers). Never
   live-reload the module. Use the guarded boot procedure in `addons/airdrop/kernel/TEST-PLAN.md` and
   `addons/airdrop/tools/boot-test-rollback.sh` (candidate module on disk, rollback timer service, owner present, USB
   recovery available, back up the installed module first: currently installed `wlan_drv_gen4m_6858.ko` has SHA-256
   starting `b2fc2ab0` and the previous known-good starts `1895f7c1`; the stock module starts `a883237a`). Start with the
   cheapest experiments that validate assumptions (for example: can a SoftAP/P2P BSS be started on channel 44 while the
   station is disconnected, does vendor-91 injection on it get ACKed by a Mac, does the ICS sniffer deliver AWDL frames
   from that context). Record results as evidence. Stop on any firmware assert, panic, boot loop or unrecovered Wi-Fi.
   The owner runs the Mac/iPad side; give exact steps.
8. **Honesty.** Separate clearly: verified on the PC (built, host-tested), verified on the phone, inferred from source,
   unknown. Never claim a behaviour works on a device you did not test. Quote real test output.

## HARD CONSTRAINTS

- No new imports beyond what the stock module already imports (see 4); no module reload on the phone; no register writes
  to the Wi-Fi chip; do not disable or bypass regulatory/DFS/TX-power rules (channel 44 and 149 are allowed in the
  phone's regdomain only as the firmware allows; if a channel is not permitted, report it, do not override).
- Defaults unchanged: a driver with the new patches behaves exactly like today until userspace uses a new command.
- All new vendor input is validated (lengths, ranges, channel whitelist 1-13/36-64/100-144/149-177 and specifically the
  AWDL social channels 6, 44, 149 for the new commands), bounded (dwell, counts, queue depth) and rate limited.
- Every new mode has a kernel watchdog that returns the radio to the normal state without userspace.
- Keep the code in the vendor-driver style, no unrelated refactors, no formatting churn.
- No git commits or pushes unless the owner asks. No AI attribution anywhere: no `Co-Authored-By`, no "generated by"
  lines, no mention of any AI tool in code, comments, patches, documents or commit messages.
- Do not touch the app (`src/`, `ui/`) or the share plugin: other work is in progress there.

## DELIVERABLES

1. `docs/airdrop-kernel-awdl-adr.md`: the evidence-based option analysis and decision.
2. New kernel patches `addons/airdrop/kernel/0015+` and updated `BUILD.md`, `README.md`, `TEST-PLAN.md` (new stages with
   guarded boot steps, owner approval gates, what to record, recovery), and `docs/airdrop-kernel-next.md` additions.
3. Built candidate modules with SHA256SUMS and a verification log (vermagic, modversions, import check, host tests).
4. Owly patches `0019+` and add-on changes for the standalone mode, with passing unit tests.
5. A device test report template filled as far as you have run (nothing invented), and a clear list of the next
   experiments for the owner with expected outcomes and stop conditions.
6. A final summary: what works, what was verified where, the exact remaining risks, and the recommended order of device tests.

## IF YOU GET STUCK

Do not stop at the first obstacle. Typical blockers and the expected response: no valid BSS without association -> try
option 1 or 2 (own BSS); firmware refuses injection on the AP BSS -> find which BSS/STA record the TX path needs and create
it from the driver; cannot switch channels fast enough -> measure the achievable precision and design the schedule to it;
NAN frames not interoperable -> use NAN only for timing if that helps, otherwise discard with evidence; a symbol the stock
module does not import is needed -> find an equivalent that is imported or reimplement the small function locally.
Report blockers with evidence and propose the next best path in the same reply, then keep going.
