# AirDrop completion plan

Updated 2026-11-12. Goal: the Jolla phone appears automatically as an AirDrop target on
any nearby Apple device in Everyone mode (iPad, iPhone, Mac) and sends/receives through
the Media Share app, with honest states and clean recovery. Device: `root@192.168.2.16`,
patched module loaded, owner present. Status legend: [x] done and verified on device,
[~] implemented, needs device verification, [ ] to do.

## Verified so far (Mac, Everyone mode)

- [x] Patched module boots; Wi-Fi associated on ch149; add-on `Probe` → available.
- [x] Add-on owns monitor on/off (vendor 0x5d) with handoff ordering; startup recovery.
- [x] Discovery of the Mac by name with the add-on's own BLE wake.
- [x] Mac → phone receive with Accept, duplicate-name suffix, checksums.
- [x] Phone → Mac send (59 B and 25 MiB / 2 files), Mac-side checksum, honest progress.
- [x] Clean Stop / SIGTERM (lease released, awdl0 down); mDNS goodbye; stable service ID.
- [x] Infrastructure Wi-Fi (gateway + internet) works with monitor on and after Stop.
- Fixed on the way: knock-before-send, BLE during discovery, 120 s Accept wait with
  honest timeout reporting, rediscovery throttle (verifying).

## 1. Any Apple device sees the phone automatically

1. [ ] Diagnose the iPad: does the radio hear its AWDL MAC (owlyd `Peers`), does it reach
   the receiver (`/Discover` on 8771), does mDNS reach it? Decide channel vs protocol.
2. [ ] Fix what the diagnosis shows (candidates: receiver `/Discover` answer contents or TXT
   flags iOS expects; announcing faster/again when a new AWDL peer appears; channel
   schedule). No Apple credentials; Everyone mode only.
3. [ ] Verify listing + receive + send with iPad and Mac, and an iPhone if available.
4. [ ] Peer expiry: emit `PeerLost` for receivers not heard for a while, so a device that
   leaves disappears from the app (today peers only drop on Stop).

## 2. Add-on correctness found on device

1. [~] Rediscovery throttle + pause during sends (confirm FIN-WAIT-2 drops).
2. [ ] Probe honesty: ICS exists on the stock driver too, so prove monitor support with a
   harmless vendor 0x5d probe (invalid arg → -EINVAL on the patched driver) instead of
   ICS presence. Stock driver → `stock-driver`.
3. [ ] Cancel of an accepted receive; per-accept save directory (owly receiver binds one
   directory; move the finished file in the add-on instead).
4. [ ] Receive progress: owly's receiver reports only completion; add byte progress if
   feasible, else keep 0 → total and document.

## 3. App integration on device (devagent)

1. [ ] Build media-shared + UI RPM via sfdk; install on the phone; keep LocalSend/Quick
   Share working.
2. [ ] Run the add-on and owlyd as real system services (D-Bus activation, units), not
   ad-hoc processes; firewall fragment for awdl0 only.
3. [ ] Enable AirDrop in the app (experimental, off by default); devagent screenshots of
   the protocol row, Nearby list with Apple devices, send from app and Share menu,
   incoming dialog Accept/Reject, history, save directory, picture sorting.

## 4. Remaining test matrix

1. [ ] Larger Mac → phone (video), multiple files, repeated; hashes both ends; throughput.
2. [ ] Cancel mid-send and mid-receive; decline; remote leaves mid-transfer (out of range,
   Wi-Fi off); no false success, no partial files left as complete.
3. [ ] App/daemon restart and add-on crash during a session: no leaked radio/monitor/BLE.

## 5. Finish

1. [ ] Docs: handoff, contract, device test plan updated with verified results and limits
   (channel 149 only, throughput ≈2 Mbit/s and why).
2. [ ] Device state decision with the owner: keep the patched module installed or restore
   the baseline (`a883237…`, backed up at `/opt/airdrop-test/` and `.before-airdrop-test`).
   Delete received copies of the owner's recovery-code files.
