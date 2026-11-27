// icsdump: capture 802.11 frames from the MediaTek gen4m firmware "ICS" sniffer
// (/dev/fw_log_ics) and write them to a pcap (radiotap, LINKTYPE 127).
//
// Usage (root, on the phone):
//   icsdump [-i wlan0] [-t seconds] [-w out.pcap] [-W raw.bin] [-T] [-b] [-q]
//           [-c "SNIFFER=2-1-0-0-1-0-0-0-0-0"]
//   icsdump -R raw.bin [-w out.pcap] [-T] [-b] [-q]     (offline decode, any host)
//
//   -T  also write TX records (the phone's own transmissions, 60-byte snapshot)
//   -b  keep frames the firmware flagged as FCS error (radiotap "bad FCS" flag)
//   -W  also save the raw /dev/fw_log_ics byte stream
//
// Record layout: see addons/airdrop/kernel/RX-sniffer.md.
// RX frames are snapshots: only the first 64 bytes of each MPDU are delivered;
// the pcap records caplen=min(64, len-4) and orig_len=len-4 (FCS removed).
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define ICS_MAGIC        0x44D9C99Au
#define ICS_HDR_LEN      16
#define MSG_HOST_RX      0xa001
#define MSG_HOST_STATUS  0xa002
#define MSG_EARLY_STATUS 0xa003
#define MSG_ICS          12      /* RX_PKT_TYPE_ICS */
#define ICS_ON_OFF       0x4004fc00u /* _IOW(0xfc, 0, int) */
#define ICS_SET_LEVEL    0x4004fc01u /* _IOW(0xfc, 1, int) */
#define SIOCDEV_PRIV1    (0x89f0 + 1)

struct priv_driver_cmd_s { char buf[512]; int used_len; int total_len; };

static volatile sig_atomic_t stop;
static void on_sig(int s) { (void)s; stop = 1; }

static uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* Firmware sub-block sizes, keyed by byte 3 of the block header. */
static int block_len(uint8_t type)
{
	switch (type) {
	case 0x08: return 40;   /* TMAC: TX status */
	case 0x10: return 120;  /* TMAC: TX descriptor + 60-byte frame snapshot */
	case 0x20: return 80;   /* RMAC: RX vector (RSSI) */
	case 0x28: return 96;   /* RMAC: RX descriptor + 64-byte frame snapshot */
	case 0x38: return 120;  /* RMAC: extra RX vector */
	default:   return 0;
	}
}

static FILE *pcap;
static int opt_tx, opt_bad, opt_quiet, offline;
static long n_rec, n_rx, n_tx, n_badfcs, n_empty, n_unknown, n_resync, n_host;
static uint32_t host_counts[6], early_counts[7];

static void pcap_open(const char *path)
{
	pcap = fopen(path, "wb");
	if (!pcap) { perror(path); exit(1); }
	uint32_t gh[6] = { 0xa1b2c3d4, 0x00040002, 0, 0, 65535, 127 };
	fwrite(gh, 4, 6, pcap);
}

/* radiotap: TSFT (u64 firmware usec), flags (u8), dBm antsignal (s8) */
/* Offline (-R) pcap time: a fixed base + firmware microsecond delta. TX blocks
 * and a few RX blocks carry a different firmware timebase; deltas over 10 s
 * count as 0. Live captures use the wall clock of the read() instead. */
static struct timeval fw_time(const struct timeval *now, uint32_t fwts)
{
	static int init;
	static uint32_t last;
	static int64_t ext, base_us;
	if (!init) {
		init = 1;
		last = fwts;
		base_us = (int64_t)now->tv_sec * 1000000 + now->tv_usec;
	}
	int32_t d = (int32_t)(fwts - last);   /* wrap-safe */
	if (d > -10000000 && d < 10000000)
		ext += d;
	last = fwts;
	int64_t t = base_us + ext;
	struct timeval tv = { (time_t)(t / 1000000), (suseconds_t)(t % 1000000) };
	return tv;
}

static void pcap_write(const struct timeval *now, uint32_t fwts, int rssi, int badfcs,
		       const uint8_t *frame, uint32_t caplen, uint32_t origlen)
{
	uint8_t rt[18] = { 0 };
	uint32_t present = (1u << 0) | (1u << 1) | (rssi > -128 ? 1u << 5 : 0);
	uint16_t rtlen = rssi > -128 ? 18 : 17;
	rt[2] = rtlen & 0xff;
	memcpy(rt + 4, &present, 4);
	uint64_t tsf = fwts;
	memcpy(rt + 8, &tsf, 8);
	rt[16] = badfcs ? 0x40 : 0x00;   /* no FCS in data; 0x40 = bad FCS */
	rt[17] = (uint8_t)(int8_t)rssi;
	struct timeval tv = offline ? fw_time(now, fwts) : *now;
	uint32_t rh[4] = { (uint32_t)tv.tv_sec, (uint32_t)tv.tv_usec,
			   caplen + rtlen, origlen + rtlen };
	fwrite(rh, 4, 4, pcap);
	fwrite(rt, 1, rtlen, pcap);
	fwrite(frame, 1, caplen, pcap);
}

static void summary(const char *dir, uint32_t fwts, int rssi, const uint8_t *f,
		    uint32_t caplen, uint32_t origlen, int badfcs)
{
	static const char *tn[] = { "mgmt", "ctrl", "data", "ext" };
	char a[3][18] = { "-", "-", "-" };
	int type = (f[0] >> 2) & 3, sub = f[0] >> 4;
	for (int i = 0; i < 3; i++) {
		uint32_t off = 4 + 6 * i;
		if (off + 6 <= caplen && !(type == 1 && i == 2))
			snprintf(a[i], 18, "%02x:%02x:%02x:%02x:%02x:%02x", f[off], f[off + 1],
				 f[off + 2], f[off + 3], f[off + 4], f[off + 5]);
	}
	printf("%s ts=%010u %s/%-2d fc=%02x%02x a1=%s a2=%s a3=%s len=%u cap=%u rssi=%d%s\n",
	       dir, fwts, tn[type], sub, f[0], f[1], a[0], a[1], a[2], origlen, caplen,
	       rssi, badfcs ? " BADFCS" : "");
}

/* Decode one ICS_AGG record payload (msg id 12). */
static void decode_ics(const uint8_t *p, uint32_t len, const struct timeval *tv)
{
	if (len < 8 || le16(p) != len) { n_unknown++; return; }
	int rssi = -128;
	for (uint32_t q = 8; q + 4 <= len;) {
		const uint8_t *b = p + q;
		int bl = block_len(b[3]);
		if (!bl || q + bl > len) { n_unknown++; return; }
		q += bl;
		uint32_t fwts = le32(b + 4);
		if (b[3] == 0x20) {
			rssi = (int8_t)b[36];
		} else if (b[3] == 0x28 || (b[3] == 0x10 && opt_tx)) {
			int rx = b[3] == 0x28;
			uint32_t flen = rx ? le16(b + 13) : le16(b + 16); /* incl. FCS */
			int bad = rx && (b[21] & 0x20);
			const uint8_t *f = b + (rx ? 32 : 24);
			uint32_t snap = rx ? 64 : 60;
			if (flen < 14) { n_empty++; continue; }
			if (bad) { n_badfcs++; if (!opt_bad) continue; }
			uint32_t orig = flen - 4;
			uint32_t cap = orig < snap ? orig : snap;
			if (rx) n_rx++; else n_tx++;
			if (pcap)
				pcap_write(tv, fwts, rx ? rssi : -128, bad, f, cap, orig);
			if (!opt_quiet)
				summary(rx ? "RX" : "TX", fwts, rx ? rssi : 0, f, cap, orig, bad);
		}
	}
}

/* Consume complete records from buf; returns bytes consumed. */
static size_t parse_stream(uint8_t *buf, size_t n)
{
	size_t o = 0;
	struct timeval tv;
	gettimeofday(&tv, NULL);
	while (n - o >= ICS_HDR_LEN) {
		if (le32(buf + o) != ICS_MAGIC) { o++; n_resync++; continue; }
		uint32_t plen = le16(buf + o + 14);
		if (n - o < ICS_HDR_LEN + plen)
			break;                          /* partial record: wait for more */
		n_rec++;
		uint16_t id = le16(buf + o + 12);
		const uint8_t *payload = buf + o + ICS_HDR_LEN;
		if (id == MSG_ICS)
			decode_ics(payload, plen, &tv);
		else if (id == MSG_HOST_RX && plen >= 28 && plen <= 2052 &&
			payload[0] == 1 && payload[1] == 0 && payload[3] == 0) {
			n_host++;
			if (pcap) pcap_write(&tv, 0, (int8_t)payload[2], 0,
				payload + 4, plen - 4, plen - 4);
			if (!opt_quiet) summary("HOST", 0, (int8_t)payload[2],
				payload + 4, plen - 4, plen - 4, 0);
		} else if (id == MSG_HOST_STATUS && plen == sizeof host_counts) {
			for (int i = 0; i < 6; i++) host_counts[i] = le32(payload + 4 * i);
		} else if (id == MSG_EARLY_STATUS && plen == sizeof early_counts) {
			for (int i = 0; i < 7; i++) early_counts[i] = le32(payload + 4 * i);
		}
		o += ICS_HDR_LEN + plen;
	}
	return o;
}

static int priv_cmd(const char *ifn, const char *cmd)
{
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0) return -1;
	struct priv_driver_cmd_s pc;
	memset(&pc, 0, sizeof pc);
	snprintf(pc.buf, sizeof pc.buf, "%s", cmd);
	pc.total_len = sizeof pc.buf;
	struct ifreq ifr;
	memset(&ifr, 0, sizeof ifr);
	snprintf(ifr.ifr_name, IFNAMSIZ, "%s", ifn);
	ifr.ifr_data = (void *)&pc;
	/* The OID is asynchronous: the reply text says "Error executing command"
	 * even though the firmware applies it. */
	int r = ioctl(s, SIOCDEV_PRIV1, &ifr);
	close(s);
	return r;
}

int main(int argc, char **argv)
{
	const char *ifn = "wlan0", *out = NULL, *rawout = NULL, *rawin = NULL;
	const char *cmd = "SNIFFER=2-1-0-0-1-0-0-0-0-0";
	int secs = 10, c;
	while ((c = getopt(argc, argv, "i:t:w:W:R:c:Tbq")) != -1) {
		switch (c) {
		case 'i': ifn = optarg; break;
		case 't': secs = atoi(optarg); break;
		case 'w': out = optarg; break;
		case 'W': rawout = optarg; break;
		case 'R': rawin = optarg; break;
		case 'c': cmd = optarg; break;
		case 'T': opt_tx = 1; break;
		case 'b': opt_bad = 1; break;
		case 'q': opt_quiet = 1; break;
		default:
			fprintf(stderr, "usage: %s [-i if] [-t secs] [-w out.pcap] [-W raw] [-R raw] "
				"[-c SNIFFER=...] [-T] [-b] [-q]\n", argv[0]);
			return 2;
		}
	}
	if (out) pcap_open(out);

	static uint8_t buf[256 * 1024];
	size_t have = 0;

	if (rawin) {
		offline = 1;
		FILE *f = fopen(rawin, "rb");
		if (!f) { perror(rawin); return 1; }
		size_t k;
		while ((k = fread(buf + have, 1, sizeof buf - have, f)) > 0) {
			have += k;
			size_t used = parse_stream(buf, have);
			memmove(buf, buf + used, have - used);
			have -= used;
		}
		fclose(f);
		goto done;
	}

	signal(SIGINT, on_sig);
	signal(SIGTERM, on_sig);
	FILE *raw = rawout ? fopen(rawout, "wb") : NULL;

	if (priv_cmd(ifn, cmd) < 0)
		fprintf(stderr, "SNIFFER command failed: %s\n", strerror(errno));
	int fd = open("/dev/fw_log_ics", O_RDONLY | O_NONBLOCK);
	if (fd < 0) { perror("/dev/fw_log_ics"); return 1; }
	/* ints are passed by value as the ioctl argument */
	if (ioctl(fd, ICS_SET_LEVEL, 1) < 0) perror("ICS_SET_LEVEL");
	/* ON_OFF(1) also makes the driver send SNIFFER 2-1-0-0-2-<band> for every band */
	if (ioctl(fd, ICS_ON_OFF, 1) < 0) perror("ICS_ON_OFF");

	struct pollfd p = { .fd = fd, .events = POLLIN };
	time_t end = time(NULL) + secs;
	while (!stop && time(NULL) < end) {
		if (poll(&p, 1, 250) <= 0)
			continue;
		ssize_t k = read(fd, buf + have, sizeof buf - have);
		if (k <= 0)
			continue;
		if (raw) fwrite(buf + have, 1, k, raw);
		have += k;
		size_t used = parse_stream(buf, have);
		memmove(buf, buf + used, have - used);
		have -= used;
		if (have == sizeof buf) have = 0;   /* cannot happen with sane records */
		if (pcap) fflush(pcap);
	}

	ioctl(fd, ICS_ON_OFF, 0);
	close(fd);
	char off[sizeof(((struct priv_driver_cmd_s *)0)->buf)];
	snprintf(off, sizeof off, "%s", cmd);
	char *a = strchr(off, '-');            /* SNIFFER=2-<action>-... -> action 0 */
	if (a && a[1]) a[1] = '0';
	priv_cmd(ifn, off);
	if (raw) fclose(raw);
done:
	if (pcap) fclose(pcap);
	fprintf(stderr, "records=%ld rx=%ld tx=%ld badfcs=%ld empty=%ld unknown=%ld resync_bytes=%ld\n",
		n_rec, n_rx, n_tx, n_badfcs, n_empty, n_unknown, n_resync);
	fprintf(stderr, "host_frames=%ld ingress_mgmt=%u ingress_data=%u raw_data=%u awdl=%u exported=%u dropped=%u\n",
		n_host, host_counts[0], host_counts[1], host_counts[2], host_counts[3], host_counts[4], host_counts[5]);
	fprintf(stderr, "early_mgmt=%u null=%u length=%u icv=%u vendor127=%u apple_awdl=%u awdl_bssid=%u\n",
		early_counts[0], early_counts[1], early_counts[2], early_counts[3],
		early_counts[4], early_counts[5], early_counts[6]);
	return 0;
}
