# Kernel build-kit / GPL source request for the Jolla Phone (2026, jp2601)

Purpose: to build out-of-tree and modified kernel modules for the Jolla Phone 2026, we need the
matching kernel sources and build artifacts. This is the blocker for the AirDrop driver route
(see docs/airdrop-findings.md): enabling 802.11 data-frame injection needs either a patched
`cfg80211` core or a patched `wlan_drv_gen4m_6858` module, and both require this kit.

## Device facts (from the device, VERIFIED)
- Model jp2601, SoC MediaTek MT6858 (Dimensity 7100), aarch64.
- Kernel `6.12.38-4k`, vermagic: `6.12.38-4k SMP preempt mod_unload modversions aarch64`.
- Kernel config: `CONFIG_MODVERSIONS=y`, `CONFIG_MODULE_SIG=y` (SIG_FORCE not set), `CONFIG_CFG80211=m`, `CONFIG_MAC80211=m`.
- Wi-Fi driver: MediaTek gen4m, module `wlan_drv_gen4m_6858.ko`, license "Dual BSD/GPL", source path embedded as `vendor/mediatek/kernel_modules/connectivity/wlan/core/gen4m/...`.

## What we need (any one of these, in order of preference)
1. The **kernel-devel / build kit** for exactly `6.12.38-4k`:
   - kernel headers, `.config` (or `/proc/config.gz` matches), `Module.symvers`, and the arm64
     cross-toolchain config, so out-of-tree modules build with matching MODVERSIONS CRCs.
2. The **full GPL kernel source** for this build (kernel plus the out-of-tree `connectivity/wlan`
   gen4m tree and its `Makefile`/`Kbuild`), which is covered by GPL-2.0 and Jolla's stated
   "full source code access" for licensees.
3. Confirmation of **module-signing policy**: with `CONFIG_MODULE_SIG=y` but `SIG_FORCE` unset,
   unsigned modules should load (tainting the kernel). Please confirm, and if a developer
   signing key or an unlock path exists, how to use it.

## Where to look first (before/instead of a formal request)
- GitHub orgs: `github.com/mer-hybris` and `github.com/sailfishos` (kernel adaptation repos are
  usually named `kernel-adaptation-<device>` or under a device tree). As of this writing no
  jp2601 kernel repo was found publicly indexed — the device is new (2026).
- Sailfish OS forum (forum.sailfishos.org) device thread, and the postmarketOS wiki page
  `Jolla_Phone_2026_(jp2601)` for links as they appear.
- Jolla support / care, citing GPL-2.0 source availability for the shipped kernel and the
  gen4m module.

## Draft message to Jolla (no personal data; fill in your own contact)

> Subject: GPL kernel source and module build kit for Jolla Phone (jp2601, kernel 6.12.38-4k)
>
> Hello,
>
> I own a Jolla Phone (2026, jp2601) and am doing on-device development that needs to build
> kernel modules against the shipped kernel. Could you point me to, or provide:
>  1. the kernel-devel package for 6.12.38-4k (headers, .config, Module.symvers), and
>  2. the corresponding GPL-2.0 kernel source, including the out-of-tree MediaTek gen4m
>     Wi-Fi driver (connectivity/wlan/core/gen4m) and its build files.
> I would also appreciate confirmation of the module-signing policy for developer builds
> (CONFIG_MODULE_SIG is set but SIG_FORCE appears unset).
>
> Thank you.

## After the kit arrives
1. Reproduce a clean build of `wlan_drv_gen4m_6858.ko` unmodified; confirm it loads.
2. Prototype data-frame injection by one of:
   - a `cfg80211` core patch relaxing the `ieee80211_is_mgmt` check on NL80211_CMD_FRAME, or
   - a new gen4m vendor subcommand that calls the module's internal frame-TX with caller bytes
     (the module's `_mtk_cfg80211_mgmt_tx` worker does not gate on frame type — VERIFIED).
3. Test whether the firmware actually transmits a data-typed frame to the AWDL BSSID on a
   hopped channel. This is the remaining unknown; if it refuses, the driver route is dead.
