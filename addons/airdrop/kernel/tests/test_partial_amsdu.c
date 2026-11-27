#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
typedef unsigned char u_int8_t;
#define TRUE 1
#define FALSE 0
#define RX_PAYLOAD_FORMAT_MSDU 0
#define RX_PAYLOAD_FORMAT_LAST_SUB_AMSDU 1
#define RX_PAYLOAD_FORMAT_MIDDLE_SUB_AMSDU 2
#define RX_PAYLOAD_FORMAT_FIRST_SUB_AMSDU 3
#define IS_RX_MPDU_FINAL(f) ((f) == 0 || (f) == 1)
#define SEQ_ADD(a,b) (((a) + (b)) & 4095)
#define SEQ_DEC(a) ((a) = SEQ_ADD((a), 4095))
#define DBGLOG_LIMITED(a,b,...) do {} while (0)
struct SW_RFB {uint16_t u2SSN; uint8_t ucPayloadFormat;};
struct RX_BA_ENTRY {
 uint16_t u2WinStart, u2WinEnd, u2LastPopOutSN, u2LastPopOutMsduCount;
 uint8_t ucLastPopOutPayloadFormat;
 uint16_t u2LastDropSN, u2LastDropMsduCount;
};
#include "partial.h"
static unsigned checks, failures;
#define CHECK(x) do {checks++; if (!(x)) {failures++; fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x);}} while (0)

/* State helpers are actual source. Window advance models its caller explicitly. */
static void matrix(uint16_t sn) {
 for (unsigned previous = 0; previous < 5; previous++) {
  for (unsigned incoming = 0; incoming < 5; incoming++) {
   struct RX_BA_ENTRY b = {0};
   struct SW_RFB popped = {sn, previous}, packet = {sn, incoming};
   qmPartialAmsduResetState(&b);
   qmPartialAmsduSetPopOut(&b, &popped);
   b.u2WinStart = SEQ_ADD(sn, 1); b.u2WinEnd = SEQ_ADD(sn, 64);
   CHECK(!qmDetectPartialAmsdu(&b, &packet));
   qmPartialAmsduSetDrop(&b, &packet);
   bool expected = (previous == 2 || previous == 3) &&
                   (incoming == 1 || incoming == 2);
   CHECK(qmDetectPartialAmsdu(&b, &packet) == expected);
   CHECK(b.u2WinStart == (expected ? sn : SEQ_ADD(sn, 1)));
   CHECK(b.u2WinEnd == (expected ? SEQ_ADD(sn, 63) : SEQ_ADD(sn, 64)));
  }
 }
}
static void aggregate(void) {
 struct RX_BA_ENTRY b = {0};
 struct SW_RFB first = {1381, 3}, middle = {1381, 2}, last = {1381, 1};
 qmPartialAmsduResetState(&b);
 CHECK(b.u2LastPopOutSN == 0xffff && b.ucLastPopOutPayloadFormat == 0);
 qmPartialAmsduSetPopOut(&b, &first);
 qmPartialAmsduSetPopOut(&b, &middle);
 CHECK(b.u2LastPopOutMsduCount == 2 && b.ucLastPopOutPayloadFormat == 2);
 b.u2WinStart = 1382; b.u2WinEnd = 1445;
 qmPartialAmsduSetDrop(&b, &first);
 CHECK(!qmDetectPartialAmsdu(&b, &middle));
 qmPartialAmsduSetDrop(&b, &middle);
 CHECK(qmDetectPartialAmsdu(&b, &last));
 /* The valid late LAST closes the aggregate; replay must not reopen it. */
 qmPartialAmsduSetPopOut(&b, &last);
 b.u2WinStart = 1382; b.u2WinEnd = 1445;
 CHECK(b.u2LastDropMsduCount == 0 && b.ucLastPopOutPayloadFormat == 1);
 qmPartialAmsduSetDrop(&b, &first);
 qmPartialAmsduSetDrop(&b, &middle);
 qmPartialAmsduSetDrop(&b, &last);
 CHECK(!qmDetectPartialAmsdu(&b, &first));
 CHECK(!qmDetectPartialAmsdu(&b, &last));
 /* Another SN and a nonadjacent window cannot recover stale state. */
 first.u2SSN = 1380;
 CHECK(!qmDetectPartialAmsdu(&b, &first));
 qmPartialAmsduResetState(&b);
 first.u2SSN = 1381; qmPartialAmsduSetPopOut(&b, &first);
 qmPartialAmsduSetDrop(&b, &first); b.u2WinStart = 1383;
 CHECK(!qmDetectPartialAmsdu(&b, &last));
 CHECK(!qmDetectPartialAmsdu(NULL, &last));
 CHECK(!qmDetectPartialAmsdu(&b, NULL));
}
int main(void) {
 matrix(1381); matrix(4095); matrix(0); aggregate();
 printf("%u recovery checks, %u failures\n", checks, failures);
 return failures ? 1 : 0;
}
