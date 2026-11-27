# Official Sailfish OS device hardware (researched 2026-11-10)

Sources are listed per row. "NOT FOUND" means three or more sources were tried. Items marked (inferred) are not stated by a source.
Source keys: SF = https://docs.sailfishos.org/Support/Supported_Devices/ ; BT = https://github.com/sonyxperiadev/bug_tracker ; WP-x = https://en.wikipedia.org/wiki/Sony_Xperia_x ; Q-nnn = Qualcomm Snapdragon nnn product brief ; SK = sonyxperiadev/kernel defconfigs and device trees.

## Jolla devices

| Device | SoC | Wi-Fi | Bluetooth | Sailfish / kernel | Notes and sources |
|---|---|---|---|---|---|
| Jolla Phone (2026), model jp2601 | MediaTek MT6858 = Dimensity 7100 (kernel patch wording, July 2026; Jolla store agrees). Mainline pinctrl driver drivers/pinctrl/mediatek/pinctrl-mt6858.c exists in Linux master (GPL-2.0-only, MediaTek and Jolla authors) | Wi-Fi 6 (a/b/g/n/ac/ax), 1T1R, no 6 GHz (inferred); on-SoC platform driver "wlan"; `iw phy` on the device: AP, P2P-client, P2P-GO; no monitor mode, no NAN listed | 5.4 (MediaTek, Jolla store); GSMArena says 6.0, another site 5.3, unresolved. BlueZ 5.87; LEAdvertisingManager1 present, 16 instances, HardwareOffload, 1M/2M/Coded | Sailfish 5.2 shipped, device runs 5.3 devel; kernel 6.12.38 | NFC yes. USB OTG not documented. Sources: ratatoskr.run/linux-devicetree/2026/07/17243004/t ; mediatek.com/products/smartphones/mediatek-dimensity-7100 ; forum.sailfishos.org/t/jolla-phone-2-detailed-specifications/30651 ; commerce.jolla.com/products/jolla-phone-october-2026 ; live checks on the device |
| Jolla C2 Community Phone (Reeder S19 Max Pro S) | Unisoc UMS9230 (Tiger T606 / T7200) | 802.11 a/b/g/n/ac, 2.4 and 5 GHz; Unisoc sc2355 combo, driver sprdwl (module sprd_wlan_combo); suspend/resume errors in driver reported | 5.0 (shared combo chip); exact part NOT FOUND | Sailfish 5.0, kernel 5.4, Android 13 BSP | NFC NOT FOUND. USB-C; OTG NOT FOUND (mainline port: simple devices only). Hotspot broken on mainline port. Kernel in mer-hybris repos s19mps-kernel. Sources: fosdem.org/schedule/event/9KYVGM-jolla-c2 ; forum.sailfishos.org/t/c2-wifi-strange-issue/25032 ; forum.sailfishos.org/t/mainline-linux-kernel-for-the-jolla-c2/21382 ; commerce.jolla.com/products/jolla-community-phone |

## Sony Xperia (official Sailfish support)

| Model | SoC | Wi-Fi / BT (Qualcomm brief) | Wi-Fi driver (SK config) | SFOS kernel | Other |
|---|---|---|---|---|---|
| 10 II (XQ-AU52) | Snapdragon 665 (SM6125, seine) | Integrated 1x1 802.11ac, 2.4/5 GHz, BT 5.0 | qcacld-3.0 (ICNSS); DT node bt_wcn3990 | 4.14 | 4 GB / 128 GB, 3600 mAh, NFC, USB-C. Docomo SO-41A page confirms Wi-Fi Direct. Sources: SF, BT, WP-10_II, Q-665, SK aosp_seine_pdx201_defconfig |
| 10 III (XQ-BT52) | Snapdragon 690 5G (SM6350, lena) | FastConnect 6200: 802.11ac Wave 2 ("Wi-Fi 6-ready"), BT 5.1 | qcacld-3.0 with NAN and NAN datapath; bt_wcn3990 | 4.19 | 6 GB / 128 GB, 4500 mAh, NFC, USB-C. Sources: SF, BT, WP-10_III, Q-690, SK aosp_lena_pdx213_defconfig |
| 10 IV (XQ-CC54) | Snapdragon 695 5G (SM6375, murray) | FastConnect 6200, 802.11ac Wave 2, BT 5.2 per brief (Wikipedia: 5.1, unresolved) | qcacld-3.0 with NAN; CNSS2 / ICNSS2 | 5.4 | 6 GB / 128 GB, 5000 mAh (from other variants), NFC. Sources: SF, BT, WP-10_IV, Q-695, SK aosp_murray_pdx225_defconfig |
| 10 V (XQ-DC54) | Snapdragon 695 5G (SM6375, zambezi) | Same as 10 IV | qcacld-3.0 with NAN (ICNSS2) | 5.4 | 6 or 8 GB / 128 GB, 5000 mAh, NFC, USB-C 2.0. Sources: SF, BT, WP-10_V, Q-695, SK aosp_zambezi_pdx235_defconfig |
| 10 / 10 Plus | Snapdragon 630 / 636 | Integrated 1x1 802.11ac, BT 5.0 | qcacld-3.0 (ICNSS) | 4.9 | 3-4 GB / 64 GB, NFC. Sources: SF, BT, WP-10, Q-630, Q-636 |
| XA2 / Plus / Ultra | Snapdragon 630 (nile) | Integrated 1x1 802.11ac, BT 5.0 | qcacld-3.0 (ICNSS) | 4.4 | XA2: 3 GB / 32 GB, 3300 mAh. Plus and Ultra details NOT FOUND |
| X (F5121/F5122) | Snapdragon 650 (MSM8956, loire) | NOT FOUND in a brief | Broadcom bcmdhd (not qcacld) | not in SF | BT 4.2, micro-USB with OTG, EOL |

Xperia 10 VI: no official support found.

## Not found in any source (needs on-device checks)
- Exact WCN part number for every Qualcomm device (DT labels say bt_wcn3990 generically).
- Monitor mode on any Xperia. ath10k list doubts it for WCN3990 firmware.
- BLE 5 extended advertising per phone. BT 5.0+ lists it as optional; the Android API isLeExtendedAdvertisingSupported() or BlueZ capability properties decide.
- USB OTG per device (Xperia X only).
- mDNS and BLE behaviour in suspend. Only lead: the Bluetooth HAL wakelock can block suspend (porters IRC log, 2025-10-13).
- GSMArena could not be read (paywall).

## Implications for the app
- AWDL (AirDrop) needs monitor mode plus injection. None of the checked devices shows monitor mode, so AirDrop stays an unavailable stub.
- Wi-Fi Direct: the Jolla Phone exposes P2P-client and P2P-GO, so a Quick Share bandwidth upgrade is plausible there. Xperia support is unverified except the 10 II (Docomo).
- Best Xperia test targets for BLE and suspend: 10 III, 10 IV, 10 V (BT 5.1/5.2, NAN enabled in the Wi-Fi driver). Add the 10 II as a cross-generation check.
- Always find the Bluetooth adapter dynamically; on the Jolla Phone it is hci1.
