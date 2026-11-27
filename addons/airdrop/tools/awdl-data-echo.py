#!/usr/bin/env python3
"""Finite, token-bound UDP responder. Echoes each numbered request only once."""
import argparse
import errno
import ipaddress
import json
import signal
import socket
import struct
import time

# Linux SO_TIMESTAMPING_NEW; fixed 64-bit timespecs, independent of Python ABI.
TX_TIMESTAMPING = 65
TX_FLAGS = (1 << 1) | (1 << 4) | (1 << 7) | (1 << 11)


def drain_tx(sock, sent, seen, emit):
    """Software TX timestamps show driver handoff, not radio delivery or ACK."""
    previous_timeout = sock.gettimeout()
    sock.setblocking(False)
    try:
        for _ in range(64):
            try:
                _, ancillary, flags, _ = sock.recvmsg(1, 512, socket.MSG_ERRQUEUE | socket.MSG_DONTWAIT)
            except BlockingIOError:
                break
            if flags & socket.MSG_CTRUNC:
                raise ValueError('Truncated TX timestamp metadata')
            stamps = [data for level, kind, data in ancillary
                      if level == socket.SOL_SOCKET and kind == TX_TIMESTAMPING]
            errors = [data for level, kind, data in ancillary
                      if level == socket.SOL_IP and kind == 11]  # IP_RECVERR
            if len(stamps) != 1 or len(stamps[0]) != 48 or len(errors) != 1 or len(errors[0]) < 16:
                raise ValueError('Missing/ambiguous TX timestamp metadata')
            sec, ns, *other = struct.unpack('=6q', stamps[0])
            error, origin, kind, code, pad, info, ident = struct.unpack('=IBBBBII', errors[0][:16])
            if (error != errno.ENOMSG or origin != 4 or kind or code or pad or info
                    or not 0 <= ns < 1000000000 or sec <= 0 or any(other)
                    or ident >= len(sent) or ident in seen):
                raise ValueError('Invalid/duplicate TX timestamp or socket error')
            seen.add(ident)
            seq, before = sent[ident]
            emit(json.dumps(dict(event='tx_software', seq=seq, tx_id=ident,
                                 realtime_ns=sec * 1000000000 + ns,
                                 sendto_realtime_ns=before)), flush=True)
    finally:
        sock.settimeout(previous_timeout)


PACKET_SIZE = 512


def packet(token, seq):
    return b'AWDLUDP1'+token.encode()+struct.pack('!I', seq)+bytes((seq+i)%251 for i in range(28,PACKET_SIZE))


def serve(sock, token, seconds, emit=print, tx_software=False):
    deadline=time.monotonic()+seconds
    seen=set()
    peer=None
    stats=dict(received=0, valid=0, echoed=0, duplicate_requests=0, invalid=0, foreign=0)
    tx_sent, tx_seen = [], set()
    if tx_software:
        # Refuse unsupported timestamping before accepting any request.
        sock.setsockopt(socket.SOL_SOCKET, TX_TIMESTAMPING, TX_FLAGS)
    sock.settimeout(0.1)
    emit(json.dumps(dict(event='ready',address=sock.getsockname(),seconds=seconds)), flush=True)
    try:
        while time.monotonic()<deadline and stats['received']<10000:
            try:
                data, source=sock.recvfrom(PACKET_SIZE+1)
            except socket.timeout:
                if tx_software:
                    drain_tx(sock, tx_sent, tx_seen, emit)
                continue
            stats['received']+=1
            if peer is not None and source!=peer:
                stats['foreign']+=1
                continue
            seq=struct.unpack('!I',data[24:28])[0] if len(data)==PACKET_SIZE else 600
            if seq>=600 or data!=packet(token,seq):
                stats['invalid']+=1
                continue
            if peer is None:
                peer=source
            stats['valid']+=1
            duplicate=seq in seen
            before = None
            if duplicate:
                stats['duplicate_requests']+=1
            else:
                seen.add(seq)
                before = time.time_ns()
                sock.sendto(data,source)
                stats['echoed']+=1
                if tx_software:
                    tx_sent.append((seq, before))
                    drain_tx(sock, tx_sent, tx_seen, emit)
            emit(json.dumps(dict(event='request',seq=seq,duplicate=duplicate,
                                 monotonic_ns=time.monotonic_ns(),
                                 echo_send_realtime_ns=before)),flush=True)
    finally:
        if tx_software:
            drain_tx(sock, tx_sent, tx_seen, emit)
            stats.update(tx_timestamped=len(tx_seen), tx_timestamp_missing=len(tx_sent)-len(tx_seen))
        emit(json.dumps(dict(event='summary',**stats)),flush=True)
    return stats


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--bind',required=True)
    p.add_argument('--port',type=int,default=41494)
    p.add_argument('--token',required=True)
    p.add_argument('--seconds',type=int,default=75)
    p.add_argument('--size',type=int,default=512,help='UDP payload size, 512-1472')
    p.add_argument('--tx-software', action='store_true', help='Require Linux software TX timestamps; no capture privileges')
    args=p.parse_args()
    if not 512<=args.size<=1472:
        p.error('Invalid packet size')
    global PACKET_SIZE
    PACKET_SIZE=args.size
    addr=ipaddress.IPv4Address(args.bind)
    if addr not in ipaddress.IPv4Network('192.168.31.0/24') and addr!=ipaddress.IPv4Address('127.0.0.1'):
        p.error('Bind only the router LAN address or loopback')
    if not 1024<=args.port<=65535 or not 1<=args.seconds<=180 or len(args.token)!=16 or any(c not in '0123456789abcdef' for c in args.token):
        p.error('Invalid bounded port/token/duration')
    def stop(*_):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM,stop)
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        sock.bind((str(addr),args.port))
        try:
            serve(sock,args.token,args.seconds,tx_software=args.tx_software)
        except KeyboardInterrupt:
            pass


if __name__=='__main__':
    main()
