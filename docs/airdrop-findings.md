# AirDrop findings (Jolla Phone 2026)

Date: 2026-11-10. Device: ssh root@192.168.2.16, kernel 6.12.38-4k, aarch64, MediaTek MT6858.
Only read-only commands were run on the phone. Nothing was loaded, created, installed or changed. No Apple device was involved, so no AirDrop transfer has been attempted.

VERIFIED = seen in command output on the phone. UNVERIFIED = inferred or read elsewhere.

## Verdict

Real AirDrop is not possible on this phone's own radio, and there is no confirmed route through a USB dongle. The honest result is route (d): keep the stub and show "Unavailable" with a reason. Routes (b) and (c) need hardware the owner has not confirmed.

## Route (a): AWDL on the built-in Wi-Fi

Result: not possible. Evidence from `iw phy` and `iw dev`:

- VERIFIED: supported interface modes are managed, AP, P2P-client, P2P-GO. There is no monitor, no mesh, no OCB and no NAN. `iw list | grep -c NAN` returns 0.
- VERIFIED: nl80211 commands include `frame`, `frame_wait_cancel`, `remain_on_channel`, `tdls_mgmt`, `testmode`, `set_channel`. So management frames can be sent and received on an existing interface. No command creates a raw-frame or monitor interface.
- VERIFIED: the Wi-Fi driver is the vendor module `wlan_drv_gen4m_6858` (out of tree, flagged `OE`), loaded on top of `cfg80211`. `mac80211` is loaded too, but nothing uses it (0 users).
- VERIFIED: interfaces are wlan0 (managed, connected to JollaGuest), p2p0 and p2p1 (P2P-client).
- Reasoning (UNVERIFIED as a hard limit): AWDL needs the radio to hop channels on a synchronised schedule and to send and receive custom 802.11 frames, including data frames with Apple's own framing. owly and OWL do this with monitor mode and injection, or with Apple's Broadcom firmware. The MediaTek firmware is closed and exposes neither. Management frame TX through `frame` does not give the data-frame injection or the channel timing AWDL needs. Nobody can prove it without the firmware source, but nothing visible on this driver supports it.
- The brcmfmac-awdl patches cannot help: they only work if the Broadcom firmware advertises AWDL.

## Route (b): USB Wi-Fi dongle through OTG

Result: not confirmed, and the kernel is against it.

- VERIFIED: the phone has a USB host stack loaded: `xhci_mtk_hcd_v2`, `mtu3`, `tcpc_mt6379`, `usbmon`. Type-C port0 reports `data_role: host [device]` and `power_role: source [sink]`, so role switching exists.
- VERIFIED: at the time of the check the port was in device role, with a partner that is `not_dfp` (the Mac or PC cable), and `/sys/bus/usb/devices` was empty. No dongle was tested because none is plugged in. Whether host mode works with an OTG adapter is UNVERIFIED.
- VERIFIED: the kernel has no USB Wi-Fi drivers. Under `/lib/modules/6.12.38-4k` the only network drivers for USB are Ethernet and CDC ones (`r8152`, `ax88179_178a`, `asix`, `aqc111`, `cdc_ncm`, `cdc_ether`, `rtl8150`). There are no mt76, rtw88/89, rtl8xxxu, ath9k_htc, carl9170, rt2800 or brcm modules.
- VERIFIED: `CONFIG_WLAN=y` with only the Microchip, PureLiFi and Silabs vendor groups enabled. The other vendor groups (the ones that contain mt76, Realtek, Atheros, Ralink) are not enabled.
- VERIFIED: `CONFIG_MODVERSIONS=y`, `CONFIG_MODULE_SIG=y` (`CONFIG_MODULE_SIG_FORCE` is not set). A dongle driver would have to be built out of tree against this exact vendor kernel (headers and `Module.symvers` are needed). I did not look for them in the SDK or on the phone. Unsigned modules would probably load and taint the kernel, but that is UNVERIFIED.
- Even with a driver, the add-on would need root, a loaded module, a monitor-capable chip supported by owly or OWL, and the phone's Wi-Fi staying connected. None of this is tested.

To go further the owner would need to supply: a USB-C OTG adapter and a specific dongle (owly's supported list), and agree to loading an out-of-tree module on the phone.

## Route (c): LAN-only AirDrop

Not tested. It needs a Mac with `BrowseAllInterfaces` set, or another instance of airdrop-for-everything, on the same network. iPhones cannot be reached without AWDL. The phone is on the JollaGuest network, where device-to-device traffic is known to work (LocalSend and Quick Share). The owner has no Mac or iPhone, so there is nothing to test against.

## BLE trigger

VERIFIED earlier: BlueZ exposes `LEAdvertisingManager1` on hci1. UNVERIFIED: whether an Apple device reacts to an advertisement from this phone. It needs an iPhone or Mac.

## What the app shows

The existing `AirDropTransport::probe()` returns `Unavailable("no-awdl", "Wi-Fi has no AWDL")`. This is truthful and matches the evidence above. No code change is needed now. The add-on package, `addons/airdrop/`, was not started: there is no working route to package.

## Open questions for the owner

1. Is any Mac, or an iPhone, available for a test? Without one only route (b)'s hardware questions can be explored, and no transfer can be claimed.
2. Is there a USB-C OTG adapter and a candidate Wi-Fi dongle to plug in? Plugging one in would let me read `/sys/bus/usb/devices` and the typec role without changing anything.
3. Is it worth looking for the vendor kernel headers to build a dongle driver? It is a large effort with low odds.

## Research update (web, UNVERIFIED unless stated)

- Google shipped Quick Share to AirDrop interop on the Pixel 10 (Nov 2025). It works only with the iPhone in "Everyone for 10 minutes", is described as "direct and peer-to-peer", and Google's own posts do not name the transport (AWDL, Wi-Fi Aware or LAN). Sources: https://blog.google/security/android-quick-share-support-for-airdrop-security/ , https://9to5google.com/2025/11/20/android-quick-share-airdrop-pixel-10/
- Whether it uses Wi-Fi Aware (NAN) or AWDL is disputed by commenters and not settled: https://news.ycombinator.com/item?id=45994854
- Consequence for this phone (VERIFIED: `iw list` shows no NAN): if the bridge needs Wi-Fi Aware, the Jolla Phone's driver cannot do it either.
- Only open lead: iPhone in "Everyone for 10 minutes" on the same infrastructure Wi-Fi. airdrop-for-everything's README says Apple devices are not discoverable that way. Not tested, needs an iPhone.

## hackdrop-go code review (VERIFIED by reading commit 5c7ebb79 in full for pkg/transport)

Repo: https://github.com/PanickyNarwhal/hackdrop-go (MIT, alpha). Its "virtual AWDL and NAN" is not a way around missing hardware:
- `awdl/awdl.go`: `Start()` only runs a timer that rotates a channel number (6, 44, 149) every 110 ms. It never touches a radio. `Interface()` returns the error "virtual awdl0 interface not bound to raw monitor radio yet".
- `awdl/driver_linux.go`: lists interfaces under /sys/class/net and builds a radiotap plus 802.11 action frame as bytes. Nothing sends it. No AF_PACKET socket, no nl80211 call, no monitor mode anywhere in the tree (grep).
- `Status()` hardcodes `HardwareSupported: true`, so its own status output is not evidence.
- `wifiaware/nan.go`: builds and parses NAN service-discovery frames only. The nl80211 NAN start is a label string, not a call.
- Only the LAN part is real (mDNS, HTTPS on 8770, BLE advert code, cpio/plist). That is the same LAN-only route as before, tested by the author only against Macs.

## Driver reverse engineering (2026-11-11), static only

Input: /lib/modules/6.12.38-4k/wlan_drv_gen4m_6858.ko copied to the PC (8.3 MB, aarch64, not stripped). Analysis is `strings` and symbol names only. Nothing was run on the phone's radio. All of this is VERIFIED as "present in the binary" and UNVERIFIED as "works on this phone".

- Wi-Fi Aware (NAN) is compiled in: about 3100 NAN strings, and symbols such as `mtk_cfg80211_vendor_nan`, `mtk_cfg80211_vendor_ndp`, NAN publish/subscribe/follow-up events, NDP (data path) request/response/end, NAN data-path security (WPA state machine), a NAN netdev (`nan_netdev_ops`), `NanEnableNDPE`, `NanEnable6g`, and the log text "NAN fgIsNANfromHAL set".
- It is controlled through nl80211 vendor commands (the Android Wi-Fi HAL interface), not through standard nl80211 NAN. That explains why `iw` shows no NAN: the standard interface does not advertise it.
- A packet sniffer exists as a driver private command (`priv_driver_sniffer`, `wlanSetIcsSniffer`, `kalProcessRadiotap`). So receive with radiotap headers may be reachable without a monitor interface. UNVERIFIED.
- Raw management frame TX/RX exists via nl80211 (`frame`, seen earlier). No AWDL strings (count 0).
- Public references for the vendor protocol: Google OUI 0x001A11 and the NAN subcommand block of the Android vendor enum (same family as https://coral.googlesource.com/mt7668-wifi-mod/+/450e54610875ee0523a7d5fec812b6b0314bc708/os/linux/include/gl_vendor.h). The exact MediaTek subcommand ids for this build are not yet extracted.

Consequence: the earlier verdict "no NAN" is only true for the standard interface. The hardware and driver may do Wi-Fi Aware. This matters only if iPhones talk AirDrop over Wi-Fi Aware, which is unconfirmed (see the research section; Google does not say which transport its bridge uses).

### Vendor command table (VERIFIED, decoded from `mtk_wlan_vendor_ops` in .rodata plus its relocations, 46 entries of 56 bytes)

Relevant entries (vendor OUI, subcommand, flags, handler, attribute policy):

| OUI | subcmd | flags | handler | policy |
|---|---|---|---|---|
| 0x001A11 (Google) | 0x0002 | 0x3 | get_supported_feature_set | none (read-only) |
| 0x000CE7 (MediaTek) | 0x000C | 0x7 | mtk_cfg80211_vendor_nan | none: raw message blob (QCA-style `fwHeader`, per strings) |
| 0x000CE7 | 0x0051 | 0x7 | mtk_cfg80211_vendor_ndp | mtk_wlan_vendor_ndp_policy, maxattr 35 |
| 0x001374 (QCA) | 0x0051 | 0x7 | mtk_cfg80211_vendor_ndp_qca | same policy |
| 0x000CE7 | 0x0053 | 0x3 | get_chip_capabilities | none |
| 0x000CE7 | 0x2454 / 0x2455 / 0x2456 | 0x7 | string_cmd / iw_cmd / iw_cmd_driver | driver private commands; likely the way to reach `priv_driver_sniffer` |

flags 0x3 = needs wdev + netdev; 0x7 = also needs the interface running.
Not yet decoded: the message ids inside the raw NAN blob (needs disassembly of mtk_cfg80211_vendor_nan, 16 KB).

### Live read-only queries (2026-11-11, VERIFIED)

Tool: a 120-line raw-netlink program (NL80211_CMD_VENDOR, no vendor data), built with the SDK, run as root from /home/defaultuser, deleted afterwards. wlan0 stayed connected before and after (`iw dev wlan0 link`; the phone was on SSID "CatchMelfYouCan" this time, not JollaGuest).

- Google 0x001A11 / 0x02 (supported feature set): `0xc489341a`. Decoded with the Android WIFI_FEATURE_* bits: INFRA_5G, P2P, SOFT_AP, PNO, TDLS, TDLS_OFFCHANNEL, LINK_LAYER_STATS, RSSI_MONITOR, CONTROL_ROAMING, SET_TX_POWER_LIMIT, P2P_RAND_MAC, bit 31. **The NAN bit (0x40) is not set.**
- MediaTek 0x000CE7 / 0x54 (chip concurrency matrix, 1160 bytes): 4 combinations. The 4th reads max 2 interfaces, limits {1 x type 0x1}, {1 x type 0x8}. If the masks follow the Android order (STA=bit0, AP=bit1, P2P=bit2, NAN=bit3), that is "STA + NAN". Layout inferred, UNVERIFIED.
- MediaTek 0x000CE7 / 0x53 (chip capabilities): three attributes, values 0xffffffff, 0xffffffff, 4. Meaning unknown.

Reading: the driver has NAN code and its concurrency table lists a NAN interface, but it does not advertise NAN in the feature set. NAN may be switched off by configuration (strings mention `NanEnable6g`, `fgIsNANfromHAL`, `ucNanVendorIoctl`), or the firmware may not support it. Telling these apart needs either the driver's wifi.cfg options or an enable attempt, which touches the radio and needs the owner's OK.

### Config and vendor image check (2026-11-11, read-only, VERIFIED)

- No `wifi.cfg` anywhere on the root filesystem (`find / -xdev -name wifi.cfg`), so the driver runs on built-in defaults. The driver does look for `wifi.cfg`, `txpowerctrl.cfg` and `PwrCfg*.cfg` (strings).
- Wi-Fi NVRAM descriptors: /vendor/etc/wifi/nvram/wfnv_desc_{data,map}_soc70.bin. No separate Wi-Fi RAM code file in /vendor/firmware (only BT, MCU, FM).
- **The vendor (Android BSP) image declares Wi-Fi Aware**: /vendor/etc/permissions/android.hardware.wifi.aware.xml contains `<feature name="android.hardware.wifi.aware" />`. Android sets this only when the device ships with working NAN.
- The Android Wi-Fi HAL is on the phone (/vendor/lib64/libwifi-hal.so, /vendor/bin/hw/android.hardware.wifi-service-lazy) but is not running; connman drives nl80211 directly. Driver strings say NAN is turned on from the HAL (`fgIsNANfromHAL`). That fits the feature bit being off: nothing on Sailfish ever enables NAN.
- Next static step: libwifi-hal.so contains the exact NAN message format the driver expects (enable, publish, subscribe, data path). Copy and read it on the PC.

## Step A result (2026-11-11): AirDrop interop uses AWDL, not Wi-Fi Aware

- VERIFIED: NetSPI's security review of Google's Quick Share-AirDrop bridge (https://www.netspi.com/wp-content/uploads/2025/11/google-feature-review-report.pdf, linked from Google's blog), text extracted with pdftotext. Its Pixel logs show Google's AirDrop component ("Mosey") on its own interface `mosey0` answering `POST /Ask` from a peer at `[fe80::5c8f:a4ff:fe8e:3e84%awdl0]`, `User-Agent: AirDrop/1.0`, sender model "OpenDrop". OpenDrop only speaks AirDrop over AWDL (through OWL), so the Pixel's link reached an AWDL peer. Discovery in the log is BLE with Apple manufacturer data (company id 76).
- The report contains no "Wi-Fi Aware" or "NAN" (grep).
- Secondary: a reader on 9to5Google reports Pixel 10 AirDrop working with an iPhone 13 Pro on iOS 18.5, which has no Wi-Fi Aware AirDrop (https://9to5google.com/2025/11/21/googles-airdrop-support-for-pixel-10-likely-exists-because-of-the-eus-apple-ruling/). Android Authority calls AWDL on the Pixel "the ongoing theory".
- No primary source ties iPhone AirDrop to Wi-Fi Aware.

Conclusion: the Pixel 10 does AWDL itself (in its own Wi-Fi firmware/driver). The plan's step A gate says: if AirDrop needs AWDL, stop the NAN route. Stopped. The NAN findings above stay valid for other uses (for example a Quick Share Wi-Fi Aware upgrade between Android phones), but they do not lead to AirDrop with iPhones.

## Step C result (2026-11-11, live, read-only): the firmware answers NAN requests

Command: `vq wlan0 ce7 c 1102080000000100 3` (NAN capabilities request: msgVersion 1, msgId 33, msgLen 8, handle 0, transactionId 1), run as root from /home/defaultuser, deleted afterwards. wlan0 stayed connected (`iw dev wlan0 link` before and after).

- Reply ack 0, then a vendor event (OUI 0x000CE7, subcmd 0x0C, ifindex 34) with a NAN message `21 02 58 00 00 00 01 00`: msgId 34 = capabilities response, length 88, transactionId 1, status 0.
- Payload read with the Qualcomm NanCapabilities field order (UNVERIFIED mapping): 1 cluster, 2 publishes, 2 subscribes, service name 255, match filter 255/510, service info 255, 1 NAN data interface, 2 NDP sessions, app info 512, 1024 security context bytes.
- So NAN is alive in the firmware, even though the Android feature bit is off. VERIFIED.
- This does not change the step A result: AirDrop interop runs over AWDL, so this does not reach iPhones. It is useful for a Wi-Fi Aware link between Android phones (for example a Quick Share bandwidth upgrade).

## Step D result (2026-11-11, live, owner approved): NAN enable and disable work, Wi-Fi stays up

Messages (vendor OUI 0x000CE7, subcmd 0x0C, raw data; header = u16 (msgId << 4 | version 1), u16 msgLen, u16 handle, u16 transactionId; TLV = u16 type, u16 length, value, no padding; format read from /vendor/lib64/libwifi-hal.so `putNanEnable`, `putNanDisable`, `addTlv`):
- Enable, msgId 22: `6101 1900 0000 0200` + TLV 0x100F cluster-id-low `0000` + TLV 0x1010 cluster-id-high `ffff` + TLV 0x100E master preference `02`.
- Disable, msgId 24: `8101 0800 0000 0300`.

Observed (VERIFIED, `vq` output):
- Enable: ack 0; events msgId 23 (enable response, transactionId 2, status 0); msgId 16 discovery-engine events with TLV 0x3000 (own NAN MAC 5a:56:a8:c1:49:7e) and TLV 0x3001 (started a cluster, same id); also vendor events subcmd 0x0E and 0x08 (not decoded).
- A new interface `aware_data0` appeared (`/sys/class/net`, `iw dev`), the NAN data interface.
- Disable: ack 0; msgId 26 (disabled indication) and msgId 25 (disable response, transactionId 3, status 0). `aware_data0` was gone afterwards.
- wlan0 stayed connected to the same AP before, during and after (`iw dev wlan0 link`). The tool was deleted from the phone.

So Wi-Fi Aware runs on the Jolla Phone alongside the normal Wi-Fi connection, enabled from user space with no kernel or firmware change. This still does not reach iPhones for AirDrop (step A: AWDL). Step E (looking for an iPhone over NAN) needs an iPhone and, given step A, is expected to find nothing.

## Route (c) test: Mac on the same Wi-Fi (2026-11-11, in progress)

Setup: MacBook (macOS 27, Apple Silicon) at 192.168.31.144, Jolla at 192.168.31.124 on Wi-Fi "CatchMelfYouCan". Mac: `defaults write com.apple.NetworkBrowser BrowseAllInterfaces 1`, AirDrop set to Everyone. Jolla: hackdrop-go commit 5c7ebb79 (MIT), reviewed (no deps; safe cpio extraction; BLE part calls hcitool, absent on the phone), cross-built with Go 1.23.4 (CGO off), run as defaultuser with `--cli`. The phone firewall already accepts TCP/UDP 1024-65535 on IPv4 and IPv6, so nothing was changed.

VERIFIED on the Mac (owner's terminal output):
- `dns-sd -B _airdrop._tcp` lists instance a4e027f4492a on interface 14.
- `dns-sd -L` resolves it to JollaPhone2026.local.:8770, TXT flags=1023.
- `dns-sd -G v4v6` gives 192.168.31.124 and fe80::5256:a8ff:fe07:4e%en0.
- `curl -k -X POST https://192.168.31.124:8770/Discover` gets TLS 1.3 and HTTP 200 with a 326-byte body.

Observed: Finder's AirDrop window listed JollaPhone2026 once and a send was attempted, but nothing arrived (`~/Downloads/HackDrop` empty). Later the window showed "No People Found". Watching conntrack on the phone for 40 s with the window open showed no connection from the Mac to 8770/8771. So the Mac discovers and can reach the phone, but sharingd does not contact it. Suspects: macOS 27 handling of BrowseAllInterfaces, or sharingd waiting for a Bluetooth AirDrop hint first (hackdrop's BLE advertising cannot run on the phone).

Result (same day): INVALID TEST, see the correction below. Original notes:
- The sharingd log (owner's `log stream`) shows macOS 27 AirDrop on the new Network.framework stack (`AirDropNW`, metrics `"legacy" : false`). Its Bonjour browser ran, the session ended with `"totalPeersDiscovered" : 0`, and endpoint "validation" dropped the phone. The reasons are redacted (`<private>`).
- After `killall sharingd` and reopening the AirDrop window, still "No People Found". A 3-minute conntrack watch on the phone saw no connection from the Mac to 8770/8771.
- The Mac does not advertise its own `_airdrop._tcp` on Wi-Fi (`dns-sd -B` listed only the phone), so Jolla-to-Mac over the LAN has no target either.
- The single early sighting of JollaPhone2026 in Finder could not be reproduced and no transfer ever reached the phone.
- Cleanup: hackdrop stopped and deleted from the phone with its log and empty download folder. The owner should undo the Mac setting: `defaults delete com.apple.NetworkBrowser BrowseAllInterfaces`.

## Overall verdict (2026-11-11)

No route gives AirDrop on this phone today:
- (a) AWDL on the phone radio: not possible (no AWDL, no monitor mode).
- Wi-Fi Aware: works on this phone (VERIFIED enable/disable), but AirDrop interop runs over AWDL (NetSPI logs), so it does not reach Apple devices.
- (b) USB dongle: the kernel has no USB Wi-Fi drivers; untested.
- (c) LAN to a Mac: NOT YET TESTED PROPERLY (BrowseAllInterfaces was never set, see correction). Discovery and the phone's server work.
Keep the stub: AirDrop row "Unavailable" with reason "no AWDL".

### Correction (2026-11-11)
`defaults delete com.apple.NetworkBrowser BrowseAllInterfaces` on the Mac answered "Domain 'com.apple.NetworkBrowser' not found", so the setting was never written and the route (c) test above ran without it. The "filtered out" result is what stock macOS does and says nothing about BrowseAllInterfaces on macOS 27. Re-run with the setting confirmed by `defaults read com.apple.NetworkBrowser BrowseAllInterfaces` (must print 1).

### Second look (2026-11-11)
- The first Finder sighting showed the name "JollaPhone2026". The mDNS instance name is only "a4e027f4492a", and AirDrop shows the ReceiverComputerName from the /Discover reply. So the Mac must have completed /Discover over the LAN at least once (inferred from the protocol, not logged). The conntrack check that found nothing ran minutes later, after any entry could have expired.
- hackdrop `--cli` never accepts: `autoAccept` defaults to false (pkg/daemon/coordinator.go) and the CLI has no way to answer, so /Ask waits 60 s and replies "Declined by user" (pkg/airdrop/protocol.go handleAsk). That explains "file sent, nothing arrived" on the first try.
- With BrowseAllInterfaces really set (`defaults read` printed 1) and sharingd restarted, the Mac share sheet did not list the phone and the Mac made no connection in 5 minutes. So the setting is not what made the first sighting work; something else differs. Next: an instrumented hackdrop build (request and mDNS logging, `-accept`) to compare a working try with a failing one.

### Diagnosis with the instrumented build (2026-11-11 13:20-13:30)
hackdrop patched locally (scratchpad copy, not shipped): `-accept` flag, logging of every HTTP request and of every mDNS packet mentioning AirDrop or from the Mac's IP. VERIFIED from its log on the phone:
- The Mac (192.168.31.144 and its fe80 address) sends `_airdrop._tcp.local` PTR browse queries on Wi-Fi (5 + 5, some 118 bytes long, i.e. with known answers), so with BrowseAllInterfaces=1 it really browses the LAN. hackdrop answers each with its full record set.
- The Mac also resolves `77c2d23b740a._airdrop._tcp.local` on Wi-Fi. An mDNS probe from the phone (one-shot QU queries for `_airdrop._tcp` PTR and that instance's SRV/TXT) got no answer from anyone, so 77c2d23b740a is not on the Wi-Fi; most likely one of the owner's Apple devices seen over AWDL.
- Zero HTTPS requests reached hackdrop (`req start` count 0) while Finder's AirDrop window was open.

So the chain is mDNS browse OK, answer OK, then sharingd never calls /Discover. The block is inside sharingd's endpoint validation on macOS 27. The one earlier session where JollaPhone2026 appeared is the key comparison; its record is in the Mac's unified log (`log show` for 12:50-13:00).

### Mac log history settles it (2026-11-11 13:40)
- Owner's `log show` for 12:56-13:05 (when JollaPhone2026 was reported in Finder and a send was tried) has two AirDrop sessions: start 12:56:28 (116.8 s) and 12:58:25 (5.7 s), both with `"totalPeersDiscovered" : 0`, `"transfersInitiated" : 0`, `"legacy" : false`. So at that time macOS AirDrop discovered no device and started no transfer. VERIFIED from the Mac's own metrics.
- No file arrived in ~/Downloads/HackDrop or ~/Downloads/MediaShare on the phone in that period.
- Later tests with every variable changed (BrowseAllInterfaces=1 confirmed, flags 1023/1019/111611 copied from a real device, fixed fresh instance id, UUID host name like real devices, auto-accept, sharingd restarted): the Mac browses `_airdrop._tcp` on Wi-Fi and caches the phone's records, but never sends /Discover (0 HTTPS requests logged).
- Real AirDrop records seen on the Mac with `dns-sd -includeAWDL`: only on interface 16 (AWDL), host `<UUID>.local:8770`, flags 111611 and 999.

Verdict: on macOS 27 the AirDrop daemon does not contact receivers found on Wi-Fi, with or without BrowseAllInterfaces. Route (c) is closed on this Mac. The earlier "sighting" is not supported by the Mac's log.

## Driver route for AWDL (2026-11-11, static analysis)

What AWDL needs from the radio: (1) receive all frames on a channel (monitor/sniffer), (2) transmit hand-built 802.11 frames including DATA frames with BSSID 00:25:00:ff:94:73, (3) fast channel switching on a schedule (OWL does the timing in user space at ms precision). The MediaTek firmware is closed; a driver can only use what the firmware offers.

Found in wlan_drv_gen4m_6858.ko (VERIFIED present, UNVERIFIED working):
- RX: an "ICS sniffer" (`priv_driver_sniffer`, `wlanoidSetIcsSniffer`, `kalProcessRadiotap`) that builds radiotap headers. Reachable through the driver private-command interface (vendor 0x000CE7 / 0x2456 or the legacy priv ioctl). Whether it runs alongside a normal connection is unknown.
- TX of management frames: standard nl80211 `frame` + `remain_on_channel` (AWDL sync/election action frames are management frames, so these could be sent).
- TX of DATA frames: no path. cfg80211's mgmt-TX rejects non-management frames; none of the 432 `priv_driver_*` commands sends raw frames; the only raw TX is the RF test agent (`ATE_AGENT ... TXFRAME`), which needs test mode (no normal Wi-Fi).
- Register access exists (`priv_driver_set_mcr`, `set_uhw_mcr`), useful for RX filter experiments, not a TX path by itself.

The only way to get DATA-frame TX: modify the driver. Facts:
- license=Dual BSD/GPL; source path vendor/mediatek/kernel_modules/connectivity/wlan/core/gen4m (MediaTek's open gen4m driver; versions of it are public in Android vendor kernel trees). The exact source for this build must come from Jolla/MediaTek (GPL request) or a close public version.
- vermagic `6.12.38-4k SMP preempt mod_unload modversions aarch64`; CONFIG_MODVERSIONS=y, CONFIG_MODULE_SIG=y, CONFIG_MODULE_SIG_FORCE not set. Building needs this kernel's headers, .config and Module.symvers. Not on the phone (/usr/src/kernels empty, no /lib/modules/*/build).
- In gen4m the host builds the TX descriptor and sends management frames with a full 802.11 header. A patch could reuse that path for data frames (raw injection). Whether firmware/hardware accept host-built data frames that way is the key unknown.
- Loading a rebuilt Wi-Fi module means unloading the vendor one (Wi-Fi off, possible crash/reboot). Owner approval required.

Even with injection + sniffer working, AWDL must then be implemented in user space (port OWL, GPL-3.0, or owly's owly-awdl, MIT) on top, and AirDrop on top of that.

## Data-frame TX gate located + sniffer attempt (2026-11-11, VERIFIED on device)
Corrected earlier claim. Empirical probe `framtx` (sent 1 action frame + 1 data frame via NL80211_CMD_FRAME, wlan0 stayed connected):
- Action/management frame: errno -107 ENOTCONN (passed the core's frame-type check, reached the driver, refused for lack of channel-reservation/peer context). So management/action TX is feasible with remain_on_channel + peer setup (as OWL does).
- Data frame: errno -22 EINVAL, rejected by the kernel **cfg80211 core** (`ieee80211_is_mgmt`) before reaching the module. The MediaTek module itself does NOT gate frame type (disassembly of `_mtk_cfg80211_mgmt_tx` shows it forwards arbitrary caller bytes). So data-frame injection is blocked by a core check, not the vendor driver.
- Therefore the driver route needs the kernel build kit (see docs/airdrop-kernel-source-request.md) to patch cfg80211 core OR add a gen4m vendor subcommand that calls the internal TX. Then the firmware is the final unknown.

Sniffer (RX) test — attempted, not completed:
- Command keyword is `SNIFFER`, taking 10 or 11 tokens (disassembly: `cmp w0, #0xb`/`#0xa`), matching the 11-int `ICS_CMD_DRIVER` log. Frames would be read from `/dev/fw_log_ics` (char dev, present, owner wifi) after enabling ICS via its ioctl.
- Blocker: the android private-command ABI did not respond. A tool issuing SIOCDEVPRIVATE+1 with the `{char *buf; int used_len; int total_len}` struct returned success but the driver wrote no reply for any keyword (GET_CFG, GET_VERSION, etc.). The gen4m priv commands likely route through the nl80211 vendor `iw_cmd`/`iw_cmd_driver` subcmds (0x000CE7/0x2455/0x2456) or a wext priv ioctl instead. Reconstructing that ABI is the next step for the sniffer path.
- Note: the sniffer only proves RX. The decisive blocker is data-frame TX (above), which needs the build kit regardless. All tools removed from the phone; Wi-Fi stayed connected throughout.

## Phone filesystem crawl (2026-11-11, VERIFIED)
- SELinux is **permissive** (`getenforce`=0, `/sys/fs/selinux/enforce`=0).
- Kernel cmdline has no `lockdown`, no `module.sig_enforce`, no dm-verity flag. With CONFIG_MODULE_SIG=y but SIG_FORCE unset + permissive SELinux + no lockdown: **a rebuilt/modified kernel module can be loaded as root** (it taints the kernel but loads). This removes the module-signing worry; the remaining blockers are (a) no build kit on device and (b) remote load kills the Wi-Fi/ssh link.
- No kernel build kit on device: `/usr/src/kernels` and `/usr/src/debug` empty; no `/lib/modules/*/build`, no `Module.symvers`, `vmlinux`, `System.map`, headers, or gen4m source anywhere. Must come from Jolla.
- Base is hybris/Android: `/vendor`, `/system`, apex partitions. Android Wi-Fi HAL present but not running: `/vendor/lib64/libwifi-hal.so`, `/vendor/bin/hw/android.hardware.wifi-service-lazy`; NVRAM libs `libwifinvram*.so`.
- Firmware in `/vendor/firmware`: only BT and MCU RAM images (`soc7_0_ram_bt*`, `soc7_0_ram_mcu*`) + `/vendor/etc/wifi/nvram/wfnv_desc_*_soc70.bin`. The Wi-Fi RAM firmware image was not found by name here (driver refs `WIFI_RAM_CODE2_MT`); its load path/location is unconfirmed. Firmware is closed either way.
- No standalone MediaTek `wifitest`/HQA/ATE tool binary confirmed in `/vendor/bin` on this build.

## gen4m SOURCE obtained (2026-11-11) — the two blockers are now concrete
Source: Jolla bitbucket `jp2601-vendor_mediatek_kernel_modules`, branch `m5810_bsp`, commit 4f82616 (delivery 2026-02-11). Driver: `connectivity/wlan/core/gen4m`. Chip is CONNAC3X / soc7_0 (MT6858).

1. **Sniffer command exact format** (`priv_driver_sniffer`, os/linux/gl_wext_priv.c): command string
   `SNIFFER=<module>-<action>-<filter>-<operation>-<c0>-<c1>-<c2>-<c3>-<c4>-<c5>[-<c6>]`
   parsed `"%hhu-%hhu-%hhu-%hhu-%hx-%hd-%hd-%hx-%x-%x-%hd"` into
   `struct PARAM_CUSTOM_ICS_SNIFFER_INFO_STRUCT {u8 ucModule; u8 ucAction; u8 ucFilter; u8 ucOperation; u16 ucCondition[7];}`.
   10 fields = MAC ICS (ucModule=MAC_ICS_MODE=2); 11 fields = PHY ICS (ucModule=PHY_ICS_MODE=3).
   Then `kalIoctl(wlanoidSetIcsSniffer, &rSniffer)`. (The condition fields carry band/channel/filter — to be mapped from wlanoidSetIcsSniffer for AWDL ch 6/44/149.)
2. **Why my priv-cmd probe failed**: two ABIs exist — inline `char buf[PRIV_CMD_SIZE]` vs pointer `char *buf` under `CFG_ANDROID_AOSP_PRIV_CMD`; and string commands go through `priv_support_driver_cmd` (gl_wext_priv.c:24525), not the SIOCDEVPRIVATE+1 I used. Need to confirm the exact ioctl + which struct this build compiles.
3. **Injection primitive already in the driver**: `_mtk_cfg80211_mgmt_tx_via_data_path` (gl_cfg80211.c:2958) allocates an skb, copies the caller's **raw frame bytes verbatim**, flags it `ENUM_PKT_802_11_MGMT`, and transmits via `kalHardStartXmit` — the **data TX engine**. It's production code (used for mgmt frames >1600 B via `CFG_SUPPORT_TX_MGMT_USE_DATAQ`). Because it's called internally it does NOT hit the cfg80211 core `ieee80211_is_mgmt` gate. So the INJECT_FRAME vendor command is a thin wrapper over this existing, tested path — the patch is small and concrete.
4. **Remaining unknown unchanged**: the data TX descriptor builder keys on `ucPacketType` (nic/nic_tx.c). Whether the firmware will put a DATA-typed frame with AWDL framing on air to BSSID 00:25:00:ff:94:73 is still only answerable by building the patch and testing — but the plumbing clearly exists.


## Phase 0 recheck (2026-11-11) — BLOCKED: matching build kit missing

**VERIFIED (read-only checks):** the phone reports `uname -r` = `6.12.38-4k`.
The following command was run on the phone:

```sh
for p in /lib/modules/6.12.38-4k/build /lib/modules/6.12.38-4k/source; do
    if test -e "$p"; then echo "$p PRESENT"; else echo "$p MISSING"; fi
done
ls -A /usr/src/kernels /usr/src/debug
find /usr/src /lib/modules -name Module.symvers -o -name .config
```

Output (exit status 0):

```text
/lib/modules/6.12.38-4k/build MISSING
/lib/modules/6.12.38-4k/source MISSING
/usr/src/debug:

/usr/src/kernels:
```

**VERIFIED:** a local filesystem search under `/home/minhdang`, `/tmp`, and `/opt`
for files named `Module.symvers`, `kernel.release`, or `gl_vendor.c` found driver
sources but no `Module.symvers` or `kernel.release`. Some directories were not
readable; this is evidence for the searched locations, not proof that no kit exists
elsewhere or inside an archive/SDK image.

**VERIFIED:** the existing local source checkout reports:

```text
$ git rev-parse HEAD
4f82616ae012db7e23ca8cb8e00d44ce01cd5138
$ git branch --show-current
m5810_bsp
```

`connectivity/wlan/core/gen4m/Makefile` is present. Source availability alone does
not supply the matching kernel headers, configuration, and symbol CRCs.

**Gate 0: BLOCKED.** Obtain the matching `6.12.38-4k` build kit described in
`docs/airdrop-kernel-source-request.md`. No support request was sent in this session.
No fallback kit was accepted or used.

**Phases 1–6: UNVERIFIED / NOT RUN. Phase 3 verdict: NOT TESTED**, neither PASS nor
FAIL; there is no new over-the-air capture evidence. No module was built or loaded,
no frames were injected, and the sniffer was not enabled. No device system state
was changed. The AirDrop stub remains unchanged. Resume with an unmodified build
only after Gate 0 passes, then satisfy the physical-access, backup, rollback, and
per-step owner-approval requirements before device changes.

## Phase 0 RESOLVED — build kit located and assembled (2026-11-11)
The missing kernel build kit is now in hand:
- **Kernel source**: `git@ssh.bitbucket.org:jolla/jp2601-kernel-6.12.git` (Android GKI 6.12.38, HEAD 94efaf88, Bazel/kleaf build). Found by probing sibling repo names to the driver repo.
- **Driver source**: `jp2601-vendor_mediatek_kernel_modules`, branch m5810_bsp, commit 4f82616 (already had).
- **Device .config**: saved from `/proc/config.gz` to `addons/airdrop/kernel/buildkit/config-6.12.38-4k` (CONFIG_LOCALVERSION="-4k").
- `Module.symvers` is a build artifact (not committed); gen4m's Makefile needs EXTRA_SYMBOLS from conninfra/connfem/wlan-adaptor, so it must be built inside the kernel GKI module-build infra after those deps — not as a standalone `make M=`. Build chain documented in addons/airdrop/kernel/BUILD.md.
- Remaining: the (heavy, standard) GKI + vendor-module build on a build host, then physical-access load, then the Phase 3 firmware data-frame test (still untested — the decisive gate).

## Complete source set located (2026-11-11) — Phase 0 fully mapped
All three Jolla repos needed to build the patched module are identified (org `jolla` on ssh.bitbucket.org):
1. `jp2601-kernel_device_modules-6.12` (2be728ec) — the MTK kernel tree + `build.sh` (kleaf/Bazel) + `Makefile.include`; the build root. `fake_manifest.xml` nests the GKI kernel at `kernel-6.12/`.
2. `jp2601-kernel-6.12` (94efaf88) — GKI 6.12.38 kernel source.
3. `jp2601-vendor_mediatek_kernel_modules` (m5810_bsp, 4f82616) — the gen4m driver.
Plus the device `.config` (saved). Official build = `./build.sh` (kleaf), which fetches the AOSP Clang toolchain (needs Bazel + network). Documented in addons/airdrop/kernel/BUILD.md.
Not buildable in this session's environment (no Bazel/toolchain; heavy download+compile); belongs on a build host or Jolla CI. The built .ko still needs physical-access load + the Phase 3 firmware test (the decisive, untested gate).

## RX (sniffer) path worked out (2026-11-11) — NO driver patch needed
From the gen4m source: the ICS firmware sniffer already delivers radiotap+802.11 frames to `/dev/fw_log_ics`. RX needs only the correct userspace invocation (documented in addons/airdrop/kernel/RX-sniffer.md):
- The earlier on-device probe failed because of the wrong priv-cmd struct: `priv_support_driver_cmd` (reached via `SIOCDEVPRIVATE+1`) copies a fixed `struct priv_driver_cmd_s { char buf[512]; int used_len; int total_len; }` (inline buffer; `CFG_ANDROID_AOSP_PRIV_CMD` not defined). My probe used the `char *buf` pointer variant — hence no reply.
- Sequence: (1) `SNIFFER=2-...` priv command (MAC_ICS_MODE=2) via SIOCDEVPRIVATE+1 with the inline struct; (2) `ioctl(ICS_FW_LOG_IOCTL_ON_OFF=_IOW(0xfc,0,int), 1)` on /dev/fw_log_ics; (3) read frames (128KB ring, radiotap+802.11); (4) disable.
- TODO: confirm which `ucCondition[]` index is the capture channel in `wlanoidSetIcsSniffer`; handle AWDL channel hopping (6/44/149).
- So Phase 4 (RX) is unblocked with no kernel change — only TX (the INJECT_FRAME patch) needs a driver patch.

## On-device load attempt #1 (2026-11-11) — safe failure, toolchain mismatch pinpointed
Loaded the patched module over the USB management link (usb0/192.168.2.16, independent of wlan0) with a safety-net auto-reboot. Result:
- `insmod` rejected it: `wlan_drv_gen4m_6858: disagrees about version of symbol module_layout` (modversions CRC mismatch). Safe failure — stock module auto-reloaded.
- wlan0 didn't re-create after the swap; a reboot cleanly restored Wi-Fi (stock module, reconnected). No persistent change; nothing harmed. The USB-link + preserved-stock-module + safety-net procedure worked end to end.
- Root cause (definitive): **173 of 390 imported-symbol CRCs differ** (incl. module_layout: stock 0xe351f8ce vs ours 0xcf3cc67d). The device kernel/module was built with **Android clang r536225 (19.0.1, +pgo+bolt+lto)**; our build used Ubuntu clang 18.1.3. DWARF-derived CRCs differ across the toolchains.
- Fix: rebuild the module with the exact Android clang r536225 (downloadable from AOSP prebuilts; android.googlesource.com is reachable). The source/patch are correct; only the compiler is wrong. A CRC-force of 173 symbols is possible but risky (could crash if any CRC reflects a real diff) — not advised.
- Validated: the load/recover procedure is safe and repeatable, so once a correctly-built .ko exists the Phase 3 test is quick.

## Load attempt #2 — CRC transplant (2026-11-11): still rejected; EXTENDED_MODVERSIONS
- Built a module with the device's exact __versions CRCs transplanted (390/390 match, module_layout=0xe351f8ce verified via modprobe). insmod STILL failed: "disagrees about version of symbol module_layout".
- Root cause: device config has **CONFIG_EXTENDED_MODVERSIONS=y** (+BASIC). Kernel 6.12 stores symbol CRCs in a SECOND (extended) section as well as classic `__versions`. We patched only `__versions` (what modprobe reads); the kernel also checks the extended section, which still held the clang-18 CRCs. Would need to patch the extended section too.
- Deeper problem confirmed: the Android-clang rebuild showed 124/306 common vmlinux symbols still differ → our GKI source+config is NOT a byte-exact reproduction of Jolla's device build. So forcing CRCs masks potentially-real ABI differences. GKI KMI stability lowers but doesn't eliminate the risk of a struct mismatch → crash/corruption.
- Recovery: both load attempts failed safely (stock auto-restored); wlan0 needed a reboot to come back each time. The USB-link + preserved-stock + reboot recovery is proven (3 reboots, no harm).
- Honest conclusion: a cleanly-loadable module needs Jolla's exact build environment (their Module.symvers / byte-exact source+config+toolchain). Continuing to force CRCs is increasingly risky for diminishing certainty.


## Load attempt #3 (2026-11-11) — VERIFIED: patched insmod succeeds

Owner authorized loading the already-built, both-tables CRC-transplanted candidate;
no build or further CRC forcing was performed. Earlier missing-kit status is superseded.

Read-only preflight output:

```text
$ echo "$SSH_CONNECTION"
192.168.2.10 50880 192.168.2.16 22
$ ip -4 addr show usb0
inet 192.168.2.16/24
$ /sbin/modinfo -F vermagic /tmp/wlan_patched.ko
6.12.38-4k SMP preempt mod_unload modversions aarch64
```

VERIFIED SHA-256:
- Candidate: `547800e165fd4694e68c323bb73648219ecd40267f298c8ce45cd6c262986ec2`.
- Stock: `1b3c0d3ae8f81265507c696389147991d722a329d79c46ae715f3324e17409c6`.

Stock was preserved at its original path, copied to
`/home/defaultuser/wlan-stock-backup.ko` (separate /home filesystem), and copied
off-device to `/tmp/airdrop-load-test/stock.ko`; backup hashes match stock.
Stock Wi-Fi association was verified before the swap.

Armed the handoff's five-minute reboot timer. Ran `ip link set wlan0 down`,
waited one second, unloaded stock, then ran `insmod /tmp/wlan_patched.ko`.
Preserved dmesg instead of clearing it. Output:

```text
patched_insmod_rc=0
wlan_drv_gen4m_6858 5513216 0 [permanent], Live 0x0000000000000000 (OE)
Device "wlan0" does not exist.
```

VERIFIED: USB SSH survived; timer cancelled successfully after load.
No stock auto-restore was triggered because insmod succeeded. Post-load kernel
log copied off-device to `/tmp/airdrop-load-test/postload-dmesg.txt`.
Successful loading does NOT establish ABI compatibility or working Wi-Fi.
The `[permanent]` flag was observed; do not assume this candidate can be unloaded.
Stock recovery path remains rebooting with the original on-disk module untouched.

VERIFIED: no interfaces listed by `iw dev` after load. Logs show stock
`mtk_wcn_wlan_unreg` during unload, but no subsequent callback registration.
Source inspection shows `wlanNvramBufHandler` calls `register_plat_connsys_cbs`
after receipt of NVRAM via `WR-BUF:NVRAM`; boot logs show wlan_assistant delivering
that buffer before callback registration. The running wlan_assistant has not been
restarted. INFERENCE: replaying its normal initialization may register callbacks
for the new driver. Also, adaptor `WIFI_write_on` returns early if its retained
`powered` flag is already 1, explaining why a lone write of 1 may do nothing.

Next proposed device change (NOT RUN): restart wlan_assistant using Android init,
then power Wi-Fi off/on via /dev/wmtWifi, with reboot recovery armed. Requires
owner approval under the handoff's per-step rule. No injection or sniffer activation
performed. Phase 2 and Phase 3 remain UNVERIFIED / NOT TESTED; no capture evidence.


## Post-load initialization retry (2026-11-11) — VERIFIED timeout

Owner approved retrying wlan_assistant initialization and Wi-Fi power cycling.
USB SSH remained on usb0; the patched module was still loaded. Armed a fresh
five-minute reboot timer, then ran:

```sh
setprop ctl.restart wlan_assistant
sleep 3
printf 0 > /dev/wmtWifi
sleep 1
printf 1 > /dev/wmtWifi
```

VERIFIED output:

```text
assistant_restart_rc=0
running
power_off_rc=0
power_on_rc=1
Device "wlan0" does not exist.
```

VERIFIED kernel-log excerpts:

```text
wlanNvramBufHandler: Set NVRAM state[1]
mtk_wcn_wlan_reg: wmt wlan cb register
WIFI_write_off: WMT turn off WIFI success!
wlan_func_on_by_chrdev: Timeout, pre_cal_flow: 0, locked: 0.
WIFI_write_on: WMT turn on WIFI fail!
```

Thus restarting wlan_assistant restored callback registration but did not restore
working Wi-Fi. Stopped further patched-driver experiments. Saved the kernel log
at `/home/defaultuser/airdrop-reinit-dmesg.txt` and copied it off-device to
`/tmp/airdrop-load-test/reinit-dmesg.txt`. Verified the stock module SHA-256 remained
`1b3c0d3ae8f81265507c696389147991d722a329d79c46ae715f3324e17409c6`.
Cancelled the timer and issued the prescribed recovery `reboot`; SSH closed.
The owner then reported turning it off. No further device operations performed.
Stock boot / Wi-Fi recovery after this reboot is UNVERIFIED.
Phase 3 remains NOT TESTED, not FAIL: no injection or over-the-air test occurred.

## ★ PHASE 3 PASSED — firmware transmits raw data frames (2026-11-11) ★
The decisive make-or-break gate is RESOLVED, with over-the-air proof.
- The genuinely-built patched gen4m module (Android clang r536225, 0 CRC mismatches in both modversions tables) was installed to /lib/modules and loaded via reboot. Wi-Fi works normally on it; the `INJECT_FRAME` vendor command (OUI 0x000CE7, subcmd 90) is live.
- `vq wlan0 ce7 5a <frame-hex>`: both an AWDL action frame and a DATA-type frame (FC=0x0800) addressed to the AWDL BSSID 00:25:00:ff:94:73 were accepted (ack 0); handler logs `inject: N bytes on bss 0`; kalHardStartXmit returned success. 100+ data frames fired with 0 failures.
- OVER-THE-AIR CONFIRMED: a macOS Wireless Diagnostics Sniffer capture on channel 161 (the phone's operating channel) shows the injected frames on air: `Jollyboys_07:00:4e → Apple_ff:94:73, 802.11 Data` (phone MAC 50:56:a8:07:00:4e → AWDL mcast 00:25:00:ff:94:73), dozens of them matching the ~2/s inject rate, out of 13020 total captured packets. The firmware assigned sequence numbers and radiated them.
- CONCLUSION: this phone's MediaTek firmware WILL transmit arbitrary data-type 802.11 frames to a foreign BSSID via the INJECT_FRAME path. Raw data-frame injection — the one primitive AWDL lacked — WORKS. AWDL is achievable on this hardware.
- Capture tooling note: macOS monitor via Wireshark/tcpdump -I captured nothing (fails while associated / Apple Silicon limitation). The native Wireless Diagnostics Sniffer (Window ▸ Sniffer, channel 161) works and was the capture that confirmed this.

### What remains (plan Phases 4–6) — now UN-gated
- Phase 4 RX: drive the ICS sniffer (no driver patch; see RX-sniffer.md) to hear iPhone AWDL frames.
- Phase 5: port OWL/owly AWDL stack (sync, election, channel sequence 6/44/149) onto INJECT_FRAME (TX) + ICS sniffer (RX).
- Phase 6: AirDrop (mDNS/HTTPS/cpio) over the AWDL link; package as the addons/airdrop/ root add-on; wire AirDropTransport::probe(). Then a real transfer with an Apple device.

## Phase 5 start — AWDL/AirDrop via owly (MIT) (2026-11-11)
Per the owner: use an MIT project for AirDrop. Chosen: **owly** (github.com/t4t5/owly, MIT) — real AirDrop with Apple devices from Linux. We do not hand-roll AWDL.
- Key finding: owly-awdl is **sans-IO** — the whole protocol drives the radio only through the `Air` trait (`send(Frame)`/`recv() -> Received`, Frame.bytes = 802.11 MAC header onward). So porting to this phone = one backend implementing `Air`:
  - `send` → our `INJECT_FRAME` vendor command (proven on-air). Frame.bytes is exactly its input.
  - `recv` → the ICS sniffer /dev/fw_log_ics (no driver patch; RX-sniffer.md).
- Wrote the backend backbone: addons/airdrop/owly-mediatek/src/mediatek_air.rs (the `Air` impl; send path complete in shape, plumbing stubbed) + addons/airdrop/owly-mediatek/README.md (full finish plan).
- Remaining (specialist, multi-day): fill netlink/sniffer plumbing (vq.c is the template), channel control for social channels 6/44/149 (owly shared/fixed modes), awdl0 data path (owly's Tap), cross-compile owlyd for Sailfish aarch64, wire AirDropTransport::probe(), and test — the interop test needs a real iPhone (owner has Mac/iPad only). Standalone AWDL frame test tool: addons/airdrop/awdl/awdl_frame.py (builds a Wireshark-dissectable PSF; injects via vq).

## ★ RX SNIFFER VALIDATED (2026-11-11) — both radio primitives proven ★
The ICS sniffer captures 802.11 frames to /dev/fw_log_ics. On-device test (tool sniff.c):
- Control path (now correct): SNIFFER private command via SIOCDEVPRIVATE+1 with the INLINE `priv_driver_cmd_s { char buf[512]; int used_len; int total_len; }` struct (the earlier pointer-struct attempt failed). Command `SNIFFER=2-<action>-<filter>-<op>-<cond0>-...` — ucModule=2 (MAC ICS), ucCondition[0]=1 selects **RMAC (RX capture)** (0=TMAC/TX, 2=both, 3=PHY); decoded from wlanSetIcsSniffer (common/wlan_oid.c). The command returns a driver "Error executing command" string because the OID is async-PENDING, but it DOES enable the sniffer.
- ICS logging: ioctls on /dev/fw_log_ics take the value **by value, not by pointer** — `ioctl(fd, ICS_FW_LOG_IOCTL_SET_LEVEL=_IOW(0xfc,1,int), 1)` then `ioctl(fd, ICS_FW_LOG_IOCTL_ON_OFF=_IOW(0xfc,0,int), 1)`. Passing `&value` gave garbage (the dmesg showed the pointer as the value).
- Result: **112 records / 70080 bytes captured in 8 s** on channel 161. Records are MediaTek ICS log format (per-record header `9a c9 d9 44 ...` + metadata + the 802.11 frame), NOT radiotap — the owly `recv` must parse this ICS wrapper to extract the frame bytes (replace `owly_radio::radiotap::parse` with an ICS parser).

STATUS: TX (INJECT_FRAME, on-air confirmed) + RX (ICS sniffer, captures) both proven. The radio layer AWDL needs is complete. Remaining for a testable AirDrop: wire the ICS parse into mediatek_air.rs recv, channel control, cross-compile owly for Sailfish, run owlyd, test vs a Mac.

## ICS sniffer record format decoded; Mac AWDL heard on channel 161 (2026-11-11)
Tool: `addons/airdrop/tools/icsdump.c` (capture → radiotap pcap + one line per frame; `-R` decodes a
saved raw stream offline). Full byte-level spec: `addons/airdrop/kernel/RX-sniffer.md`.
- VERIFIED: `/dev/fw_log_ics` is a byte stream of 16-byte-header records (magic 0x44D9C99A, msg_id 12,
  u16 len); reads can hold many records or split one. msg_id-12 payload = 8-byte aggregate header + fixed-size
  firmware blocks (type in byte 3): RX = 0x20 (RSSI, int8 at +36) / 0x28 (MPDU length incl. FCS at +13,
  error flag 0x20 at +21, frame snapshot at +32) / 0x38; TX = 0x08 / 0x10.
- VERIFIED: RX frames are **truncated to the first 64 bytes**. Short frames are complete; long ones (beacons,
  AWDL action frames) are cut. Filter/operation values 1/255 changed nothing.
- VERIFIED: tshark 4.2.2 dissects icsdump pcaps with 0 malformed frames; AP beacons show SSID
  CatchMelfYouCan; RSSI −40..−43 dBm vs `iw link` −43.
- VERIFIED: capture covers the operating channel: other stations' control frames and null frames,
  broadcast/multicast, our own RX data, and foreign broadcast action frames. Other stations' QoS data
  was never captured. Power save is on (only every 3rd AP beacon is seen), so RX is lossy.
- VERIFIED: with the Finder AirDrop window open, the phone heard **AWDL MIFs from 02:79:bf:ac:89:ed**
  (BSSID 00:25:00:ff:94:73) on channel 161: 71 frames across ~2.5 min of captures, plus 7 in a later 30 s
  capture. The sync-params TLV says next-AW/tx channel = 161, AW period 16 TU, AF period 110 TU. No PSFs were seen.
  The RSSI (−67..−75) matches the Mac's Wi-Fi address on this AP (26:e8:53:17:af:f0, −69..−72).
  UNVERIFIED that 02:79:… is this Mac (check `ifconfig awdl0` on the Mac). The full channel sequence
  could not be read: it lies beyond the 64-byte snapshot.
- VERIFIED (TX records): frames injected with `vq` leave the firmware **CCMP-encrypted with the AP
  link key**: Protected and PwrMgt bits set, CCMP header added, body ciphertext. Each is retried ~30 times, even to
  ff:ff:ff:ff:ff:ff. Seen for the AWDL action frame and for the 0x0800 data frame. So the earlier "on air"
  proof showed encrypted frames. Apple peers cannot read them, and AWDL TX needs an injection path without encryption.

## RX snapshot limit and TX encryption: investigation (2026-11-11)
Setup: AP on channel 149, phone associated, Finder AirDrop window open on the Mac. New tool:
`addons/airdrop/tools/nlframe.c` (NL80211_CMD_FRAME TX and NL80211_CMD_REGISTER_FRAME RX, no libnl).

### RX: the 64-byte ICS snapshot
- VERIFIED: the snapshot length cannot be set from the driver side. `CMD_ICS_SNIFFER_INFO` has only
  module/action/filter/operation/ucCondition[7]. The driver gives meaning only to cond[0] (0 TMAC,
  1 RMAC, 2 both, 3 PHY) and cond[1] (band). The rest goes to the firmware as is.
- VERIFIED: sweep with the condition sent *after* ICS on (`rawics`): cond2 = 1 or 2, cond3 = 0x1 or 0x200,
  cond4 = 0x1 or 0x200, cond5 = 0x1 or 0x200. The firmware blocks stayed the same in every run
  (0x20/0x28/0x38, 304-byte payload, 0x28 block 96 bytes = 64-byte frame snapshot). Earlier runs had
  already ruled out filter/operation 1 and 255. (Note: `icsdump` sends its `-c` command *before* `ICS_ON_OFF(1)`,
  which then resends cond0=2 with cond2..6=0, so `-c` cannot test conditions.)
- VERIFIED: the radiotap monitor mode (`CFG_SUPPORT_SNIFFER_RADIOTAP`: `MONITOR=` priv cmd,
  `iw ... set type monitor`, CMD_ID_SET_MONITOR 0xFC) is not built for 6858. Kbuild.main sets
  `CONFIG_SNIFFER_RADIOTAP=y` only for other chips. The loaded module has no `wlanoidSetMonitor` or
  `radiotapFillRadiotap`. Whether the soc7_0 firmware handles 0xFC is UNVERIFIED: the Wi-Fi RAM code is
  not on the rootfs (the LK bootloader loads it).
- VERIFIED: foreign AWDL-style vendor action frames (category 127) *do* reach the host driver, but
  only during scans. dmesg shows `nicRxProcessActionFrame ... RobustAction ff 0` followed by
  `p2pFuncValidateP2pDevRxActionFrame: ignore rx action frame 127`, just before a `ScanDone`. In a
  20-s window, ICS saw 12 AWDL frames and the host saw 0. That held with action frames registered on p2p0,
  which puts PARAM_PACKET_FILTER_ACTION_FRAME into the firmware RX filter. So the firmware RX filter drops
  them outside scans.
  Full-length RX therefore needs a driver rebuild:
  (a) an open RX filter (PARAM_PACKET_FILTER_PROMISCUOUS 0x20 in CMD_ID_SET_RX_FILTER; the driver
  rejects it today in wlanoidSetCurrentPacketFilter; firmware support UNVERIFIED), and
  (b) a hook in nicRxProcessActionFrame (category 127, OUI 00:17:f2) and in the data RX path
  (A3 = AWDL BSSID, no STA record) that hands the frame to user space.

### TX: why injected frames were encrypted, and the fix
- VERIFIED (source): INJECT_FRAME 90 uses kalHardStartXmit (data path). qmDetermineStaRecIndex()
  on an OP_MODE_INFRASTRUCTURE BSS returns the AP's STA record whatever the address. Also,
  kalGetEthDestAddr reads bytes 0..5 of the 802.11 frame as an Ethernet DA, so it never sees addr1.
  nic_txd_v2: secIsProtectedFrame() (DATA type on a protected AIS BSS) plus the AP STA record with
  fgTransmitKeyExist give MSDU_OPT_PROTECTED_FRAME and the AP's WLAN index, so the frame gets the PTK and,
  without BMC/NO_ACK, waits for an ACK that never comes.
- VERIFIED (source + on air via ICS TX records): the MMPDU path (NL80211_CMD_FRAME ->
  _mtk_cfg80211_mgmt_tx -> aisFuncTxMgmtFrame) sends a public action frame with A3 00:25:00:ff:94:73
  without encryption. Broadcast: fc=d000, sent once. Unicast to 02:79:bf:ac:89:ed: fc=d000, 1+29 retries (no
  ACK). The same broadcast frame through INJECT_FRAME 90 left with fc=d050 (Protected) and was sent 30 times.
- VERIFIED: NL80211_CMD_FRAME with a category-127 action returns ENOTCONN. That comes from cfg80211 core
  (`cfg80211_mlme_mgmt_tx`, net/wireless/mlme.c): for a non-public action on STATION/P2P_CLIENT, bssid and da
  must be the AP. A driver-internal call avoids that check.
- Draft fix: `addons/airdrop/kernel/0002-gen4m-inject-raw-unencrypted.patch.draft` (on top of 0001;
  `git apply --check` OK; not compiled). INJECT_FRAME queues the frame as an MMPDU in the main thread
  (kalIoctl -> cnmMgtPktAlloc, TX_SET_MMPDU with STA_REC_INDEX_BMCAST/NOT_FOUND from addr1,
  MSDU_CONTROL_FLAG_FORCE_TX, nicTxEnqueueMsdu). It adds INJECT_RAW 91 = [flags][frame], with flag bit 0 =
  MSDU_OPT_NO_ACK. UNVERIFIED: DATA-type frames on this path (TC4, lowest fixed rate).


## Unencrypted injection candidate rebuild (2026-11-11, evening)

VERIFIED: applied `0002-gen4m-inject-raw-unencrypted.patch.draft` cleanly on
patch 0001 in the preserved driver checkout under `/home/minhdang/Work/airdrop-work/src`.
Initial build failed because generated Kbuild.6858 still included headers from
the former checkout. Corrected its 14 absolute include paths to the preserved
checkout and reran `sh /home/minhdang/Work/airdrop-work/buildenv/gen4m2.sh`.
Build exited 0; existing unused-variable warning in wlan_lib.c remained.
This was an incremental preserved-environment rebuild, not a fresh Kleaf build.

Output: `/home/minhdang/Work/airdrop-work/buildenv/out/wlan_raw_unencrypted.stripped.ko`.
Full debug module retained alongside it as `wlan_raw_unencrypted.ko`.
Log: `/home/minhdang/Work/airdrop-work/buildenv/out/raw-unencrypted-build.log`.

Verification output (modinfo, then preserved gen/dumpv.py against stock.vers):

```text
6.12.38-4k SMP preempt mod_unload modversions aarch64
__versions 390 entries 0 mismatch 0 not-in-stock module_layout=0xe351f8ce
__version_ext_crcs 390 entries 0 mismatch 0 not-in-stock module_layout=0xe351f8ce
```

Candidate SHA-256:
`4ba847ecb5be14b1910452c2b8e0180107cb739c812da6def84bc689b688bba6`.
No new CRC overriding was performed. Matching CRCs against the preserved stock
reference is not proof of runtime compatibility or successful raw transmission.
UNVERIFIED: device load, Wi-Fi operation, unencrypted DATA TX, and full-frame RX.
No device operations performed. Next device session requires physical access,
USB verification, known-good backups and recovery, and owner approval before load
or injection, as required by the handoff. The draft remains experimental.


## Unencrypted candidate live load (2026-11-11) — load succeeds, initialization blocked

Owner explicitly confirmed physical presence and authorized loading. USB SSH
verified (server 192.168.2.16). Staged candidate hash and vermagic match the
rebuild entry above. The current working on-disk module hash is
`a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`;
it differs from the older original-stock backup. Preserved this working version
both at `/home/defaultuser/wlan-working-before-raw.ko` and off-device at
`/home/minhdang/Work/airdrop-work/buildenv/out/wlan_working_before_raw.ko`.
The on-disk module was not replaced.

Armed a five-minute reboot timer, powered Wi-Fi OFF before unloading, then loaded
`/tmp/wlan_raw_unencrypted.ko`, restarted wlan_assistant, and powered Wi-Fi ON.
VERIFIED:

```text
patched_insmod_rc=0
wlan_drv_gen4m_6858 5488640 0 - Live 0x0000000000000000 (OE)
Device "wlan0" does not exist.
mtk_wcn_wlan_reg: wmt wlan cb register
wlan_func_on_by_chrdev: Timeout, pre_cal_flow: 0, locked: 0.
WIFI_write_on: WMT turn on WIFI fail!
```

Thus even powering OFF before unloading does not solve live-reload initialization.
The power-on write failed; no injection or sniffer activation was attempted.
Stopped driver experimentation under the recovery safeguard. Saved log locally
at `/home/minhdang/Work/airdrop-work/buildenv/out/airdrop-raw-load.log`, cancelled
the timer, and issued recovery reboot. Working module hash unchanged before reboot.
Recovery verification follows separately. The new unencrypted TX path remains
UNVERIFIED, not a Phase 3 FAIL.

Remaining gates: successful Wi-Fi initialization with the candidate; unencrypted
management and DATA frame receipt on an independent monitor; full-frame RX beyond
the firmware's 64-byte snapshots; ICS backend parsing/reassembly; live AWDL peer
and IPv6 tests; bidirectional file transfer and optional add-on integration.


Source follow-up: `chips/common/cmm_asic_common.c`, `wlan_func_on_by_chrdev`,
waits up to 100 iterations of 100 ms for `is_cal_flow_finished() &&
!wfsys_is_locked()` before calling `wlanFuncOn()`. The observed values (0, 0)
identify an unfinished calibration flow as the gate. Why the flow remains
unfinished after reload is UNVERIFIED; no bypass was attempted.


## Recovery verified after unencrypted-candidate load test (2026-11-11)

Owner reported the phone on. Read-only USB SSH succeeded; uptime was 57.12 s.
VERIFIED: prior working module loaded (5509120 bytes), wlan0 associated at
5745 MHz (channel 149), and the on-disk module SHA-256 remains
`a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`.
Recovery to working Wi-Fi is confirmed. No further load or injection performed.


## Bluetooth-off recalibration investigation (2026-11-11)

Owner authorized Bluetooth shutdown and the guarded driver/recalibration test.
VERIFIED USB link and initially unlocked phone. Restaged the same candidate
(SHA-256 4ba847ecb5be14b1910452c2b8e0180107cb739c812da6def84bc689b688bba6),
armed recovery timer, powered Bluetooth off through BlueZ and Wi-Fi off, then
unloaded the working module and loaded 0002: `patched_insmod_rc=0`.
Restarted wlan_assistant. BlueZ power-off alone left conninfra BT status ON.
Stopping bluebinder.service produced verified BT hardware power-off.

With both radios OFF, an authorized display off/on cycle produced:

```text
[pre_cal] bt=[1] wf=[1] status=[4]
[pre_cal] reset pre-cal
BT&WIFI is off, schedule pre-cal from status=[1] to new status[2]
[pre_cal] Caller = 3
Skip pre-cal triggered by screen on
Reset status to 4
```

The recalibration reset works, but screen-on calibration is skipped by policy.
No subsequent Wi-Fi power-on or injection attempted: MCE reported `locked`.
Stopped under the lock-screen safeguard and cancelled recovery timer successfully.
Owner must unlock the phone before continuing; no unlock was attempted.
State at stop: 0002 loaded, wlan0 absent/Wi-Fi off, bluebinder stopped, Bluetooth
powered off. On-disk working driver remains unchanged. Device log preserved at
`/home/defaultuser/airdrop-precal-retry.log`. A possible next investigation is
subdriver-registration-triggered calibration after a reset while both radios are
off (UNVERIFIED); do not bypass the calibration-complete guard.


## Boot-time initialization and unencrypted TX test (2026-11-11)

VERIFIED: with owner approval, booted 0002 using an early three-minute rollback
service and preserved working module. After owner unlock, USB SSH succeeded,
wlan0 was associated on channel 149, and the loaded module size was 5488640.
Stopped rollback; ExecStop restored working module on disk (SHA-256
`a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`) and disabled
its boot symlink. The candidate remained loaded. Normal boot calibration resolves
the initialization blocker; live reload is not the supported test path.

VERIFIED phone-side TX test: each vendor request ACKed 0. icsdump -T recorded
one broadcast action frame (`fc=d000`, true length 50), and one broadcast DATA
frame (`fc=0800`, true length 72), each addressed to ff:ff:ff:ff:ff:ff with AWDL
BSSID. Neither Protected nor Retry was set, no CCMP length increase, and no retry
storm appeared. Wi-Fi remained associated after capture. Test 1 flags/length/count
PASS, based on phone TX records, not an independent over-the-air capture.
Evidence: `~/Work/airdrop-work/out/raw-tx-test.{log,raw,pcap}` and
`tx-test-frames.txt`.

Payload check found the old decoder overreports TX snapshot length: a patterned
72-byte ACTION record and a 72-byte DATA record both diverge from the submitted
frame starting at byte 60; a 48-byte DATA record matches its entire payload.
Corrected icsdump TX caplen to min(true length, 60); the 120-byte TX block contains
only 60 verified bytes of the frame at offset 24. Sequence numbers may be rewritten
by firmware. Long DATA payload integrity is UNVERIFIED pending independent capture.
Evidence: `snapshot-check.pcap`, `snapshot-check-frames.txt` in the same local out dir.
RX during the test hears Mac AWDL frames of true length 1124, caplen 64.

Added patch 0003 to permit PARAM_PACKET_FILTER_PROMISCUOUS in the supported mask;
ndo_set_rx_mode already maps IFF_PROMISC to this bit. This only passes the request
to firmware; it does not increase ICS record snapshot size or expose whole host RX.
Rebuilt candidate `buildenv/out/wlan_promiscuous.stripped.ko` with 390/390 matching
imports in both tables; SHA-256
`66418d024700e6045e2393bcd85f73238d3b1fd2f8d3f91217cb500cc076eb6c`.
Owner authorized next guarded boot and promiscuous RX capture. Reboot issued;
results follow separately.

Local userspace: completed ICS stream parser/reassembly, rejecting truncated
frames and FCS errors. Three integrated unit tests passed; aarch64 musl owlyd/owly
build succeeded. Patch: `addons/airdrop/owly-mediatek/0002-owly-ics-stream-parser.patch`.
No live owly discovery attempted; complete-frame RX remains a required gate.


## Promiscuous RX gate result (2026-11-11) — FAIL for whole-frame ICS reception

VERIFIED: owner-approved guarded boot loaded patch 0003 candidate (SHA-256
`66418d024700e6045e2393bcd85f73238d3b1fd2f8d3f91217cb500cc076eb6c`),
Wi-Fi associated on channel 149, phone unlocked by owner. Stopped rollback service,
which restored the previous working file on disk and disabled its boot link.
Then ran `ip link set wlan0 promisc on` and 30-second icsdump RX capture with the
Mac's AirDrop window open; switched promiscuous mode off afterward.

VERIFIED kernel log:

```text
[79.613695] wlan0: entered promiscuous mode
[109.781387] wlan0: left promiscuous mode
```

PCAP analysis:
- 32 AWDL frames across 27.35 s; every one captured 64 bytes with true length 1124.
- Zero complete AWDL frames.
- 287 beacons; zero complete beacons.

Test 2 FAIL: the current ICS receive path still cannot feed complete AWDL messages
to owly. This does not establish whether firmware applied the promiscuous filter:
the ICS snapshot interface itself remains fixed-size. A separate full-frame host
RX export/hook would need investigation; no register writes or further radio
experiments attempted. Continuous capture across 27.35 s is observed, but scan
correlation was not instrumented, so continuous host delivery is UNVERIFIED.

Evidence: `~/Work/airdrop-work/out/promiscuous-rx-test.{pcap,raw,log}` and
`promiscuous-rx-test-summary.json`. Test 3 NOT RUN under the receive gate.

Cleanup VERIFIED: promiscuous mode off, sniffer stopped, Wi-Fi still associated.
Removed temporary rollback service/script from the phone and reloaded systemd;
no recovery timer remains. Preserved module backups and test evidence. The running
module is the experimental 0003 candidate; the on-disk module is the prior working
version (hash `a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`),
which will load on next reboot. No claim of working AirDrop or complete DATA
payload integrity is made.


## RX follow-up investigation (2026-11-11) — separate the snapshot and host paths

VERIFIED in source: `nicRxProcessIcsLog` in nic/nic_rx.c copies the firmware ICS
aggregate unchanged into a binary-log wrapper and writes it through kalIcsWrite.
`wifi_ics_fwlog_write` in os/linux/gl_ics.c copies bytes to the ring. Neither
routine obtains missing bytes from normal RX buffers. Increasing the userspace
read buffer or rewriting the stream parser cannot restore truncated frames.

VERIFIED in source: `nicUniCmdSetRxFilter` in nic/nic_uni_cmd_event.c preserves
`cmd->u4RxPacketFilter` unchanged in its firmware command TLV. Patch 0003 removes
the host supported-mask rejection but does not add full-frame export. Kernel
messages "entered/left promiscuous mode" establish Linux interface flag state,
not successful firmware acceptance or full host RX delivery.

VERIFIED in source: normal management RX is separate (`nicRxProcessMgmtPacket`,
then `nicRxProcessActionFrame`). For CATEGORY_VENDOR_SPECIFIC_ACTION (127), station
forwarding is conditional on an AIS BSS known through prStaRec plus NCHO/vendor
report settings. Foreign AWDL frames commonly lack that station record. The P2P
path has its own filters (earlier recorded "ignore rx action frame 127"). Thus
full frames that do reach the host are not automatically exposed to owly.
Normal DATA RX additionally has descriptor/sanity and station/security checks;
raw 802.11 vs hardware-translated Ethernet must be distinguished before exporting.

Read-only device follow-up saved dmesg to
`~/Work/airdrop-work/out/post-promiscuous-dmesg.log`. In the original 79.6–109.9 s
promiscuous window, the retained log has 1455 lines, two promiscuous transition
messages, scan-completion output, zero nicRxProcessActionFrame/RobustAction lines,
and no unsupported-filter warning. The PCAP still has 32 AWDL snapshots. Absence
of those log messages does NOT prove absence of host packets: no dedicated ingress
counter was instrumented. Firmware acceptance and full host ingress remain UNVERIFIED.

Conclusion: the proven blocker is the fixed-size ICS interface. The latest test
did not test a full-frame host RX implementation because no such export was added.
Do not conclude that firmware ignored promiscuous mode or that hardware cannot do
AWDL from this test alone.

Next minimal experiment: add opt-in counters at validated normal management RX
(before vendor-action forwarding) and raw DATA RX, filtering AWDL addresses/OUI,
report actual packet lengths and header-translation state. Compare counters with
ICS during ordinary operation and separately during a scan. If complete AWDL frames
reach the host, export bounded copies through a separate, explicitly versioned
record/event and extend owly's RX backend to consume it. If counters remain zero
while ICS sees peers, investigate the firmware filter/monitor command path; an
export hook alone cannot fix frames firmware never delivers. No kernel patch,
module load, register write, injection, or mode change performed in this follow-up.


## 0004 full-host RX candidate prepared (2026-11-11) — NOT DEVICE-TESTED

Added `0004-gen4m-export-host-awdl-rx.patch`: capture-gated AWDL-only bounded
normal-host RX copies plus six validated ingress/export counters. Uses record
0xa001 (version/flags/RSSI/reserved + MPDU) and 0xa002 (six LE32 counters), separate
from fixed firmware snapshots. No station/security handling bypassed. Management
copy is before station forwarding; DATA copy follows descriptor sanity, and only
raw unencrypted AWDL frames up to 2048 bytes are exported.

VERIFIED: driver builds, expected vermagic, 390 entries in both version tables
with zero mismatches/unknowns. Undefined-import comparison against stock reference
has zero absent names. SHA-256:
`2e8cd0b86fa33496ea2dd7e5bdd23b2df3fff05bfc6ce15a0e764bb69d8e1a45`.
Local module: `~/Work/airdrop-work/buildenv/out/wlan_host_rx.stripped.ko`.
Staged `/tmp/wlan_host_rx.ko` matches. Updated decoder staged as
`/home/defaultuser/icsdump-host-rx`. No load or mode change performed for 0004.
Read-only check: unlocked, USB SSH, Wi-Fi connected on channel 149; on-disk working
module and rollback backup hashes both remain
`a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`.

Userspace patch 0003 decodes full host records; four targeted tests pass, including
1124-byte host frames split at every byte and invalid version/flag rejection.
C decoder regression checks full payload preservation, bad record rejection and
six counters; passes. C binaries built with -Wall -Wextra -Werror. Static aarch64
owlyd/owly build succeeds. Kernel/userspace patches pass reverse-apply checks.
Firmware full-frame delivery, host record runtime framing and owly discovery are
UNVERIFIED. Next: explicit owner-approved guarded boot/capture, per handoff.


## 0004 device test (2026-11-11) — validated host AWDL ingress absent

Owner requested device test and confirmed unlocked phone/Mac ready after reboot.
VERIFIED preflight: independent USB SSH, matching candidate checksum, root and
/home backups plus off-device working backup. Guarded boot with the 180-second
rollback service loaded 0004 (module size 5492736). At uptime 52.60 s the phone
was unlocked and wlan0 connected on 5745 MHz/channel 149. Candidate on-disk hash
matched `2e8cd0b86fa33496ea2dd7e5bdd23b2df3fff05bfc6ce15a0e764bb69d8e1a45`.
Stopped rollback; working module restored on disk (a883237a…9727fda).

Enabled promiscuous mode, ran 30 seconds of icsdump-host-rx with the Mac's AirDrop
window open, then disabled promiscuous mode. No injection performed. Output:

```text
records=6733 rx=2024 tx=0 badfcs=293 empty=949 unknown=1 resync_bytes=0
host_frames=0 ingress_mgmt=26 ingress_data=9 raw_data=0 awdl=0 exported=0 dropped=0
```

Raw-stream verification (independent of decoder summary): 3366 firmware ICS
records (ID 12), 3366 host-status records (0xa002), one time-sync record (0x110),
zero full-host records (0xa001). Counters started at six zeroes and ended at
`26,9,0,0,0,0`. PCAP: 34 AWDL snapshots, all captured 64 / true length 1124,
zero complete AWDL frames.

VERDICT: complete host RX gate NOT PASSED. Telemetry path is operational and
normal validated management/data reached it, but no validated raw AWDL frames
matched. There were no export drops; this is not a ring-capacity/parser limit.
The remaining boundary is before this AWDL hook: firmware filtering/delivery or
earlier host validation. Counters are after validation, so do not claim firmware
is conclusively at fault. Zero raw DATA here also does not prove DATA reception
impossible: no established AWDL peer/data session was created.

Saved local evidence under `~/Work/airdrop-work/out/`:
`host-rx-test.{raw,pcap,log}`, `host-rx-test-dmesg.log`,
`host-rx-test-summary.json`. No owly discovery attempted under the RX gate.

Cleanup VERIFIED: promiscuous mode OFF, capture stopped, Wi-Fi still associated,
rollback service inactive/disabled then removed with its script. No timer remains.
0004 stays loaded until reboot; the preserved prior working module is restored on
disk (SHA-256 `a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`).
Next investigation should instrument earlier receive-stage drops and verify firmware
filter acceptance/monitor delivery; do not repeat the same capture or enlarge ICS
buffers expecting missing bytes. Register writes remain excluded.


## 0005 early-RX investigation and scan comparison (2026-11-11)

Built `0005-gen4m-trace-early-awdl-rx.patch`, adding capture-gated management
entry/null/length/ICV/category/OUI/BSSID counters (record 0xa003), without bypassing
checks. Candidate `buildenv/out/wlan_early_rx.stripped.ko`, SHA-256
`5a8d9123e172c43fd63988927b7df6ded669b6abda4274184c9254f83a25a23f`.
Both version tables: 390 imports, zero mismatches/unknowns. Decoder offline test
passed, including seven early counters. Owner approved guarded boot and capture;
USB/unlocked/channel149 verified. Candidate booted with working Wi-Fi; working
on-disk module restored by stopping rollback service before capture.

Ordinary 30-second promiscuous capture, VERIFIED:

```text
host_frames=0 ingress_mgmt=39 ingress_data=46 raw_data=0 awdl=0 exported=0 dropped=0
early_mgmt=39 null=0 length=0 icv=0 vendor127=0 apple_awdl=0 awdl_bssid=0
```

PCAP has 37 AWDL snapshots, each 64/1124 bytes. All management frames counted at
entry reached the validated hook; none was category 127. This rules out the
instrumented management null/length/ICV checks as the reason for missing AWDL in
that capture. Earlier firmware delivery/classification is still a boundary.

**Trace correction:** 0005's filter log was placed in nicUniCmdSetRxFilter, but
that unified-command implementation is not linked into this preserved build.
Consequently no filter-request line appeared; do not interpret its absence as
proof no command was sent. Symbol inspection of BOTH stock and candidate confirms
nic_rxd_v2_sanity_check, not v3; unified helper/filter symbols are absent. Earlier
v3/unified-path walkthroughs are not the active implementation. The generic
management counters ARE linked and their records were observed, so their results
remain valid. Legacy CMD_ID_SET_RX_FILTER source requests no response, so Linux
promiscuity alone is not firmware acceptance evidence.

### Passive on-channel scan comparison — complete AWDL action RX VERIFIED

Owner explicitly authorized another capture while requesting passive scans on
5745 MHz/channel149. No reload, injection or security-check bypass. Five requests
`iw dev wlan0 scan freq 5745 passive` completed with rc=0 during a 30-second
promiscuous capture using icsdump-early-rx. Wi-Fi stayed associated.

```text
HOST ... mgmt/13 fc=d000 ... len=1124 cap=1124
HOST ... mgmt/13 fc=d000 ... len=1124 cap=1124
host_frames=2 ingress_mgmt=61 ingress_data=61 raw_data=0 awdl=2 exported=2 dropped=0
early_mgmt=61 null=0 length=0 icv=0 vendor127=2 apple_awdl=2 awdl_bssid=2
```

Raw counters start at 39 management/46 data, ending at 61/61: deltas 22/15, with
2 AWDL matched and exported, zero drops. PCAP contains 33 firmware snapshots
(64/1124) plus the two full host frames (1124/1124).

Independent host-side validation used the existing owly-awdl `frame::parse` and
`tlv::tlvs` implementations on both exported frames. Both are subtype-3 MIFs,
1124 bytes, with 19 valid TLVs, including synchronization (type4) and channel
sequence (type18). No truncated TLV errors. This validates the host-record payload
and complete action parsing; it does not establish continuous reception, AWDL DATA
RX, synchronization, peer discovery or transfer.

CONCLUSION: full AWDL action frames can reach the host and the export/parser path
works in scan mode. The remaining issue is delivery outside scans. Firmware
mode/filter behavior is the leading investigation target; do not claim that its
specific cause or continuous solution is established. No owly live run attempted.

Evidence: `~/Work/airdrop-work/out/early-rx-test.{pcap,raw,log}`, its dmesg log,
`scan-rx-test.{pcap,raw,log}`, its dmesg log, `scan-host-frame-{0,1}.bin`,
`scan-rx-test-summary.json`. Phone scan-result logs remain local/private.

Cleanup VERIFIED: sniffer/promiscuity OFF, Wi-Fi connected, rollback inactive and
service/script removed. 0005 remains loaded; working on-disk module hash remains
`a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`.

### Corrected active filter trace prepared — NOT DEVICE-TESTED

Added `0006-gen4m-trace-active-rx-filter.patch` at wlanoidSetPacketFilter in
common/wlan_oid.c (active legacy path). Build succeeds, both version tables
390/390 match, and the diagnostic string is VERIFIED present in the linked module.
Candidate: `~/Work/airdrop-work/buildenv/out/wlan_filter_trace.stripped.ko`;
SHA-256 `ddec5a38b0096f29a17d671bd3241b33988fa9139201d0b9250c49411e374f6d`.
Not staged/loaded/tested. This records submission bits, not firmware acceptance.
Next investigations: prove the actual filter bits sent/overwritten, compare explicit
vendor-action registration with promiscuity, and evaluate supported monitor/sniffer
commands if needed. Any new device mode/load/scan test needs owner approval;
register writes remain excluded.


## 0006 active filter / registration comparison (2026-11-11)

Owner approved guarded boot of the corrected active legacy-filter trace build.
Candidate SHA-256 `ddec5a38b0096f29a17d671bd3241b33988fa9139201d0b9250c49411e374f6d`.
Boot successful, USB/unlocked and Wi-Fi channel149 verified. Stopping rollback
restored working module on disk. Three 20-second ICS capture comparisons, without
requesting scans or injecting frames:

1. Promiscuous baseline: filter trace 0x0c -> 0x2c -> 0x0c. Zero host AWDL,
   23 firmware AWDL snapshots (64/1124). Host counters 42 mgmt /22 data.
2. nlframe rx wlan0 24 7f0017f208 plus promiscuity: registration ACK0,
   netlink frames0, zero host AWDL; 18 snapshots (64/1124). Filter remains
   0x2c while subscribed, no action bit. Counters advance to 91 mgmt /26 data.
3. With separate owner approval, same temporary subscription on p2p0:
   ACK0, netlink frames0, zero host AWDL; 14 snapshots (64/1124). Active trace
   proves submission of combined filter 0x4000002c (ACTION_FRAME + PROMISCUOUS).
   On helper exit filter returns to 0x2c, then 0x0c after promiscuity is disabled.
   Counters end at 91 mgmt /37 data. No early null/length/ICV/category127 matches.

Thus the test DOES submit both relevant bits through the actual legacy command
path; ordinary full AWDL delivery still absent. The source requests no firmware
response, so command submission is not firmware acceptance proof. The station
registration path does not submit the action bit in this test; P2P does. This is
not sufficient to solve the normal-mode receive gate. Scan-mode full MIF reception
remains the only verified way to obtain complete frames so far.

Evidence in `~/Work/airdrop-work/out/`: `filter-baseline*`, `register-wlan0*`,
`register-p2p0*`, `filter-registration-dmesg.log`, `filter-registration-summary.json`.
Subscriptions ended on process exit; promiscuous/sniffer OFF; Wi-Fi stayed
connected. Rollback inactive and service/script removed. 0006 remained loaded,
working on-disk module restored (a883237a…9727fda).

### Next capability probe (0007) prepared and owner-approved for testing

Added optional vendor subcommand93 (hex5d), `AWDL_MONITOR_PROBE`, to queue the
existing CMD_ID_SET_MONITOR (0xfc) wire command. It does NOT enable the driver's
exclusive radiotap path or alter normal software packet processing. This standard
firmware-command experiment contains no register writes or persistent firmware
changes. Firmware support and coexistence remain UNVERIFIED.

Input must be exactly one byte, 0 disable /1 enable. Enable requires active ICS,
connected AIS on channel149/BAND_5G, first radio, valid hardware band0/1. The 16-byte
wire ABI is compile-time checked. Channel remains149 with a 20MHz monitor setting;
ordinary Wi-Fi may be disrupted. Disable reuses stored probe configuration even
if association is lost. A recovery reboot is required after the experiment.

Driver build succeeds; both version tables390/390 match, expected vermagic.
Candidate `buildenv/out/wlan_monitor_probe.stripped.ko`, SHA-256
`0a7526481fc7b56e6089bf0104d2343fd9f41263f4d4bcf86528fc7f3a472ae4`.
Patch `0007-gen4m-monitor-capability-probe.patch` passes reverse-apply check.
Owner explicitly approved a ten-second guarded monitor test and recovery reboot.
Candidate installed with the existing three-minute rollback service and reboot
issued; awaiting owner unlock. No monitor enable has been sent yet. Queue ACK
alone must never be reported as proof of firmware monitor capability.


## Monitor-capability investigation (2026-11-11) — corrected probe receives full MIFs without scans

Initial 0007 boot succeeded, but enable returned EINVAL in the host before the
"monitor probe enable" trace. Invalid byte02 also correctly returned EINVAL;
disable returned0. No firmware monitor enable was sent in that attempt. Capture
still received one full MIF during background activity; it is not monitor evidence.
The three-minute timer restored the working module and rebooted before copying
began. Cancelled the queued local copy/controller process tree so it could not
issue an extra reboot after reconnection. Recovery VERIFIED via USB, module
5509120, working hash a883237a…9727fda and normal channel149 association. Previous
boot journal confirms rollback service stopped at recovery. Evidence retrieved
under `~/Work/airdrop-work/out/monitor-*` and `monitor-probe-previous-kernel.log`.

Source and prior boot log show legacy AIS uses HwBand=AUTO, DBDC mode0, with the
actual channel grant on hardware band0. Added:
- `0008-gen4m-map-legacy-monitor-band.patch`: retain strict connected AIS/149
  validation; map AUTO to band0 ONLY with DBDC explicitly disabled. Other unknown
  mappings remain rejected. Log the complete precondition context.
- `0009-gen4m-classify-host-rx-by-frame-control.patch`: classify the MPDU's actual
  frame-control type rather than assuming the callback path implies DATA. Firmware
  monitor traffic uses the raw-data callback for management frames too. All earlier
  sanity checks stay intact; short QoS headers are rejected.

Corrected candidate: `buildenv/out/wlan_monitor_probe_v2.stripped.ko`, SHA-256
`1296c06fdfd2ebfc059e522257fbc365870031711da60f0438aa058b3a55c2b0`.
VERIFIED expected vermagic and both 390-entry version tables with zero mismatches.
Patches008/009 pass reverse-apply checks. Owner approved corrected guarded test
and recovery reboot; source script `addons/airdrop/tools/run-monitor-probe-test.sh`
validated and checksum-verified on the phone before execution. Script preserves
results locally, disables probe, restores on-disk module and reboots on exit/error.

### Corrected on-device result — full action RX positive, coexistence unresolved

At boot: independent USB/unlocked, working channel149 link, candidate hash verified,
rollback active. Invalid byte02 rejected. Enable/disable requests each ACK0.
Controller completed with rc0 and restored/rebooted automatically. No scans or
injection were requested. Kernel context and mode traces:

```text
monitor context bss=0 state=0 rf=2 ch=149 hw=4 dbdc=0
[71.162849] monitor probe enable=1 band=0 channel=149
[81.182599] monitor probe enable=0 band=0 channel=149
host_frames=66 ingress_mgmt=71 ingress_data=1312 raw_data=1105 awdl=66 exported=66 dropped=0
early_mgmt=71 null=0 length=0 icv=0 vendor127=0 apple_awdl=0 awdl_bssid=0
```

All 66 host frames are unencrypted MIFs (fc d000), length1124. Owly's existing
frame/TLV parsers independently validated ALL66: subtype3, 19 valid TLVs each,
synchronization and channel sequence present. Full RX spans9.679s in the10s probe
window. This positive traffic result establishes firmware monitor functionality
beyond the queue ACK. Early management category counters stay0 because these MIFs
arrive through the raw-data callback, confirming the necessity of patch0009.

STA remained associated on149, but one gateway ping passed before, failed during,
and passed after monitoring. This single-sample test does not establish sustained
normal Wi-Fi coexistence; treat monitoring as potentially disruptive/exclusive.
No live owly discovery, AWDL DATA RX, independent long-payload TX capture, IPv6
reachability or file transfer is proven.

Evidence: `~/Work/airdrop-work/out/monitor-v2-evidence/` contains raw/pcap,
controller result, enable/disable times and ACKs, during/before/after link/ping
logs, dmesg, all66 extracted host frames, `owly-validation.log` and `summary.json`.

Recovery VERIFIED: working module5509120 loaded, on-disk SHA-256
`a883237ac36c176cdc0458d5bc33f8d7e786e49e1724056ac9fd8eabd9727fda`, normal
channel149 Wi-Fi. Promiscuous/capture/probe OFF after reboot, rollback inactive
and service/script plus temporary controller removed. No timer remains.

## Owner requirement implemented — future userspace builds Fixed only (2026-11-11)

MediaTek backend patch `0004-owly-mediatek-fixed-channel.patch` changes AWDL
Presence to Fixed, announcements to FIXED, capability mode to fixed, and rejects
any station frequency except5745/channel149. It never follows an AP channel change.
Generic injection rejects the backend-specific Fixed variant; it cannot be selected
through the generic quirks table. No main-app transport or packaging changed.

VERIFIED:38 radio library unit tests pass; static aarch64 owlyd/owly rebuild
succeeds. Current artifacts `out/owlyd-fixed149` and `out/owly-fixed149`:
- owlyd SHA-256 d2df1ba360454d357d37e16fca20f5420f4be58bc8edfbf0f13d872fe0fee5ed
- CLI SHA-256 817611c138798e38812644aaf527e89181608d78ff6b2c6aca3eb33edb6cc18b

Not deployed/run live. Earlier Shared-mode binaries remain historical artifacts;
do not use them for future tests. Logs `out/fixed-mode-{tests,build}.log`.
Fixed presence is an advertised scheduling policy, not proof of exclusive radio
ownership or infrastructure coexistence. Next live work needs owner approval:
Fixed149 discovery with monitor RX and bounded recovery, then DATA/link tests.


## Simultaneous monitor RX and unencrypted TX (2026-11-11)

Owner-approved guarded boot reused the genuine Android-clang 0001–0009 candidate
SHA-2561296c06f…c2b0. No module rebuild or Shared-mode userspace was used.
`run-monitor-probe-test.sh --tx` enables TX capture and injects exactly one short
broadcast action and DATA frame while firmware monitor reception is enabled.
Both vendor90 requests ACKed0. Raw ICS parsing finds one50-byte action (`d000`)
and one48-byte DATA (`0800`), entire payload matches, correct true lengths, no
Protected or Retry bits. Comparison allows firmware duration/sequence rewrites.
Phone records therefore pass simultaneous TX/RX; independent over-the-air
confirmation and DATA payloads longer than60 bytes are still unverified.

Monitor enable/disable trace: uptime101.600393 /112.659673 seconds, band0/channel149.
Capture exported74 full1124-byte action MIFs, all owly-validated with19 TLVs and
sync/channel sequence. Counters: management1,data1780,raw1736,matched74,exported74,
dropped0; early management1 and every early-drop/vendor counter0. No AWDL DATA RX.
One gateway ping passed before, failed during, passed after: coexistence unresolved.
Controller rc0; baseline restored and recovery reboot verified: loaded5509120,
on-disk hash a883237a…9727fda, associated149, temporary recovery controls removed.
Evidence remains private/local at `~/Work/airdrop-work/out/monitor-tx-evidence/`.

Operational correction: `/tmp` is cleared during phone reboot. First controller
launch failed with missing script and made no radio changes. Re-copied controller
post-boot, removed stale controller-result, ran at uptime98.53 seconds with rollback
still active. Do not interpret stale logs from an earlier monitor-v2 run as success.
Next gate is bounded Fixed149 owly peer discovery; monitor lifecycle stays external
and ICS must have a single reader. Main app remains unavailable/experimental.


## First live Fixed149 owly startup and channel-query diagnosis (2026-11-11)

Owner approved guarded peer discovery; same kernel candidate and original Fixed149
userspace binaries. Owlyd served on a private bus, but `doctor` returned missing
radio/channel and exit1. Controller stopped before radio-up/ICS/monitor/injection,
restored configuration mount and baseline, and rebooted. Loaded baseline5509120,
hash a883237a…9727fda, associated149 verified; temporary rollback removed.

Confirmed source/device mismatch: `System::link_freq` uses GET_INTERFACE freq,
but `iw dev wlan0 info` omits frequency/channel. `iw dev wlan0 link` reads the
associated BSS and reports5745.0. Backend patch0005 adds a connected-BSS fallback
only when generic frequency is absent. Requires an explicit Connected line,
integer or zero-decimal MHz; disconnected, missing and malformed results reject.
Fixed149 check unchanged. 39 radio library tests pass. No kernel rebuild needed.
Discovery remains untested: no peer result can be inferred from this early stop.


## Fixed149 radio-up works; ICS empty read ends the lease (2026-11-11)

Owner-approved corrected test passed the probe and created awdl0 at the expected
link-local IPv6 address. Log: fixed mode up on wlan0/channel149; Fixed announcement
64x16ms every3s. After109ms, AWDL stopped with unexpected EOF; no monitor-enable
trace or peer sample. Controller rc1 restored/rebooted baseline; recovery verified.
Evidence: `~/Work/airdrop-work/out/fixed-discovery-bss-evidence/`.

Driver gl_ics.c confirms zero-byte read means empty ring, not stream termination.
Backend patch0006 converts0 to WouldBlock within AsyncFd::try_io, so cached readiness
clears and data is awaited. Other read errors propagate. Real-descriptor regression
checks nonempty bytes, empty read mapping and EBADF preservation;40 library tests
pass. Fixed-only static aarch64 rebuild succeeded, artifacts owly{,d}-fixed149-rxwait.
No kernel rebuild. New bounded discovery test awaits explicit owner approval.


## Live Fixed149 AWDL peer discovery PASS and recovery verified (2026-11-11)

The owner-approved receive-loop build ran for the full30-second monitor window,
controller_rc0. One nearby AWDL peer appeared and remained present in all six
5-second peer samples. Owly stayed in Fixed149, with no link-loss or peer-removal
log. Last periodic counters at30s after radio-up (not final stop-time totals):
TX action724,unicast8,multicast15; RX action236,DATA8,malformed1,delivered0;
radio full/gave-up and no-peer/queue/expired drops all0. Mode/peer discovery gate
passes. Parsed DATA reception observed; no IPv6 packet delivered to awdl0.

Owner-unlocked recovery verified baseline5509120/hash a883237a…9727fda, Wi-Fi149,
and successful gateway ping. awdl0 and temporary config mount gone, no owly
processes, rollback inactive/disabled; temporary service/script/controller removed.
All evidence is local/private at `~/Work/airdrop-work/out/fixed-discovery-rxwait-evidence/`.
No concurrent ICS reader/raw capture. One malformed frame occurred; prior zero-
malformed intermediate sample must not be represented as the whole-run result.
Next gate is bidirectional IPv6/directed DATA, then Finder receiver advertisement
and actual transfer. No receiver visibility, long-DATA integrity or full AirDrop
support claim is justified yet. Kernel unchanged; userspace Fixed-only patches1–6.


## Explicit IPv6 round trips pass; Mac-initiated result still pending (2026-11-11)

Same Fixed149 build, guarded owner-approved test, controller_rc0,33-second monitor
window. Phone ping16 bytes:2 sent/1 received,50% loss,198.905ms,rc1. Phone ping384
bytes:2 sent/2 received,0% loss,215.962/240.935/265.908ms,rc0. Kernel TAP received
3 packets/970 bytes. Last periodic node counters: RX action244/DATA11/malformed1/
delivered3; TX action724/unicast12/multicast17. All6 samples retained Mac peer.
This proves bidirectional IPv6 packet traffic in phone-initiated round trips,
including384-byte payloads; reliability, throughput and file transfer remain open.

Owner supplied Mac awdl0 address/MAC; MAC matches peer. Mac pasted only a ping
header, then repeated UDP-connect no-route errors after phone recovery. Neither
is a successful Mac-initiated reply. Error exits before -c count is attempted.
Own owly neighbour-echo replies are intentionally consumed before delivered stats;
delivered0 in earlier test was insufficient to rule out working IPv6.

Recovery verified baseline5509120/hash a883237a…9727fda, Wi-Fi149/gateway ping,
no awdl0/config mount/processes, rollback inactive/disabled; temporary controls
removed. Evidence: `~/Work/airdrop-work/out/fixed-ipv6-evidence/`. Owner agreed to
a synchronized repeat: ready marker after monitor enable+expected peer, then ask
Mac to ping5 times while active, with same guarded restoration. No rebuild.


## Synchronized reverse-ping failure and firewall evidence (2026-11-11)

Owner agreed synchronized repeat. Readiness verified monitor ACK0/awdl0/expected
Mac before requesting Mac ping. Controller_rc0. Phone16-byte and384-byte tests
both2/2 replies,0% loss; last periodic RX402 action/26 DATA/1 malformed/14 delivered;
TAP final RX19 packets/7738 bytes. Owner first selected received replies but later
pasted complete output:60 sent/0 received/100% loss. The starting PING6 header had
been mistaken for a reply. Prior reverse-success statement corrected; exact
Mac timing not captured and -c60 differed from requested -c5. Mac initiation FAIL
for supplied output; phone-originated round trips PASS.

Recovery verified baseline5509120/hash a883237a…9727fda, Wi-Fi149 and gateway ping,
no awdl0/config mount; inactive recovery controls removed. Evidence private at
`~/Work/airdrop-work/out/fixed-ipv6-sync-evidence/` including firewall-after-recovery.rules.

Phone IPv6 firewall INPUT policy DROP; connman-INPUT accepts ipv6-icmp with
`! --icmpv6-type 128/0`, then RELATED/ESTABLISHED. New echo requests are excluded;
reply traffic to phone-originated ping is accepted. echo_ignore_all=0. This strongly
explains directional behavior. Prepare a new owner-approved test with one scoped
awdl0/source-Mac/128/destination-phone/128/type128 ACCEPT rule, saving hit counters.
No broad firewall disable, persistent changes or kernel rebuild. Controller cleans
only a rule it added, preserves existing exact rule, then restores/reboots baseline.


## Reverse ping fixed with scoped firewall exception (2026-11-11)

Owner explicitly approved new guarded driver test plus temporary echo-request
rule. Same Fixed149 kernel/userspace, no rebuild. --ipv6-echo adds only an INPUT
ACCEPT for expected Mac source/128, actual phone destination/128, awdl0 and ICMPv6
type128; preserves any identical preexisting rule, removes only a rule it adds.
Owner observed actual `392 bytes from ...` Mac replies, unlike earlier header-only
report. Rule counter49 packets/21168 bytes confirms directed requests were accepted.
Phone16-byte and384-byte pings both2/2 replies,0% loss,rc0. Mac final statistics
not supplied, so reverse-direction total/loss is not quantified.

Controller_rc0,53-second monitor window. Last periodic stats: RX441 action/62 DATA/
0 malformed/50 delivered; TX1205 action/65 unicast/16 multicast. TAP final RX53
packets/22902 bytes, TX85 packets/28378 bytes with2 TX drops. Not a throughput or
long-duration reliability claim. Both initiation directions now work; echo-request
firewall policy explains the earlier asymmetric ping failure. No new kernel fix.

Rule absent before test, absent in after-cleanup snapshot and absent after recovery.
Baseline5509120/hash a883237a…9727fda, Wi-Fi149/gateway ping verified; no awdl0,
configuration mount or test processes, temporary recovery controls removed.
Evidence: `~/Work/airdrop-work/out/fixed-ipv6-echo-evidence/` including summary and
firewall snapshots. No persistent exception. ICMP allowance was diagnostic; it is
not evidence a transfer needs the same rule. Next: receiver advertisement/Finder
visibility, then small real transfer. Main app remains experimental/unavailable.


## Finder receiver visibility PASS; transfer not attempted in first window (2026-11-11)

Same Fixed build, owner-approved guarded --receive test. Temporary Mac-only TCP8771
listener restriction, root-private test identity/output folder, private bus/config.
Owly advertised Jolla AirDrop Test with flags0x089 and Fixed announcement schedule;
logged seen-by the expected Mac. Owner confirmed visibility in Finder. No /Ask
or received file: owner was finding the file when the timed window ended. No
transfer verdict from this run. Controller_rc0; loaded baseline5509120/hash
 a883237a…9727fda, Wi-Fi149/gateway ping and listener-rule removal verified.
Evidence: `~/Work/airdrop-work/out/fixed-receiver-visibility-evidence/`; phone run
archived as fixed-receiver-visibility. Owner then confirmed file ready and approved
repeat with identical artifacts/controller and fresh fixed-receiver directory.


## First real AWDL AirDrop image transfer PASS (2026-11-11)

Owner confirmed file ready and approved repeat guarded receiver test. Same kernel
0001–0009/Fixed userspace0001–0006, no rebuild. Receiver ready verified before
requesting send. Finder showed Jolla AirDrop Test; owner reported successful send
and clarified the file was an image. Receiver logged /Discover, /Ask public.png
72419 bytes, and completed saved path. Saved bytes72419, SHA256
f0dbca33780badfa10bd5c601d1e25b9ebd4cf2c9839e439ae74961f51c41720.
All13 PNG chunk CRCs and compressed-stream completion validate. Original Mac hash
not supplied; no source-hash equality claim. PNG kept private; no visual inspection
or external upload. Text fixture hash does not apply to this user-selected image.

Receiver awdl0 link-local/TCP8771, flags0x089, Fixed announcement schedule, expected
Mac peer149. Temporary listener restriction excluded other sources; no echo-request
allowance required for transfer. Private runtime identity/config/bus, main app
unchanged.93-second monitor window; controller_rc0. Last periodic RX791 action/
117 DATA/0 malformed/91 delivered; TX2173 action/111 unicast/1298 multicast.
One72KB Mac→phone transfer proven; throughput, reliability, reverse file transfer
and normal Wi-Fi coexistence are separate pending gates.

Recovery verified baseline5509120/hash a883237a…9727fda, Wi-Fi149/gateway ping;
no awdl0/config mount/processes, listener restriction absent, rollback inactive/
disabled and temporary controls removed. Candidate not installed/loaded. Evidence:
`~/Work/airdrop-work/out/fixed-receiver-transfer-evidence/`; received image remains
in phone private test output. No persistent feature enablement. Next engineering
work is safe monitor lifecycle/optional-addon integration and broader tests; keep
Fixed-only requirement and main transport experimental/unavailable.


## Phone-to-Mac send attempts and BLE/listener diagnosis (2026-11-12)

Owner authorized same PNG return transfer, Mac Wi-Fi on without sharing phone's
router. Phone still hears Mac AWDL frames on149. First attempt held safely because
cached Mac address was stale after Mac network change; no sender launched. Owner
confirmed new address matches peer; automatic baseline recovery verified. Evidence:
`~/Work/airdrop-work/out/fixed-sender-stale-target-evidence/`.

Confirmed-target retry used diagnostic --mac (8770, no mDNS) and --no-ble. IPv6
TCP Connection refused throughout30s, sender_rc2/controller_rc1. No /Ask or send.
Baseline5509120/hash a883237a…9727fda, Wi-Fi149 and inactive controls cleanup verified.
Owner's sharingd LISTEN query initially produced no output despite open Finder.

Existing normal owly path includes anonymous BLE wake-up and mDNS+peer discovery.
Read-only phone check: actual BlueZ adapter hci1, Powered true,16 supported adverts.
Ran45s normal browse on wlan0 with working driver (no reboot/monitor/injection).
ActiveInstances1 during check and0 afterward, Bluetooth power stays true. Owner
reported listener query now responds; exact output requested, not yet supplied.
No BLE-caused Mac listener activation or port value claim until actual output.
Next test should use normal BLE/discovery path with receiver identity selection;
no new kernel build justified. Return-file SHA recorded; reverse transfer unproven.


## Phone-to-Mac image transfer PASS via normal BLE/discovery (2026-11-12)

Owner supplied actual Mac lsof output: sharingd IPv6 *:8770 LISTEN, twice. Earlier
no-output/Connection-refused matched inactive receiver, not a WLAN RX/TX failure.
Normal BLE wake-up check on working driver registered1 advert then released to0,
Bluetooth Powered=true throughout. Corrected controller removed --no-ble and used
--to confirmed MAC instead of diagnostic --mac; native mDNS/peer discovery selected
owner's Mac by its returned name and endpoint. Same Fixed kernel/userspace; no build.

Owner accepted/received airdrop-return-test.png and says image is good. Sender
logged accepted,63834/63834 encoded upload bytes,delivered; sender_rc0/controller_rc0.
Source PNG72419 bytes, SHA256f0dbca33780badfa10bd5c601d1e25b9ebd4cf2c9839e439ae74961f51c41720.
Mac checksum output requested, not yet supplied; no exact byte-equality claim.
Mac Wi-Fi on without phone's router, direct AWDL endpoint; same-router join not needed.
Monitor20s. Last periodic RX158 action/83 DATA/0 malformed/78 delivered;
TX482 action/88 unicast/23 multicast. One image transfer each direction now proven.

Recovery verified baseline5509120/hash a883237a…9727fda, Wi-Fi149/gateway ping,
BLE adverts0/Powered true; no awdl0/config mount/test process, temporary controls
removed and no timer. Evidence private at `~/Work/airdrop-work/out/fixed-sender-success-evidence/`.
Source/private output retained, candidate not installed/loaded, main app unchanged.
Next: Mac checksum, safe optional-addon lifecycle/live selection and broader tests.


### Owner checksum confirmation (2026-11-12)

Owner replied "Correct" to the explicit Mac shasum-check request. Record owner-
confirmed correct checksum; raw command output not supplied. Do not describe this
as an independently performed hash comparison. Transfer protocol delivery, image
receipt/viewing and full baseline/Wi-Fi/Bluetooth recovery remain verified.
