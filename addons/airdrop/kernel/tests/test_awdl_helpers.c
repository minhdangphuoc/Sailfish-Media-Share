/* Host test for the pure helpers of kernel patches 0010-0011: channel
 * whitelist, TX rate selector map and the TX_BATCH payload validator.
 * The helpers are the driver's own text (see extract.py). Built with
 * AddressSanitizer so a read past the vendor data fails the test.
 */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BIT(n)			(1U << (n))
#define BITS(m, n)		(~(BIT(m) - 1) & ((BIT(n) - 1) | BIT(n)))
#define min_t(type, a, b) ((type)(a) < (type)(b) ? (type)(a) : (type)(b))
#define ARRAY_SIZE(a)		(sizeof(a) / sizeof((a)[0]))

#include "extracted.h"

static int failures;

#define CHECK(cond) do { \
	if (!(cond)) { \
		printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		failures++; \
	} \
} while (0)

/* Run the validator on an exact-size heap copy: any overread is fatal. */
static int check(const uint8_t *data, int len)
{
	uint8_t *copy = malloc(len ? len : 1);
	int ret;

	if (len)
		memcpy(copy, data, len);
	ret = awdl_tx_batch_check(len ? copy : copy + 1, len);
	free(copy);
	return ret;
}

static int entry(uint8_t *buf, uint8_t flags, uint8_t rate, int flen,
	uint16_t fc)
{
	buf[0] = flags;
	buf[1] = rate;
	buf[2] = flen & 0xff;
	buf[3] = flen >> 8;
	memset(buf + 4, 0, flen);
	if (flen >= 2) {
		buf[4] = fc & 0xff;
		buf[5] = fc >> 8;
	}
	return 4 + flen;
}

static void test_channels(void)
{
	static const uint8_t ok5[] = {36, 40, 44, 48, 52, 64, 100, 144, 149,
		153, 165, 177};
	static const uint8_t bad5[] = {0, 14, 34, 38, 68, 96, 148, 150, 181};
	unsigned int i;

	for (i = 1; i <= 13; i++)
		CHECK(awdl_fixed_channel_supported(BAND_2G4, i));
	CHECK(!awdl_fixed_channel_supported(BAND_2G4, 0));
	CHECK(!awdl_fixed_channel_supported(BAND_2G4, 14));
	for (i = 0; i < ARRAY_SIZE(ok5); i++)
		CHECK(awdl_fixed_channel_supported(BAND_5G, ok5[i]));
	for (i = 0; i < ARRAY_SIZE(bad5); i++)
		CHECK(!awdl_fixed_channel_supported(BAND_5G, bad5[i]));
	CHECK(!awdl_fixed_channel_supported(BAND_NULL, 6));
}

static void test_rates(void)
{
	/* TXD rate codes: mode << 6 | index, as nic_txd_v2 writes them */
	static const uint16_t ofdm[] = {0x4b, 0x4f, 0x4a, 0x4e, 0x49, 0x4d,
		0x48, 0x4c};
	uint16_t code;
	uint8_t bw;
	unsigned int i;

	for (i = 0; i < 8; i++) {
		code = 0xffff;
		bw = 0xff;
		CHECK(awdlTxRateCode(AWDL_TX_RATE_OFDM_BASE + i, &code, &bw));
		CHECK(code == ofdm[i]);
		CHECK(bw == FIX_BW_NO_FIXED);
		CHECK(awdlTxRateCode(AWDL_TX_RATE_HT_BASE + i, &code, &bw));
		CHECK(code == 0x80 + i);
		CHECK(bw == FIX_BW_20);
	}
	for (i = 0; i < 256; i++) {
		bool valid = (i >= 0x01 && i <= 0x08) ||
			(i >= 0x10 && i <= 0x17);

		CHECK(awdlTxRateCode(i, &code, &bw) == valid);
	}
}

static void test_batch(void)
{
	uint8_t buf[17 * (4 + 2048)];
	int len, i;

	/* one minimal action frame, one data frame at each rate family */
	len = entry(buf, 0, 0, 24, 0x00d0);
	CHECK(check(buf, len) == 1);
	len += entry(buf + len, 1, 0x05, 1500, 0x0008);
	len += entry(buf + len, 1, 0x17, 2048, 0x0088);
	CHECK(check(buf, len) == 3);

	/* 16 frames pass, 17 do not */
	for (len = 0, i = 0; i < 16; i++)
		len += entry(buf + len, 0, 0, 2048, 0x0008);
	CHECK(check(buf, len) == 16);
	len += entry(buf + len, 0, 0, 24, 0x0008);
	CHECK(check(buf, len) == -EINVAL);

	CHECK(check(buf, 0) == -EINVAL);		/* empty */
	len = entry(buf, 0, 0, 24, 0x00d0);
	for (i = 1; i < len; i++)			/* every truncation */
		CHECK(check(buf, i) == -EINVAL);
	CHECK(check(buf, len + 1) == -EINVAL);		/* trailing bytes */
	CHECK(check(buf, len + 3) == -EINVAL);

	len = entry(buf, 0, 0, 23, 0x00d0);		/* short header */
	CHECK(check(buf, len) == -EINVAL);
	len = entry(buf, 0, 0, 2049, 0x0008);		/* too long */
	CHECK(check(buf, len) == -EINVAL);
	len = entry(buf, 2, 0, 24, 0x00d0);		/* reserved flag */
	CHECK(check(buf, len) == -EINVAL);
	len = entry(buf, 0x80, 0, 24, 0x00d0);
	CHECK(check(buf, len) == -EINVAL);
	len = entry(buf, 0, 0x09, 24, 0x00d0);		/* unknown rate */
	CHECK(check(buf, len) == -EINVAL);
	len = entry(buf, 0, 0x18, 24, 0x00d0);
	CHECK(check(buf, len) == -EINVAL);
	len = entry(buf, 0, 0, 40, 0x0308);		/* 4-address */
	CHECK(check(buf, len) == -EINVAL);
	len = entry(buf, 0, 0, 40, 0x0108);		/* ToDS only is fine */
	CHECK(check(buf, len) == 1);
	len = entry(buf, 0, 0, 25, 0x0088);		/* QoS needs 26 */
	CHECK(check(buf, len) == -EINVAL);
	len = entry(buf, 0, 0, 26, 0x0088);
	CHECK(check(buf, len) == 1);

	/* length field pointing past the end of the vendor data */
	len = entry(buf, 0, 0, 100, 0x0008);
	buf[2] = 101;
	CHECK(check(buf, len) == -EINVAL);
	buf[2] = 0xff;
	buf[3] = 0xff;
	CHECK(check(buf, len) == -EINVAL);

	/* a bad second entry rejects the whole batch */
	len = entry(buf, 0, 0, 24, 0x00d0);
	len += entry(buf + len, 0, 0x30, 24, 0x00d0);
	CHECK(check(buf, len) == -EINVAL);
}

static uint32_t rng = 0x12345678;

static uint32_t next(void)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return rng;
}

/* Random and nearly-valid payloads: the verdict must be -EINVAL or a frame
 * count that an independent walk of the same bytes confirms.
 */
static void test_fuzz(void)
{
	uint8_t buf[400];
	int iter, len, i, ret, off, frames, accepted = 0;

	for (iter = 0; iter < 300000; iter++) {
		len = next() % sizeof(buf);
		for (i = 0; i < len; i++)
			buf[i] = next();
		if (iter & 1) {
			/* well-formed entries, then sometimes one bad byte */
			int n = 1 + next() % 5;

			for (off = 0; n-- && off + 4 + 64 <= (int)sizeof(buf);) {
				int flen = 26 + next() % 38;

				buf[off] = next() & 1;
				buf[off + 1] = next() % 3 ? 0 :
					(next() & 1 ? 0x01 : 0x10) + next() % 8;
				buf[off + 2] = flen;
				buf[off + 3] = 0;
				buf[off + 5] &= 0xfc;
				off += 4 + flen;
			}
			len = off;
			if (next() & 1)
				buf[next() % len] = next();
		}
		ret = check(buf, len);
		CHECK(ret == -EINVAL || (ret >= 1 && ret <= 16));
		if (ret < 0)
			continue;
		accepted++;
		for (off = 0, frames = 0; off < len; frames++) {
			CHECK(len - off >= 4);
			off += 4 + (buf[off + 2] | (buf[off + 3] << 8));
		}
		CHECK(off == len);
		CHECK(frames == ret);
	}
	/* the fuzzer must actually reach the accepting path */
	CHECK(accepted > 50000);
	printf("fuzz: 300000 payloads, %d accepted\n", accepted);
}

#ifdef AWDL_HAS_STANDALONE
static void test_standalone(void)
{
	uint8_t req[6] = {1, 44, 6, 0, 0x88, 0x13};
	int i, value;

	CHECK(awdl_st_check(req, 6));
	for (i = 0; i < 6; i++) {
		uint8_t original = req[i];
		for (value = 0; value <= 255; value++) {
			unsigned dwell;
			bool expected;
			req[i] = value;
			dwell = req[4] | req[5] << 8;
			expected = req[0] == 1 && !req[3] &&
				(req[1] == 6 || req[1] == 44 || req[1] == 149) &&
				req[2] >= 2 && req[2] <= 60 && dwell >= 100 && dwell <= 5000;
			CHECK(awdl_st_check(req, 6) == expected);
		}
		req[i] = original;
	}
	for (i = 0; i <= 65535; i++) {
		req[4] = i & 255;
		req[5] = i >> 8;
		CHECK(awdl_st_check(req, 6) == (i >= 100 && i <= 5000));
	}
	memset(req, 0, sizeof(req));
	CHECK(awdl_st_check(req, 6));
	req[0] = 2;
	CHECK(awdl_st_check(req, 6));
	for (i = 1; i < 6; i++) {
		req[i] = 1;
		CHECK(!awdl_st_check(req, 6));
		req[i] = 0;
	}
	for (i = 0; i < 6; i++) {
		uint8_t *exact = malloc(i ? i : 1);
		memcpy(exact, req, i);
		CHECK(!awdl_st_check(exact, i));
		free(exact);
	}
	CHECK(!awdl_st_check(req, 7));
	for (i = 0; i < 128; i++)
		CHECK(awdl_st_admit(i & 1, i & 2, i & 4, i & 8, i & 16,
			i & 32, i & 64) == (i == 3));
	for (i = 0; i <= 10000; i++) {
		uint32_t timeout = awdl_st_timeout(i, 5000);
		CHECK(timeout >= 1 && timeout <= 4990);
		CHECK(timeout == (i <= 10 ? 1U : (i < 5000 ? (uint32_t)i : 5000U) - 10));
	}
	CHECK(awdl_st_timeout(UINT32_MAX, 5000) == 4990);
	CHECK(awdl_st_timeout(1, 100) == 1);
	/* A scan gap needs a previous grant; it never bypasses join/channel ownership. */
	for (i = 0; i < 64; i++) {
		CHECK(awdl_st_scan_wait(i & 1, i & 2, i & 4, i & 8, i & 16,
			i & 32, 0) == (i == 7));
		CHECK(awdl_st_scan_wait(i & 1, i & 2, i & 4, i & 8, i & 16,
			i & 32, 4000) == false);
	}
	for (i = 0; i <= 5000; i++)
		CHECK(awdl_st_scan_wait(true, true, true, false, false, false, i) == (i < 4000));
	CHECK(!awdl_st_scan_wait(true, true, true, false, false, false, UINT32_MAX));
	/* Legacy TX remains allowed when standalone is off; owned TX needs a grant/monitor. */
	for (i = 0; i < 16; i++)
		CHECK(awdl_st_tx_allowed(i & 1, i & 2, i & 4, i & 8) == (!(i & 1) || i == 15));
	/* One lease can span a scan and reacquisition, with TX refused throughout the gap. */
	CHECK(awdl_st_tx_allowed(true, true, true, true));
	CHECK(awdl_st_scan_wait(true, true, true, false, false, false, 3000));
	CHECK(!awdl_st_tx_allowed(true, true, false, false));
	CHECK(awdl_st_admit(true, true, false, false, false, false, false));
	CHECK(awdl_st_tx_allowed(true, true, true, true));
	printf("standalone scan gaps: 64 ownership states, deadline bounds, 16 TX states passed\n");
	printf("standalone: 65536 dwell values, 128 admission states and grant bounds passed\n");
}
#endif

int main(void)
{
#ifdef AWDL_HAS_STANDALONE
	test_standalone();
#endif
	test_channels();
	test_rates();
	test_batch();
	test_fuzz();
	if (failures) {
		printf("%d check(s) FAILED\n", failures);
		return 1;
	}
	printf("all AWDL helper checks passed\n");
	return 0;
}
