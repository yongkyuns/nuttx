/* Test-only counters for the real CYW43439 receive/pool paths. */
#ifndef REVIEW_PROBE_H
#define REVIEW_PROBE_H
enum review_probe_counter {
  RX_CALLS, RX_HEADER_LENGTH, RX_HEADER_REJECTED, RX_CREDIT,
  RX_CREDIT_PADDED, RX_CREDIT_RELEASED, RX_BAD_HEADER, RX_BAD_RELEASED,
  RX_ALLOC_FAIL, POOL_INIT, POOL_ALLOC, POOL_FREE, POOL_RX_FAIL, POOL_TX_FAIL,
  REVIEW_COUNTERS
};
void review_probe_inc(unsigned counter);
#endif
