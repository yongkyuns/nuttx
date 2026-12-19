/* Native CoreS3 GATT command and disconnect observer test. */
#include <nuttx/config.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <stdatomic.h>
#include <nuttx/fs/fs.h>
#include <nuttx/wireless/bluetooth/bt_hci.h>
#include <nuttx/wireless/bluetooth/bt_uuid.h>
#include <nuttx/wireless/bluetooth/bt_gatt.h>
#include <nuttx/wireless/bluetooth/bt_ioctl.h>
#include <netpacket/bluetooth.h>
#include "bt_conn.h"
#include "bt_hcicore.h"
#include "reason-config.h"

static atomic_uint requests,commands,prefixed,unexpected;
static atomic_uint connected,disconnected,reason_events,reason_matches,cleared;
static atomic_uint event_reason,observed_reason;
void review_hci_reason(uint8_t reason)
{
  atomic_store(&event_reason,reason);
  atomic_fetch_add(&reason_events,1);
}
static void connected_cb(struct bt_conn_s *conn,void *ctx)
{
  atomic_fetch_add(&connected,1);
#if HAVE_DISCONNECT_REASON
  if (conn->disconn_reason==0) atomic_fetch_add(&cleared,1);
#endif
}
static void disconnected_cb(struct bt_conn_s *conn,void *ctx)
{
  atomic_fetch_add(&disconnected,1);
#if HAVE_DISCONNECT_REASON
  atomic_store(&observed_reason,conn->disconn_reason);
  if (conn->disconn_reason==atomic_load(&event_reason))
    atomic_fetch_add(&reason_matches,1);
#endif
}
static struct bt_conn_cb_s callbacks={.connected=connected_cb,.disconnected=disconnected_cb};
static struct bt_uuid_s service_uuid={
 .type=BT_UUID_128,.u.u128={0x11,0,0,0,0,0,0xc7,0x44,0xd1,0x43,0x47,0x22,0x52,0x50,0x58,0x4e}
};
static struct bt_uuid_s value_uuid={
 .type=BT_UUID_128,.u.u128={0x12,0,0,0,0,0,0xc7,0x44,0xd1,0x43,0x47,0x22,0x52,0x50,0x58,0x4e}
};
static struct bt_gatt_chrc_s characteristic={
 .properties=BT_GATT_CHRC_READ|BT_GATT_CHRC_WRITE|BT_GATT_CHRC_WRITE_WITHOUT_RESP,
 .value_handle=3,.uuid=&value_uuid
};
static bool pattern(const uint8_t *data,unsigned len,unsigned start)
{
  bool valid=len==1 || len==3 || len==20;
  for(unsigned i=0;valid && i<len;i++) valid=data[i]==start+i;
  return valid;
}
static int write_cb(struct bt_conn_s *conn,const struct bt_gatt_attr_s *attr,
                    const void *buf,uint8_t len,uint16_t offset)
{
  const uint8_t *data=buf;
  if(offset==0 && pattern(data,len,0x10)) atomic_fetch_add(&requests,1);
  else if(offset==0 && pattern(data,len,0x40)) atomic_fetch_add(&commands,1);
  else if(offset==0 && len>=2 && data[0]==3 && data[1]==0 &&
          pattern(data+2,len-2,0x40)) atomic_fetch_add(&prefixed,1);
  else atomic_fetch_add(&unexpected,1);
  return len;
}
static int read_cb(struct bt_conn_s *conn,const struct bt_gatt_attr_s *attr,
                   void *buf,uint8_t len,uint16_t offset)
{
  const uint8_t value=0x5a;
  return bt_gatt_attr_read(conn,attr,buf,len,offset,&value,1);
}
static struct bt_gatt_attr_s attrs[]={
 BT_GATT_PRIMARY_SERVICE(1,&service_uuid),
 BT_GATT_CHARACTERISTIC(2,&characteristic),
 {.handle=3,.uuid=&value_uuid,.read=read_cb,.write=write_cb,
  .perm=BT_GATT_PERM_READ|BT_GATT_PERM_WRITE}
};
static int start(void)
{
  struct btreq_s req={0};
  struct bt_eir_s ad[3]={0},sd[2]={0};
  int fd=socket(AF_BLUETOOTH,SOCK_RAW,BTPROTO_L2CAP);
  if(fd<0)return 1;
  strlcpy(req.btr_name,"bnep0",sizeof(req.btr_name));
  int ret=ioctl(fd,SIOCBTADVSTOP,(unsigned long)(uintptr_t)&req);
  if(ret<0){ printf("BLE_START stop_errno=%d\n",errno);close(fd);return 1; }
  bt_conn_cb_register(&callbacks);
  bt_gatt_register(attrs,sizeof(attrs)/sizeof(attrs[0]));
  ad[0].len=2;ad[0].type=BT_EIR_FLAGS;ad[0].data[0]=BT_LE_AD_GENERAL|BT_LE_AD_NO_BREDR;
  ad[1].len=17;ad[1].type=BT_EIR_UUID128_SOME;memcpy(ad[1].data,service_uuid.u.u128,16);
  sd[0].len=7;sd[0].type=BT_EIR_NAME_COMPLETE;memcpy(sd[0].data,"pr-lab",6);
  req.btr_advtype=BT_LE_ADV_IND;req.btr_advad=ad;req.btr_advsd=sd;
  ret=ioctl(fd,SIOCBTADVSTART,(unsigned long)(uintptr_t)&req);
  printf("BLE_START status=%d errno=%d\n",ret,ret<0?errno:0);
  close(fd);return ret<0;
}
int main(int argc,char **argv)
{
  if(argc!=2)return 1;
  if(strcmp(argv[1],"ble")==0)return start();
  if(strcmp(argv[1],"status")!=0)return 1;
  printf("BLE_WRITES requests=%u commands=%u prefixed=%u unexpected=%u\n",atomic_load(&requests),atomic_load(&commands),atomic_load(&prefixed),atomic_load(&unexpected));
  printf("BLE_REASON connected=%u disconnected=%u controller_events=%u reason_available=%u matches=%u cleared_slots=%u last_event=%u last_observed=%u\n",
         atomic_load(&connected),atomic_load(&disconnected),atomic_load(&reason_events),
         (unsigned)HAVE_DISCONNECT_REASON,atomic_load(&reason_matches),atomic_load(&cleared),
         atomic_load(&event_reason),atomic_load(&observed_reason));
  return !(atomic_load(&requests)==9 && atomic_load(&commands)==9 &&
           atomic_load(&prefixed)==0 && atomic_load(&unexpected)==0 &&
           atomic_load(&reason_events)==3 && atomic_load(&reason_matches)==3 &&
           atomic_load(&cleared)==3);
}
