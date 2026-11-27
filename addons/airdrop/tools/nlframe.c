// nlframe: minimal nl80211 management-frame TX / RX helper (no libnl).
//   nlframe tx <ifname> <frame-hex> [freq-MHz] [noack]
//       NL80211_CMD_FRAME: send an 802.11 mgmt frame (header included).
//   nlframe rx <ifname> <seconds> [match-hex]
//       NL80211_CMD_REGISTER_FRAME for action frames (type 0x00d0) whose body
//       starts with match-hex (default: none = all), then print every frame
//       delivered to this socket for <seconds>. Registration ends on exit.
#include <errno.h>
#include <linux/genetlink.h>
#include <linux/netlink.h>
#include <linux/nl80211.h>
#include <net/if.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static char buf[65536];
static unsigned seq;

#define NLA_OK2(a, l) ((l) >= NLA_HDRLEN && (a)->nla_len >= NLA_HDRLEN && (a)->nla_len <= (l))
#define NLA_NEXT2(a, l) ((l) -= NLA_ALIGN((a)->nla_len), (struct nlattr *)((char *)(a) + NLA_ALIGN((a)->nla_len)))
#define NLA_LEN(a) ((int)(a)->nla_len - NLA_HDRLEN)
#define NLA_DATA(a) ((char *)(a) + NLA_HDRLEN)

static void put(struct nlmsghdr *h, int type, const void *d, int len)
{
	struct nlattr *a = (struct nlattr *)((char *)h + NLMSG_ALIGN(h->nlmsg_len));
	a->nla_type = type;
	a->nla_len = NLA_HDRLEN + len;
	if (len) memcpy((char *)a + NLA_HDRLEN, d, len);
	h->nlmsg_len = NLMSG_ALIGN(h->nlmsg_len) + NLA_ALIGN(a->nla_len);
}

static int unhex(const char *s, unsigned char *out, int max)
{
	size_t len = strlen(s);
	if (len % 2 || len / 2 > (size_t)max) return -1;
	for (size_t i = 0; i < len; i++) {
		char c = s[i];
		int v = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 :
			(c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
		if (v < 0) return -1;
		if (i % 2) out[i / 2] |= v; else out[i / 2] = v << 4;
	}
	return len / 2;
}

static int famid;

static void on_msg(const struct nlmsghdr *r)
{
	if (r->nlmsg_type != famid || r->nlmsg_len < NLMSG_LENGTH(GENL_HDRLEN)) return;
	int cmd = ((struct genlmsghdr *)NLMSG_DATA(r))->cmd;
	struct nlattr *a = (struct nlattr *)((char *)NLMSG_DATA(r) + GENL_HDRLEN);
	int l = r->nlmsg_len - NLMSG_LENGTH(GENL_HDRLEN);
	unsigned freq = 0, cookie_lo = 0; int sig = 0, ack = -1;
	const unsigned char *f = NULL; int flen = 0;
	for (; NLA_OK2(a, l); a = NLA_NEXT2(a, l)) {
		switch (a->nla_type & NLA_TYPE_MASK) {
		case NL80211_ATTR_WIPHY_FREQ: memcpy(&freq, NLA_DATA(a), 4); break;
		case NL80211_ATTR_RX_SIGNAL_DBM: memcpy(&sig, NLA_DATA(a), 4); break;
		case NL80211_ATTR_FRAME: f = (unsigned char *)NLA_DATA(a); flen = NLA_LEN(a); break;
		case NL80211_ATTR_COOKIE: memcpy(&cookie_lo, NLA_DATA(a), 4); break;
		case NL80211_ATTR_ACK: ack = 1; break;
		}
	}
	struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
	printf("%ld.%03ld cmd=%d freq=%u sig=%d len=%d", (long)ts.tv_sec, ts.tv_nsec / 1000000, cmd, freq, sig, flen);
	if (cmd == NL80211_CMD_FRAME_TX_STATUS) printf(" cookie=%x ack=%d", cookie_lo, ack);
	printf("\n");
	if (f) {
		for (int i = 0; i < flen; i++) printf("%02x%s", f[i], (i % 32 == 31) ? "\n" : "");
		printf("\n");
	}
	fflush(stdout);
}

// send h and wait for its ack; other messages go to on_msg
static int xfer(int fd, struct nlmsghdr *h, int (*cb)(const struct nlmsghdr *))
{
	h->nlmsg_seq = ++seq;
	if (send(fd, h, h->nlmsg_len, 0) < 0) { perror("send"); return -1; }
	for (;;) {
		int n = recv(fd, buf, sizeof buf, 0);
		if (n < 0) { perror("recv"); return -1; }
		for (struct nlmsghdr *r = (struct nlmsghdr *)buf; NLMSG_OK(r, n); r = NLMSG_NEXT(r, n)) {
			if (r->nlmsg_type == NLMSG_ERROR && r->nlmsg_seq == seq) {
				int err = ((struct nlmsgerr *)NLMSG_DATA(r))->error;
				printf("ack: %d (%s)\n", err, err ? strerror(-err) : "ok");
				return err;
			}
			if (cb && r->nlmsg_seq == seq) cb(r); else on_msg(r);
		}
	}
}

static int fam_cb(const struct nlmsghdr *r)
{
	struct nlattr *a = (struct nlattr *)((char *)NLMSG_DATA(r) + GENL_HDRLEN);
	int l = r->nlmsg_len - NLMSG_LENGTH(GENL_HDRLEN);
	for (; NLA_OK2(a, l); a = NLA_NEXT2(a, l))
		if ((a->nla_type & NLA_TYPE_MASK) == CTRL_ATTR_FAMILY_ID) {
			unsigned short id; memcpy(&id, NLA_DATA(a), 2); famid = id;
		}
	return 0;
}

static int tx_cb(const struct nlmsghdr *r) { on_msg(r); return 0; }

static struct nlmsghdr *msg(char *req, int type, int cmd)
{
	struct nlmsghdr *h = (struct nlmsghdr *)req;
	memset(req, 0, 4096);
	h->nlmsg_len = NLMSG_LENGTH(GENL_HDRLEN);
	h->nlmsg_type = type;
	h->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
	((struct genlmsghdr *)NLMSG_DATA(h))->cmd = cmd;
	((struct genlmsghdr *)NLMSG_DATA(h))->version = 1;
	return h;
}

int main(int argc, char **argv)
{
	static char req[4096];
	static unsigned char data[2048];
	if (argc < 4) { fprintf(stderr, "usage: nlframe tx if hex [freq] [noack] | rx if secs [match]\n"); return 2; }
	unsigned ifidx = if_nametoindex(argv[2]);
	if (!ifidx) { perror("if_nametoindex"); return 1; }
	int fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC);
	struct timeval tv = { .tv_sec = 3 };
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	struct nlmsghdr *h = msg(req, GENL_ID_CTRL, CTRL_CMD_GETFAMILY);
	put(h, CTRL_ATTR_FAMILY_NAME, "nl80211", 8);
	if (xfer(fd, h, fam_cb) || !famid) { fprintf(stderr, "no nl80211\n"); return 1; }

	if (!strcmp(argv[1], "tx")) {
		int n = unhex(argv[3], data, sizeof data);
		if (n < 24) { fprintf(stderr, "bad frame hex\n"); return 2; }
		h = msg(req, famid, NL80211_CMD_FRAME);
		put(h, NL80211_ATTR_IFINDEX, &ifidx, 4);
		put(h, NL80211_ATTR_FRAME, data, n);
		if (argc > 4 && atoi(argv[4]) > 0) { unsigned fr = atoi(argv[4]); put(h, NL80211_ATTR_WIPHY_FREQ, &fr, 4); }
		if (argc > 5 && !strcmp(argv[5], "noack")) put(h, NL80211_ATTR_DONT_WAIT_FOR_ACK, NULL, 0);
		int r = xfer(fd, h, tx_cb);
		/* wait briefly for the TX status event on this socket */
		struct pollfd p = { .fd = fd, .events = POLLIN };
		while (r == 0 && poll(&p, 1, 1500) > 0) {
			int k = recv(fd, buf, sizeof buf, 0);
			if (k <= 0) break;
			for (struct nlmsghdr *m = (struct nlmsghdr *)buf; NLMSG_OK(m, k); m = NLMSG_NEXT(m, k)) on_msg(m);
		}
		return r ? 1 : 0;
	}
	if (!strcmp(argv[1], "rx")) {
		int secs = atoi(argv[3]);
		unsigned short ftype = 0x00d0;
		int mlen = argc > 4 ? unhex(argv[4], data, sizeof data) : 0;
		if (mlen < 0) { fprintf(stderr, "bad match hex\n"); return 2; }
		h = msg(req, famid, NL80211_CMD_REGISTER_FRAME);
		put(h, NL80211_ATTR_IFINDEX, &ifidx, 4);
		put(h, NL80211_ATTR_FRAME_TYPE, &ftype, 2);
		put(h, NL80211_ATTR_FRAME_MATCH, data, mlen);
		if (xfer(fd, h, NULL)) return 1;
		time_t end = time(NULL) + secs;
		struct pollfd p = { .fd = fd, .events = POLLIN };
		long cnt = 0;
		while (time(NULL) < end) {
			if (poll(&p, 1, 500) <= 0) continue;
			int k = recv(fd, buf, sizeof buf, MSG_DONTWAIT);
			if (k <= 0) continue;
			for (struct nlmsghdr *m = (struct nlmsghdr *)buf; NLMSG_OK(m, k); m = NLMSG_NEXT(m, k)) { on_msg(m); cnt++; }
		}
		fprintf(stderr, "frames=%ld\n", cnt);
		return 0;
	}
	return 2;
}
