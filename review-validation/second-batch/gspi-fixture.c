/* Exercise the patched gSPI receive function with an eight-frame pool. */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#ifdef SECOND_BATCH_TARGET
# define main gspi_fixture
#endif
#define process_f2_frame_header fixture_process_f2_frame_header
#define bcmf_gspi_read_f2_frame fixture_bcmf_gspi_read_f2_frame
#define nxsched_usleep(delay) ((void)(delay))
#define nxmutex_lock fixture_nxmutex_lock
#define nxmutex_unlock fixture_nxmutex_unlock

#define FAR
#define OK 0
#define DEBUGPANIC() assert(false)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define wlerr(...) ((void)0)
#define wlinfo(...) ((void)0)
#define begin_packed_struct
#define end_packed_struct __attribute__((packed))
#define FC_UPDATE_PKT_LENGTH 12
#define F2_FRAME_CONTROL_CHANNEL 0
#define F2_FRAME_EVENT_CHANNEL 1
#define F2_FRAME_DATA_CHANNEL 2
#define gspi_f2_dma 2

#include "bcmf-gspi-header.h"

struct gspi_dev_s
{
  int (*read)(struct gspi_dev_s *, bool, int, uint32_t, uint16_t, uint32_t *);
};
typedef struct gspi_dev_s gspi_dev_t;
typedef struct
{
  gspi_dev_t *gspi;
  uint8_t max_seq;
  int queue_lock;
  int rx_queue;
} bcmf_gspi_dev_t;
typedef bcmf_gspi_dev_t bcmf_interface_dev_t;
struct bcmf_dev_s { bcmf_gspi_dev_t *bus; };
struct bcmf_frame_s { uint8_t *base; uint8_t *data; int len; };
typedef struct
{
  struct bcmf_frame_s header;
  int list_entry;
  uint32_t data[64];
} bcmf_interface_frame_t;

static bcmf_interface_frame_t frame;
static uint32_t input[64];
static int allocated, frees, reads, aborts, queued, notifications;
static int read_error, dispatch_error;
static unsigned int dispatched;
static unsigned int dump_length;

static bcmf_interface_frame_t *bcmf_interface_allocate_frame(
    struct bcmf_dev_s *priv, bool block, bool tx)
{
  (void)priv;
  assert(!block && !tx);
  if (allocated == 8) return NULL;
  allocated++;
  frame.header.base = frame.header.data = (uint8_t *)frame.data;
  frame.header.len = sizeof(frame.data);
  return &frame;
}

static void bcmf_interface_free_frame(struct bcmf_dev_s *priv,
                                       bcmf_interface_frame_t *owned)
{
  (void)priv;
  assert(owned == &frame && allocated > 0);
  allocated--;
  frees++;
}

static int read_frame(gspi_dev_t *gspi, bool increment, int function,
                      uint32_t address, uint16_t length, uint32_t *data)
{
  (void)gspi;
  assert(increment && function == gspi_f2_dma && address == 0);
  reads++;
  if (read_error) return read_error;
  memcpy(data, input, length);
  return 0;
}

static int f2_frame_rx_fail(bcmf_gspi_dev_t *bus, bool retry)
{
  (void)bus;
  assert(!retry);
  aborts++;
  return 0;
}
static void bcmf_hexdump(uint8_t *data, unsigned int len, unsigned long offset)
{ (void)data; (void)offset; dump_length = len; }
static int nxmutex_lock(int *lock) { (void)lock; return 0; }
static void nxmutex_unlock(int *lock) { (void)lock; }
static void list_add_tail(int *queue, int *entry)
{ (void)queue; assert(entry == &frame.list_entry); queued++; }
static void bcmf_netdev_notify_rx(struct bcmf_dev_s *priv)
{ (void)priv; notifications++; }
static int bcmf_cdc_process_control_frame(struct bcmf_dev_s *priv,
                                         struct bcmf_frame_s *owned)
{ (void)priv; assert(owned == &frame.header); dispatched++; return dispatch_error; }
static int bcmf_bdc_process_event_frame(struct bcmf_dev_s *priv,
                                       struct bcmf_frame_s *owned)
{ return bcmf_cdc_process_control_frame(priv, owned); }

#include "bcmf-gspi-functions.h"

static void packet(uint16_t size, uint8_t channel)
{
  f2_frame_header_t *header = (void *)input;
  memset(input, 0, sizeof(input));
  header->size = size;
  header->checksum = (uint16_t)~size;
  header->data_offset = sizeof(*header);
  header->channel = channel;
  header->credit = 37;
}

static void reset_counts(void)
{
  allocated=frees=reads=aborts=queued=notifications=read_error=dispatch_error=0;
  dispatched=dump_length=0;
}

int main(void)
{
  gspi_dev_t gspi={.read=read_frame};
  bcmf_gspi_dev_t bus={.gspi=&gspi};
  struct bcmf_dev_s priv={.bus=&bus};
  packet(12,F2_FRAME_CONTROL_CHANNEL);
  reset_counts();
  unsigned header_ok=0;
  for (unsigned i=0;i<16;i++)
    header_ok+=bcmf_gspi_read_f2_frame(&priv,12)==0;
  printf("GSPI_RX header_only_ok=%u/16 reads=%d frees=%d outstanding=%d credit=%u\n",header_ok,reads,frees,allocated,bus.max_seq);
  bool header_pass=header_ok==16 && reads==16 && frees==16 && allocated==0 && bus.max_seq==37;
  reset_counts();
  unsigned padded_ok=0;
  for (unsigned i=0;i<16;i++)
    padded_ok+=bcmf_gspi_read_f2_frame(&priv,16)==0;
  printf("GSPI_RX padded_ok=%u/16 reads=%d frees=%d outstanding=%d\n",padded_ok,reads,frees,allocated);
  bool padded_pass=padded_ok==16 && reads==16 && frees==16 && allocated==0;
  /* Bounded local error-path test; no data is sent to a radio or network. */
  reset_counts();
  packet(16,F2_FRAME_CONTROL_CHANNEL);
  ((f2_frame_header_t *)input)->checksum=0;
  int result=bcmf_gspi_read_f2_frame(&priv,16);
  printf("GSPI_RX rejected_header=%d frees=%d outstanding=%d aborts=%d\n",result,frees,allocated,aborts);
  return !(header_pass && padded_pass && result==-EINVAL && frees==1 && allocated==0 && aborts==1);
}
