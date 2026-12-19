/* Exercise success, failed-event and unknown-connection callback ordering. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define FAR
#define wlinfo(...) ((void)0)
#define wlerr(...) ((void)0)
#define BT_LE162HOST(x) (x)
#define BT_CONN_DISCONNECTED 0
#define BT_CONN_CONNECT_SCAN 1
#define BT_CONN_AUTO_CONNECT 0
#define BT_HCI_OP_LE_SET_ADV_ENABLE 0x200a
#define begin_packed_struct
#define end_packed_struct __attribute__((packed))
struct bt_buf_s { uint8_t *data; };
/* The reason member also acts as a sentinel in the stock test model. The
 * stock implementation has no reason member and cannot populate it. */
struct bt_conn_s { uint16_t handle; uint8_t disconn_reason; unsigned flags[1]; };
static struct bt_conn_s live;
static struct { uint8_t adv_enable; } g_btdev;
static unsigned observers,l2cap_calls,releases;
static uint8_t observed, l2cap_reason;
static struct bt_conn_s *bt_conn_lookup_handle(uint16_t handle)
{ return handle==live.handle?&live:NULL; }
static void bt_l2cap_disconnected(struct bt_conn_s *c) { l2cap_calls++;l2cap_reason=c->disconn_reason; }
static void bt_disconnected(struct bt_conn_s *c) { observers++;observed=c->disconn_reason; }
static void bt_conn_set_state(struct bt_conn_s *c,int state) { (void)c;(void)state; }
static bool bt_atomic_testbit(unsigned *flags,unsigned bit) { return ((*flags>>bit)&1)!=0; }
static void bt_le_scan_update(void) {}
static void bt_conn_release(struct bt_conn_s *c) { (void)c;releases++; }
static struct bt_buf_s *bt_hci_cmd_create(unsigned op,unsigned len) { (void)op;(void)len;return NULL; }
static void *bt_buf_extend(struct bt_buf_s *b,unsigned len) { (void)len;return b->data; }
static void bt_hci_cmd_send(unsigned op,struct bt_buf_s *b) { (void)op;(void)b; }
#include <string.h>
#include "disconnect-native.h"
int main(void)
{
  unsigned valid=0,ignored=0;
  for (unsigned reason=0;reason<=255;reason++)
    {
      live=(struct bt_conn_s){.handle=3,.disconn_reason=(uint8_t)(reason^255)};
      struct bt_hci_evt_disconn_complete_s evt={.status=0,.handle=3,.reason=(uint8_t)reason};
      struct bt_buf_s buf={(uint8_t *)&evt};
      observers=l2cap_calls=releases=0;
      hci_disconn_complete(&buf);
      valid+=observers==1 && l2cap_calls==1 && releases==1 &&
             observed==reason && l2cap_reason==reason && live.handle==0;
    }
  for (unsigned mode=0;mode<2;mode++)
    {
      live=(struct bt_conn_s){.handle=3,.disconn_reason=0x55};
      struct bt_hci_evt_disconn_complete_s evt={.status=(uint8_t)(mode==0),.handle=(uint16_t)(mode==0?3:4),.reason=0x13};
      struct bt_buf_s buf={(uint8_t *)&evt};
      observers=l2cap_calls=releases=0;
      hci_disconn_complete(&buf);
      ignored+=observers==0 && l2cap_calls==0 && releases==0 && live.disconn_reason==0x55;
    }
  printf("DISCONNECT observer_reason=%u/256 ignored_events=%u/2\n",valid,ignored);
  return !(valid==256 && ignored==2);
}
