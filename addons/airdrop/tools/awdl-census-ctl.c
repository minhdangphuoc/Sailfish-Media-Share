/* Start/stop the receive-census control epoch (driver patch 0028, op6 modes 3/4).
 *
 * The epoch runs the census counters and numbered-packet probe with NO monitor
 * and NO RF role, so it is the monitor-off control for the receive-loss
 * comparison. It is bounded (1..60 s lease) and ends by itself; an RF-role
 * start supersedes it. This tool never changes any radio setting.
 *
 *   awdl-census-ctl [--dry-run] start LEASE_S    (1..60)
 *   awdl-census-ctl [--dry-run] stop
 *
 * --dry-run prints the vendor payload and contacts nothing (used by host tests).
 * No libnl; same raw nl80211 approach as nlframe.c.
 */
#include <errno.h>
#include <linux/genetlink.h>
#include <linux/netlink.h>
#include <linux/nl80211.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define OUI_MTK 0x000CE7u
#define MTK_SUBCMD_AWDL_CTRL 94u
#define AWDL_CTRL_OP_RF 6
#define RF_MODE_CENSUS_START 3
#define RF_MODE_CENSUS_STOP 4

#define NLA_OK2(a, l) ((l) >= NLA_HDRLEN && (a)->nla_len >= NLA_HDRLEN && (a)->nla_len <= (l))

static char buf[8192];

/* Vendor payload: [op 6][mode][lease][rx 0][reserved 0]. Returns 0 or -1. */
static int build(const char *what, const char *lease_text, unsigned char out[5])
{
	char *end;
	long lease = 0;

	memset(out, 0, 5);
	out[0] = AWDL_CTRL_OP_RF;
	if (!strcmp(what, "start")) {
		if (!lease_text || !*lease_text)
			return -1;
		errno = 0;
		lease = strtol(lease_text, &end, 10);
		if (errno || *end || lease < 1 || lease > 60)
			return -1;
		out[1] = RF_MODE_CENSUS_START;
		out[2] = (unsigned char)lease;
		return 0;
	}
	if (!strcmp(what, "stop") && !lease_text) {
		out[1] = RF_MODE_CENSUS_STOP;
		return 0;
	}
	return -1;
}

static void put(struct nlmsghdr *h, int type, const void *d, int len)
{
	struct nlattr *a = (struct nlattr *)((char *)h + NLMSG_ALIGN(h->nlmsg_len));

	a->nla_type = type;
	a->nla_len = NLA_HDRLEN + len;
	if (len)
		memcpy((char *)a + NLA_HDRLEN, d, len);
	h->nlmsg_len = NLMSG_ALIGN(h->nlmsg_len) + NLA_ALIGN(a->nla_len);
}

static int exchange(int fd, struct nlmsghdr *h, int *family)
{
	static unsigned seq;
	int n;

	h->nlmsg_seq = ++seq;
	if (send(fd, h, h->nlmsg_len, 0) < 0) {
		perror("send");
		return -1;
	}
	for (;;) {
		n = recv(fd, buf, sizeof(buf), 0);
		if (n < 0) {
			perror("recv");
			return -1;
		}
		for (struct nlmsghdr *r = (struct nlmsghdr *)buf; NLMSG_OK(r, n);
		     r = NLMSG_NEXT(r, n)) {
			if (r->nlmsg_seq != seq)
				continue;
			if (r->nlmsg_type == NLMSG_ERROR)
				return ((struct nlmsgerr *)NLMSG_DATA(r))->error;
			if (family && r->nlmsg_len >= NLMSG_LENGTH(GENL_HDRLEN)) {
				struct nlattr *a = (struct nlattr *)((char *)NLMSG_DATA(r) + GENL_HDRLEN);
				int l = r->nlmsg_len - NLMSG_LENGTH(GENL_HDRLEN);

				for (; NLA_OK2(a, l); l -= NLA_ALIGN(a->nla_len),
				     a = (struct nlattr *)((char *)a + NLA_ALIGN(a->nla_len)))
					if ((a->nla_type & NLA_TYPE_MASK) == CTRL_ATTR_FAMILY_ID) {
						unsigned short id;

						memcpy(&id, (char *)a + NLA_HDRLEN, 2);
						*family = id;
					}
			}
		}
	}
}

int main(int argc, char **argv)
{
	static char req[4096];
	unsigned char payload[5];
	int dry = 0, arg = 1, family = 0, fd, err;
	unsigned ifindex, vendor = OUI_MTK, subcmd = MTK_SUBCMD_AWDL_CTRL;
	struct nlmsghdr *h;
	struct timeval tv = {.tv_sec = 3};

	if (arg < argc && !strcmp(argv[arg], "--dry-run")) {
		dry = 1;
		arg++;
	}
	if (arg >= argc || build(argv[arg], arg + 1 < argc ? argv[arg + 1] : NULL, payload) ||
	    arg + 1 + (!strcmp(argv[arg], "start")) < argc) {
		fprintf(stderr, "usage: awdl-census-ctl [--dry-run] start LEASE_S(1-60) | stop\n");
		return 2;
	}
	if (dry) {
		printf("%02x %02x %02x %02x %02x\n", payload[0], payload[1], payload[2],
		       payload[3], payload[4]);
		return 0;
	}
	ifindex = if_nametoindex("wlan0");
	if (!ifindex) {
		perror("if_nametoindex wlan0");
		return 1;
	}
	fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC);
	if (fd < 0) {
		perror("socket");
		return 1;
	}
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	memset(req, 0, sizeof(req));
	h = (struct nlmsghdr *)req;
	h->nlmsg_len = NLMSG_LENGTH(GENL_HDRLEN);
	h->nlmsg_type = GENL_ID_CTRL;
	h->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
	((struct genlmsghdr *)NLMSG_DATA(h))->cmd = CTRL_CMD_GETFAMILY;
	((struct genlmsghdr *)NLMSG_DATA(h))->version = 1;
	put(h, CTRL_ATTR_FAMILY_NAME, "nl80211", 8);
	err = exchange(fd, h, &family);
	if (err || !family) {
		fprintf(stderr, "nl80211 family not found\n");
		return 1;
	}
	memset(req, 0, sizeof(req));
	h = (struct nlmsghdr *)req;
	h->nlmsg_len = NLMSG_LENGTH(GENL_HDRLEN);
	h->nlmsg_type = family;
	h->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
	((struct genlmsghdr *)NLMSG_DATA(h))->cmd = NL80211_CMD_VENDOR;
	((struct genlmsghdr *)NLMSG_DATA(h))->version = 1;
	put(h, NL80211_ATTR_IFINDEX, &ifindex, 4);
	put(h, NL80211_ATTR_VENDOR_ID, &vendor, 4);
	put(h, NL80211_ATTR_VENDOR_SUBCMD, &subcmd, 4);
	put(h, NL80211_ATTR_VENDOR_DATA, payload, sizeof(payload));
	err = exchange(fd, h, NULL);
	printf("census %s: %d (%s)\n", argv[arg], err, err ? strerror(-err) : "ok");
	return err ? 1 : 0;
}
