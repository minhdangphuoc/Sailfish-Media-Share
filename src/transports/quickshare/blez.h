#pragma once

// BlueZ (D-Bus) implementations of the BLE interfaces in medium.h. When Qt5DBus is not
// available at build time, or BlueZ has no LEAdvertisingManager1, the factories return the
// no-op versions with a reason. NOT verified against a real Android phone.

#include "medium.h"

namespace MediaShare {
namespace QuickShare {

// Service UUID 0xFE2C in 128 bit form and the service data prefix seen in NearDrop's notes.
QString quickShareBleUuid();
// fc 12 8e 01 42, nine zero bytes, then 10 random bytes (24 bytes, fits one advertisement).
QByteArray quickShareWakeServiceData();

BleAdvertiser *createBleAdvertiser(QObject *parent);
BleScanner *createBleScanner(QObject *parent);

// Object path of the first BlueZ adapter (org.bluez.Adapter1), empty with *reason set when none.
QString findBluetoothAdapter(QString *reason);
// Bluetooth classic address of that adapter (AA:BB:CC:DD:EE:FF), empty when unknown.
QString bluetoothAdapterAddress();

// Object path of the first adapter that has org.bluez.LEAdvertisingManager1, found through
// the org.bluez ObjectManager (not hardcoded: it is hci1 on the tested phone). Empty with
// *reason set when there is none.
QString findLeAdvertisingAdapter(QString *reason);

} // namespace QuickShare
} // namespace MediaShare
