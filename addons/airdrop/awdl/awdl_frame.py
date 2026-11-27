#!/usr/bin/env python3
# AWDL frame builder for the Media Share AirDrop add-on (experimental).
# Emits a complete 802.11 vendor-specific action frame carrying an AWDL
# Periodic Sync Frame (PSF) or Master Indication Frame (MIF), ready to hand to
# the gen4m INJECT_FRAME vendor command (vq wlan0 ce7 5a <hex>).
#
# Frame layout references: OWL (seemoo-lab/owl) and the AWDL protocol notes.
# This is a minimal, Wireshark-dissectable PSF; the sync/election fields are
# placeholders to be driven by the AWDL state machine.
#
# usage: awdl_frame.py <src-mac 50:56:a8:07:00:4e> [psf|mif]
import struct, sys, time

AWDL_MCAST = bytes.fromhex("002500ff9473")   # 00:25:00:ff:94:73
APPLE_OUI  = bytes.fromhex("0017f2")
CAT_VENDOR = 0x7f
AWDL_TYPE  = 0x08
AWDL_VER   = 0x10
SUB_PSF    = 0x00
SUB_MIF    = 0x03
SOCIAL     = [6, 44, 149]

# AWDL TLV ids
TLV_SYNC_PARAMS   = 0x04
TLV_ELECTION      = 0x05
TLV_CHAN_SEQ      = 0x06
TLV_DATAPATH      = 0x0c
TLV_ARPA          = 0x10
TLV_VERSION       = 0x15

def tlv(t, v):
    return bytes([t]) + struct.pack("<H", len(v)) + v

def mac(s):
    return bytes(int(b, 16) for b in s.split(":"))

def awdl_body(subtype, self_mac):
    now = int(time.time() * 1e6) & 0xffffffff
    b = bytearray()
    # AWDL fixed header (16 bytes)
    b += bytes([CAT_VENDOR]) + APPLE_OUI + bytes([AWDL_TYPE, AWDL_VER, subtype, 0x00])
    b += struct.pack("<I", now)            # PHY tx time
    b += struct.pack("<I", (now + 1024) & 0xffffffff)  # target tx time

    # Sync Parameters TLV (0x04): next AW channel, channel sequence anchor, etc.
    sync = bytearray(0x0e)
    sync[0] = 0                     # next AW seq
    sync[1] = 0                     # AW period low
    struct.pack_into("<H", sync, 2, 16)   # AW counter / period
    sync[4] = SOCIAL[1]             # primary social channel (44)
    b += tlv(TLV_SYNC_PARAMS, bytes(sync))

    # Election Parameters TLV (0x05)
    el = bytearray(21)
    el[3] = 0                       # height
    struct.pack_into("<I", el, 4, 0x00000000)  # master metric
    el[8:14]  = self_mac           # master addr (self = we think we're master initially)
    el[14:20] = self_mac           # self addr
    b += tlv(TLV_ELECTION, bytes(el))

    # Channel Sequence TLV (0x06): 16 slots across the social channels
    cs = bytearray(4 + 16)
    cs[0] = 15                      # count - 1
    cs[1] = 0x00                    # encoding (legacy)
    cs[2] = 0x00                    # duplicate count
    cs[3] = 0x03                    # step count
    for i in range(16):
        cs[4 + i] = SOCIAL[i % len(SOCIAL)]
    b += tlv(TLV_CHAN_SEQ, bytes(cs))

    # Data Path State TLV (0x0c): advertise AirDrop/data-path readiness
    dp = bytearray(16)
    dp[0] = 0x01                    # flags: data path active
    dp[2:8] = self_mac
    b += tlv(TLV_DATAPATH, bytes(dp))

    # Version TLV (0x15): AWDL v1.0, device class
    b += tlv(TLV_VERSION, bytes([0x10, 0x04]))
    return bytes(b)

def frame(self_mac_str, subtype):
    self_mac = mac(self_mac_str)
    # 802.11 vendor-specific action management frame header (24 bytes)
    fc  = struct.pack("<H", 0x00d0)        # mgmt, action
    dur = struct.pack("<H", 0)
    seq = struct.pack("<H", 0)
    hdr = fc + dur + AWDL_MCAST + self_mac + AWDL_MCAST + seq
    return hdr + awdl_body(subtype, self_mac)

if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("usage: awdl_frame.py <src-mac> [psf|mif]")
    sub = SUB_MIF if (len(sys.argv) > 2 and sys.argv[2] == "mif") else SUB_PSF
    print(frame(sys.argv[1], sub).hex())
