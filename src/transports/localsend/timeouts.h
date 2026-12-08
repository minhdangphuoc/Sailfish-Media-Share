#pragma once

#include <QList>

namespace MediaShare {
namespace LocalSend {

// Every client-side and discovery timer of the LocalSend transport, so tests can shrink them.
struct Timeouts {
    int reannounceMs = 15000;       // periodic multicast announce and peer sweep
    int peerExpiryMs = 60000;       // a peer silent for this long is dropped
    int scanDelayMs = 2000;         // delay of the subnet scan after start, network change or refresh
    int scanConnectMs = 4000;       // TCP pre-check per address; Wi-Fi power save made a phone take 3.1 s
    int probeMs = 1500;             // timeout of a manual add-by-IP register
    int registerMs = 3000;          // timeout of the register call answering an announce
    int prepareMs = 300000;         // prepare-upload; the receiver waits for its user
    int uploadStallMs = 30000;      // an upload with no progress for this long fails
    int cancelMs = 3000;            // best-effort /cancel call
    int interfaceWatchMs = 3000;    // poll for interface/address changes; 0 disables
    QList<int> announceBurstMs { 0, 100, 500 };   // delays of the announcements in one burst
    int scanParallel = 24;
};

} // namespace LocalSend
} // namespace MediaShare
