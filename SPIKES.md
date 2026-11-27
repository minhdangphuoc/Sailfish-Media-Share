# Manual spike runbook (S1, S2, S3)

Tester runs these by hand and reports results back. Devices: one Jolla phone, one Nothing Phone (stock-like Google Quick Share), one Linux machine on the same Wi-Fi. Record every result, including failures. Nothing here needs code from this repo except S1's throwaway program, which the builder provides.

Write results to a copy of the "Result" block under each spike. Note device models, Sailfish version (`cat /etc/os-release`), Android version, and the Wi-Fi network (home router, 2.4 or 5 GHz, guest network off).

## S1. Does LocalSend work on the Jolla phone? (blocks everything)

Why: LocalSend is v1.0. This proves multicast, firewall and TLS on a real device.

1. Install the desktop LocalSend app on the Linux machine and the Android LocalSend app on the Nothing Phone. Install the existing community app (harbour-localsend, OpenRepos) on the Jolla phone, if available for your version.
2. All three on the same Wi-Fi. On the Jolla phone, open the app.
3. Check, and note yes/no for each:
   - Does the Jolla phone see the Linux machine and the Nothing Phone in the list?
   - Do they see the Jolla phone?
   - Send a small file (1 MB) each way: Jolla to Linux, Jolla to Nothing, Linux to Jolla, Nothing to Jolla.
   - Send a 500 MB file Jolla to Linux. Note speed and whether it finishes.
4. Screen-off test: lock the Jolla phone for 10 minutes, then try to send to it from the Linux machine. Does it still receive or show up?
5. Firewall: on the Jolla phone over ssh, run `sudo iptables -S | head -40` and `ss -lntu | grep 53317`. Paste the output.
6. Multicast: on the Linux machine run `sudo tcpdump -ni any udp port 53317 -c 20` while the Jolla app is open. Paste what you see.

Result: (yes/no per item, plus pasted output)

## S2. Does the Nothing Phone talk to a third-party Quick Share receiver?

Why: decides how Quick Share receive works for stock Android. Samsung is NOT covered by this spike (no Samsung device).

Setup: on the Linux machine, in a new empty directory, download `rquickshare` (github.com/Martichou/rquickshare) and follow its README to run it. It is for testing only. Do not copy any of its code into this repo (GPL-3.0).

1. On the Nothing Phone, open the share sheet on a photo, choose Quick Share, set visibility to "Everyone" (not "Contacts" or "Your devices").
2. Does the Linux machine appear in the phone's list? How long did it take? Did it need Bluetooth on, or did Wi-Fi alone work?
3. Send a 5 MB photo. Did the Linux side get an accept prompt? Did it complete?
4. Try the other direction if rquickshare supports it: Linux to phone. Does the phone show it as a receiver?
5. Repeat step 2 with Bluetooth OFF on the phone and on the Linux machine. Note the result.
6. Run `avahi-browse -art | grep -i FC9F5ED42C8A` on the Linux machine while the phone is on the Quick Share screen. Paste the output (this is the mDNS service name from the plan).

Result: (appears yes/no, time, Bluetooth needed yes/no, transfer ok yes/no, avahi output)

## S3. Can the Jolla phone advertise Bluetooth LE? (needs a Bluetooth 5 phone to be meaningful)

Why: Quick Share needs the phone to be discoverable by Android. Original Jolla phone (Bluetooth 4.0) is unlikely to work; a Jolla C2 or newer is the real test.

1. Over ssh on the Jolla phone: `bluetoothctl show` and `busctl tree org.bluez`. Paste the output.
2. Check for the advertising interface: `busctl introspect org.bluez /org/bluez/hci0 | grep -i advertis`. Paste the output. If `LEAdvertisingManager1` is missing, that is the result.
3. If present: with `bluetoothctl`, run `menu advertise`, then `uuids 0xFE2C`, `name MediaShareTest`, `back`, `advertise on`. On the Nothing Phone, install a BLE scanner app (nRF Connect) and look for "MediaShareTest". Note yes/no.
4. Note how many advertisements the adapter supports: `bluetoothctl show | grep -i -A3 advertising` (look for SupportedInstances and ActiveInstances).

Result: (interface present yes/no, scanner saw it yes/no, pasted output)

## What to send back

For each spike: the Result block, the device models and OS versions, and anything surprising (screen-off behaviour, prompts, error messages).
