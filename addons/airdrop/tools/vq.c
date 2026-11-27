// nl80211 vendor query: vq <ifname> <oui-hex> <subcmd-hex> [data-hex] [listen-seconds]
// Sends NL80211_CMD_VENDOR (optionally with vendor data), hex-dumps the reply
// and, if listen-seconds > 0, prints nl80211 "vendor" multicast events.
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

#define MAX_DATA 2048

static char buf[65536];
static unsigned seq;

// Bounds-checked walk over the attributes in [a, a + left)
#define NLA_FOR_EACH(a, left) \
    for (; (left) >= NLA_HDRLEN && (a)->nla_len >= NLA_HDRLEN && (a)->nla_len <= (left); \
         (left) -= NLA_ALIGN((a)->nla_len), (a) = (struct nlattr *)((char *)(a) + NLA_ALIGN((a)->nla_len)))

#define NLA_TYPE(a) ((a)->nla_type & NLA_TYPE_MASK)
#define NLA_LEN(a) ((int)(a)->nla_len - NLA_HDRLEN)
#define NLA_DATA(a) ((char *)(a) + NLA_HDRLEN)

static struct nlattr *put(struct nlmsghdr *h, int type, const void *d, int len)
{
    struct nlattr *a = (struct nlattr *)((char *)h + NLMSG_ALIGN(h->nlmsg_len));
    a->nla_type = type;
    a->nla_len = NLA_HDRLEN + len;
    memcpy((char *)a + NLA_HDRLEN, d, len);
    h->nlmsg_len = NLMSG_ALIGN(h->nlmsg_len) + NLA_ALIGN(a->nla_len);
    return a;
}

static void hexdump(const unsigned char *p, int n)
{
    for (int i = 0; i < n; i++)
        printf("%02x%s", p[i], (i % 16 == 15) ? "\n" : " ");
    printf("\n");
}

static int u32attr(const struct nlattr *a, unsigned *v)
{
    if (NLA_LEN(a) < 4) return 0;
    memcpy(v, NLA_DATA(a), 4);
    return 1;
}

// Decode a hex string into out; returns byte count or -1 if odd length or non-hex
static int unhex(const char *s, unsigned char *out, int max)
{
    size_t len = strlen(s);
    if (len % 2 || len / 2 > (size_t)max) return -1;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        int v = (c >= '0' && c <= '9') ? c - '0' :
                (c >= 'a' && c <= 'f') ? c - 'a' + 10 :
                (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (v < 0) return -1;
        if (i % 2) out[i / 2] |= v; else out[i / 2] = v << 4;
    }
    return len / 2;
}

// Print the vendor id, subcmd, ifindex and data of an NL80211_CMD_VENDOR message
static void print_vendor(const struct nlmsghdr *r, const char *what)
{
    if (r->nlmsg_len < NLMSG_LENGTH(GENL_HDRLEN)) return;
    struct nlattr *a = (struct nlattr *)((char *)NLMSG_DATA(r) + GENL_HDRLEN);
    int left = r->nlmsg_len - NLMSG_LENGTH(GENL_HDRLEN);
    unsigned v;
    printf("%s:\n", what);
    NLA_FOR_EACH(a, left) {
        switch (NLA_TYPE(a)) {
        case NL80211_ATTR_VENDOR_ID:
            if (u32attr(a, &v)) printf("  vendor id: %06x\n", v);
            break;
        case NL80211_ATTR_VENDOR_SUBCMD:
            if (u32attr(a, &v)) printf("  subcmd: %x\n", v);
            break;
        case NL80211_ATTR_IFINDEX:
            if (u32attr(a, &v)) printf("  ifindex: %u\n", v);
            break;
        case NL80211_ATTR_VENDOR_DATA:
            printf("  vendor data (%d bytes):\n", NLA_LEN(a));
            hexdump((unsigned char *)NLA_DATA(a), NLA_LEN(a));
            break;
        }
    }
}

typedef void (*msg_cb)(const struct nlmsghdr *, void *);

// Send h with a fresh sequence number, call cb for each data message of that
// sequence, and loop recv until its NLMSG_ERROR ack. Returns 0 on ack ok.
static int xfer(int fd, struct nlmsghdr *h, msg_cb cb, void *arg, int verbose)
{
    h->nlmsg_seq = ++seq;
    if (send(fd, h, h->nlmsg_len, 0) < 0) { perror("send"); return -1; }
    for (;;) {
        int n = recv(fd, buf, sizeof buf, 0);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) fprintf(stderr, "timeout waiting for ack\n");
            else perror("recv");
            return -1;
        }
        for (struct nlmsghdr *r = (struct nlmsghdr *)buf; NLMSG_OK(r, n); r = NLMSG_NEXT(r, n)) {
            if (r->nlmsg_seq != seq) continue;
            if (r->nlmsg_type == NLMSG_ERROR) {
                if (r->nlmsg_len < NLMSG_LENGTH(sizeof(struct nlmsgerr))) return -1;
                int err = ((struct nlmsgerr *)NLMSG_DATA(r))->error;
                if (verbose || err) printf("ack: %d (%s)\n", err, err ? strerror(-err) : "ok");
                return err ? -1 : 0;
            }
            if (cb) cb(r, arg);
        }
    }
}

struct fam {
    int id;
    int vendor_grp;
};

// Extract the family id and the "vendor" multicast group id from a GETFAMILY reply
static void fam_cb(const struct nlmsghdr *r, void *arg)
{
    struct fam *f = arg;
    if (r->nlmsg_len < NLMSG_LENGTH(GENL_HDRLEN)) return;
    struct nlattr *a = (struct nlattr *)((char *)NLMSG_DATA(r) + GENL_HDRLEN);
    int left = r->nlmsg_len - NLMSG_LENGTH(GENL_HDRLEN);
    NLA_FOR_EACH(a, left) {
        if (NLA_TYPE(a) == CTRL_ATTR_FAMILY_ID && NLA_LEN(a) >= 2) {
            unsigned short id;
            memcpy(&id, NLA_DATA(a), 2);
            f->id = id;
        } else if (NLA_TYPE(a) == CTRL_ATTR_MCAST_GROUPS) {
            struct nlattr *g = (struct nlattr *)NLA_DATA(a);
            int gleft = NLA_LEN(a);
            NLA_FOR_EACH(g, gleft) {
                struct nlattr *e = (struct nlattr *)NLA_DATA(g);
                int eleft = NLA_LEN(g);
                int is_vendor = 0;
                unsigned id = 0, have_id = 0;
                NLA_FOR_EACH(e, eleft) {
                    if (NLA_TYPE(e) == CTRL_ATTR_MCAST_GRP_NAME)
                        is_vendor = NLA_LEN(e) >= 7 && !strncmp(NLA_DATA(e), "vendor", 7);
                    else if (NLA_TYPE(e) == CTRL_ATTR_MCAST_GRP_ID)
                        have_id = u32attr(e, &id);
                }
                if (is_vendor && have_id) f->vendor_grp = id;
            }
        }
    }
}

static void reply_cb(const struct nlmsghdr *r, void *arg)
{
    (void)arg;
    print_vendor(r, "reply");
}

// Print vendor events from the multicast socket for secs seconds
static void listen_events(int evfd, int fam, int secs)
{
    struct timespec t0, t;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (;;) {
        clock_gettime(CLOCK_MONOTONIC, &t);
        long ms = secs * 1000L - ((t.tv_sec - t0.tv_sec) * 1000L + (t.tv_nsec - t0.tv_nsec) / 1000000L);
        if (ms <= 0) return;
        struct pollfd p = { .fd = evfd, .events = POLLIN };
        int pr = poll(&p, 1, ms > 1000000 ? 1000000 : (int)ms);
        if (pr < 0) { if (errno == EINTR) continue; perror("poll"); return; }
        if (pr == 0) continue;
        int n = recv(evfd, buf, sizeof buf, MSG_DONTWAIT);
        if (n < 0) {
            if (errno == ENOBUFS) fprintf(stderr, "event socket overrun\n");
            else if (errno != EAGAIN && errno != EINTR) { perror("recv events"); return; }
            continue;
        }
        for (struct nlmsghdr *r = (struct nlmsghdr *)buf; NLMSG_OK(r, n); r = NLMSG_NEXT(r, n)) {
            if (r->nlmsg_type != fam || r->nlmsg_len < NLMSG_LENGTH(GENL_HDRLEN)) continue;
            if (((struct genlmsghdr *)NLMSG_DATA(r))->cmd != NL80211_CMD_VENDOR) continue;
            print_vendor(r, "event");
        }
    }
}

int main(int argc, char **argv)
{
    static const char usage[] =
        "usage: vq ifname oui-hex subcmd-hex [data-hex] [listen-seconds]\n";
    static unsigned char data[MAX_DATA];
    int dlen = 0, secs = 0;
    if (argc < 4 || argc > 6) { fputs(usage, stderr); return 2; }
    if (argc >= 5) {
        dlen = unhex(argv[4], data, MAX_DATA);
        if (dlen < 0) { fputs(usage, stderr); return 2; }
    }
    if (argc == 6) {
        char *end;
        long v = strtol(argv[5], &end, 10);
        if (!*argv[5] || *end || v < 0 || v > 86400) { fputs(usage, stderr); return 2; }
        secs = v;
    }
    unsigned ifidx = if_nametoindex(argv[1]);
    unsigned oui = strtoul(argv[2], 0, 16), sub = strtoul(argv[3], 0, 16);
    if (!ifidx) { perror("if_nametoindex"); return 1; }

    int fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC);
    if (fd < 0) { perror("socket"); return 1; }
    struct timeval tv = { .tv_sec = 2 };
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv) < 0) { perror("SO_RCVTIMEO"); return 1; }

    // Resolve the nl80211 family id and its "vendor" multicast group
    static char req[4096];
    struct nlmsghdr *h = (struct nlmsghdr *)req;
    memset(req, 0, sizeof req);
    h->nlmsg_len = NLMSG_LENGTH(GENL_HDRLEN);
    h->nlmsg_type = GENL_ID_CTRL;
    h->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
    ((struct genlmsghdr *)NLMSG_DATA(h))->cmd = CTRL_CMD_GETFAMILY;
    ((struct genlmsghdr *)NLMSG_DATA(h))->version = 1;
    put(h, CTRL_ATTR_FAMILY_NAME, "nl80211", 8);
    struct fam f = { 0, 0 };
    if (xfer(fd, h, fam_cb, &f, 0) < 0) { fprintf(stderr, "getfamily failed\n"); return 1; }
    if (!f.id) { fprintf(stderr, "no nl80211\n"); return 1; }

    // Join the vendor multicast group before sending, so no event is missed
    int evfd = -1;
    if (secs > 0) {
        if (!f.vendor_grp) { fprintf(stderr, "no nl80211 vendor multicast group\n"); return 1; }
        evfd = socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC);
        if (evfd < 0) { perror("socket"); return 1; }
        struct sockaddr_nl sa = { .nl_family = AF_NETLINK };
        if (bind(evfd, (struct sockaddr *)&sa, sizeof sa) < 0) { perror("bind"); return 1; }
        int grp = f.vendor_grp;
        if (setsockopt(evfd, SOL_NETLINK, NETLINK_ADD_MEMBERSHIP, &grp, sizeof grp) < 0) {
            perror("NETLINK_ADD_MEMBERSHIP");
            return 1;
        }
    }

    // Vendor command, with optional vendor data
    memset(req, 0, sizeof req);
    h->nlmsg_len = NLMSG_LENGTH(GENL_HDRLEN);
    h->nlmsg_type = f.id;
    h->nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK;
    ((struct genlmsghdr *)NLMSG_DATA(h))->cmd = NL80211_CMD_VENDOR;
    put(h, NL80211_ATTR_IFINDEX, &ifidx, 4);
    put(h, NL80211_ATTR_VENDOR_ID, &oui, 4);
    put(h, NL80211_ATTR_VENDOR_SUBCMD, &sub, 4);
    if (argc >= 5) put(h, NL80211_ATTR_VENDOR_DATA, data, dlen);
    if (xfer(fd, h, reply_cb, 0, 1) < 0) return 1;

    if (secs > 0) listen_events(evfd, f.id, secs);
    return 0;
}
