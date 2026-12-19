/* Exercise the actual server-side ATT write entry points with known data. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define FAR
#define wlinfo(...) ((void)0)
#define begin_packed_struct
#define end_packed_struct __attribute__((packed))
#define BT_LE162HOST(x) (x)
#define BT_ATT_OP_WRITE_REQ 0x12
#define BT_ATT_OP_WRITE_RSP 0x13
struct bt_conn_s { int unused; };
struct bt_buf_s { uint8_t *data; unsigned len; };
static uint16_t observed_handle;
static unsigned observed_len, calls;
static uint8_t observed[32];
static void bt_buf_consume(struct bt_buf_s *buf,unsigned amount)
{
  buf->data+=amount;
  buf->len-=amount;
}
static uint8_t att_write_rsp(struct bt_conn_s *conn,uint8_t request,uint8_t response,
                             uint16_t handle,uint16_t offset,uint8_t *data,unsigned len)
{
  (void)conn;(void)request;(void)response;(void)offset;
  observed_handle=handle;observed_len=len;calls++;
  memcpy(observed,data,len);
  return 0;
}
#include "att-native.h"
int main(void)
{
  struct bt_conn_s conn={0};
  const unsigned lengths[]={0,1,3,20};
  unsigned req_ok=0,cmd_ok=0;
  for (unsigned i=0;i<4;i++)
    {
      unsigned len=lengths[i];
      uint8_t payload[22]={3,0};
      for (unsigned n=0;n<len;n++)payload[2+n]=(uint8_t)(0x40+n);
      struct bt_buf_s buf={payload,len+2};
      calls=0;att_write_req(&conn,&buf);
      req_ok+=calls==1 && observed_handle==3 && observed_len==len &&
              memcmp(observed,payload+2,len)==0;
      buf=(struct bt_buf_s){payload,len+2};
      calls=0;att_write_cmd(&conn,&buf);
      cmd_ok+=calls==1 && observed_handle==3 && observed_len==len &&
              memcmp(observed,payload+2,len)==0;
      printf("ATT_WRITE expected=%u command_value_length=%u\n",len,observed_len);
    }
  printf("ATT_WRITE requests=%u/4 commands=%u/4\n",req_ok,cmd_ok);
  return !(req_ok==4 && cmd_ok==4);
}
