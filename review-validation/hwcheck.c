/* Temporary native target qualification fixture. */
#include <nuttx/config.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <limits.h>
#include <time.h>
#include <semaphore.h>
#include <sys/ioctl.h>
#include <nuttx/irq.h>
#include <nuttx/arch.h>

#ifdef CONFIG_VIDEO_STREAM
#include <nuttx/video/v4l2_cap.h>
#include <nuttx/video/imgdata.h>
#include <nuttx/video/imgsensor.h>
#include <nuttx/video/video.h>
static int32_t camera_value = 81;
static uint32_t get_size, set_size;
static int camera_error;
static bool sensor_available(struct imgsensor_s *s) { return true; }
static int sensor_lifecycle(struct imgsensor_s *s) { return 0; }
static int data_lifecycle(struct imgdata_s *s) { return 0; }
static int sensor_get(struct imgsensor_s *s, uint32_t id, uint32_t size,
                      imgsensor_value_t *value)
{
  get_size = size;
  if (id != V4L2_CID_BRIGHTNESS || size != sizeof(int32_t)) return -EINVAL;
  if (camera_error) return -EIO;
  value->value64 = camera_value;
  return 0;
}
static int sensor_set(struct imgsensor_s *s, uint32_t id, uint32_t size,
                      imgsensor_value_t value)
{
  set_size = size;
  if (id != V4L2_CID_BRIGHTNESS || size != sizeof(int32_t) ||
      value.value64 < 0 || value.value64 > 100) return -EINVAL;
  if (camera_error) return -EIO;
  camera_value = value.value64;
  return 0;
}
static const struct imgsensor_ops_s sensor_ops =
{
  .is_available = sensor_available, .init = sensor_lifecycle,
  .uninit = sensor_lifecycle, .get_value = sensor_get, .set_value = sensor_set
};
static const struct imgdata_ops_s data_ops =
{
  .init = data_lifecycle, .uninit = data_lifecycle
};
static struct imgsensor_s sensor = {.ops = &sensor_ops};
static struct imgdata_s data = {.ops = &data_ops};
static struct imgsensor_s *sensors[] = {&sensor};
static int video_test(void)
{
  int ret = capture_register("/dev/prvideo", &data, sensors, 1);
  if (ret < 0) { printf("PR8 register=%d\n", ret); return 1; }
  int fd = open("/dev/prvideo", O_RDWR);
  if (fd < 0) { printf("PR8 open=%d\n",errno); capture_unregister("/dev/prvideo"); return 1; }
  struct v4l2_control ctrl = {.id=V4L2_CID_BRIGHTNESS,.value=0};
  int g = ioctl(fd, VIDIOC_G_CTRL, (unsigned long)(uintptr_t)&ctrl);
  int before = ctrl.value;
  ctrl.value = 42;
  int s = ioctl(fd, VIDIOC_S_CTRL, (unsigned long)(uintptr_t)&ctrl);
  ctrl.value = 0;
  int g2 = ioctl(fd, VIDIOC_G_CTRL, (unsigned long)(uintptr_t)&ctrl);
  int after = ctrl.value;
  camera_error = 1;
  int err = ioctl(fd, VIDIOC_G_CTRL, (unsigned long)(uintptr_t)&ctrl);
  int error = errno;
  camera_error = 0;
  printf("PR8 get=%d size=%lu value=%d set=%d size=%lu reread=%d value=%d error=%d errno=%d\n",
         g,(unsigned long)get_size,before,s,(unsigned long)set_size,g2,after,err,error);
  close(fd);
  capture_unregister("/dev/prvideo");
  return !(g == 0 && before == 81 && s == 0 && g2 == 0 && after == 42 &&
           get_size == 4 && set_size == 4 && err == -1 && error == EIO);
}
#endif

#ifdef CONFIG_NETUTILS_DHCPC
extern int review_dhcp_pad(void);
#endif
#ifdef CONFIG_ARCH_CHIP_RP23XX
#include "rp23xx_pio_instructions.h"
#include "rp23xx_dmac.h"
struct result { sem_t done; unsigned status, calls; };
static void dma_complete(DMA_HANDLE handle, uint8_t status, void *arg)
{
  struct result *r=arg; r->status=status; r->calls++; sem_post(&r->done);
}
static int dma_test(bool reference_requests)
{
  const uint32_t bases[] = {RP23XX_DMA_DREQ_PIO0_TX0,RP23XX_DMA_DREQ_PIO1_TX0,RP23XX_DMA_DREQ_PIO2_TX0};
  unsigned mappings=0, failed=0, completed=0, pending_checks=0;
  for (unsigned pio=0;pio<3;pio++)
    for (unsigned sm=0;sm<4;sm++)
      for (unsigned tx=0;tx<2;tx++)
        { mappings++; failed += rp23xx_pio_get_dreq(pio,sm,tx)!=bases[pio]+sm+(tx?0:4); }
  printf("PR6 mappings=%u mismatches=%u\n",mappings,failed);
  if (failed && !reference_requests) return 1;
  failed=0;
  for (unsigned pio=0; pio<3; pio++)
    {
      int sm=rp23xx_pio_claim_unused_sm(pio,false);
      if (sm<0) { printf("PR6 no free PIO SM %u\n",pio); return 1; }
      const uint16_t instr[] = {pio_encode_pull(false,true),pio_encode_mov(pio_isr,pio_osr),pio_encode_push(false,true)};
      const rp23xx_pio_program_t program={instr,3,-1};
      uint32_t off=rp23xx_pio_add_program(pio,&program);
      rp23xx_pio_sm_config config=rp23xx_pio_get_default_sm_config();
      rp23xx_sm_config_set_wrap(&config,off,off+2);
      rp23xx_pio_sm_init(pio,sm,off,&config);
      for (unsigned cycle=0;cycle<20;cycle++)
        {
          uint32_t tx[64],rx[64]={0};
          for (unsigned i=0;i<64;i++) tx[i]=0xac000000u ^ (pio<<20) ^ (cycle<<8) ^ i;
          DMA_HANDLE t=rp23xx_dmachannel(),r=rp23xx_dmachannel();
          struct result tr={0},rr={0};
          sem_init(&tr.done,0,0); sem_init(&rr.done,0,0);
          const dma_config_t tc={.dreq=reference_requests?bases[pio]+sm:rp23xx_pio_get_dreq(pio,sm,true),.size=RP23XX_DMA_SIZE_WORD};
          const dma_config_t rc={.dreq=reference_requests?bases[pio]+sm+4:rp23xx_pio_get_dreq(pio,sm,false),.size=RP23XX_DMA_SIZE_WORD};
          rp23xx_txdmasetup(t,RP23XX_PIO_TXF(pio,sm),(uintptr_t)tx,sizeof(tx),tc);
          rp23xx_rxdmasetup(r,RP23XX_PIO_RXF(pio,sm),(uintptr_t)rx,sizeof(rx),rc);
          irqstate_t flags=enter_critical_section();
          rp23xx_dmastart(r,dma_complete,&rr);
          rp23xx_dmastart(t,dma_complete,&tr);
          rp23xx_pio_sm_set_enabled(pio,sm,true);
          up_udelay(80);
          uint32_t pending=getreg32(RP23XX_DMA_INTS0);
          /* Two transfers completed while the IRQ is deliberately masked.
           * Claim and release an idle spare channel before admitting either IRQ.
           */
          if (__builtin_popcount(pending)>=2)
            {
              DMA_HANDLE spare=rp23xx_dmachannel();
              uint32_t alloc=getreg32(RP23XX_DMA_INTS0);
              rp23xx_dmafree(spare);
              uint32_t release=getreg32(RP23XX_DMA_INTS0);
              if ((alloc & pending)==pending && (release & pending)==pending) pending_checks++;
              else failed++;
            }
          else failed++;
          leave_critical_section(flags);
          struct timespec until;
          clock_gettime(CLOCK_REALTIME,&until);until.tv_sec+=2;
          int a=sem_timedwait(&tr.done,&until),b=sem_timedwait(&rr.done,&until);
          rp23xx_pio_sm_set_enabled(pio,sm,false);
          rp23xx_dmastop(t);rp23xx_dmastop(r);rp23xx_dmafree(t);rp23xx_dmafree(r);
          sem_destroy(&tr.done);sem_destroy(&rr.done);
          if (a || b || tr.status || rr.status || tr.calls!=1 || rr.calls!=1 || memcmp(tx,rx,sizeof(tx))) { failed++; break; }
          completed++;
        }
      rp23xx_pio_remove_program(pio,&program,off);rp23xx_pio_sm_unclaim(pio,sm);
      if (failed) break;
    }
  printf("PR4 PR6 dma_loopbacks=%u words_per_loop=64 pending_preserved=%u failures=%u\n",completed,pending_checks,failed);
  return !(completed==60 && pending_checks==60 && failed==0);
}
#endif
#ifdef CONFIG_WIRELESS_BLUETOOTH
#include <nuttx/wireless/bluetooth/bt_uuid.h>
#include <nuttx/wireless/bluetooth/bt_hci.h>
#include <nuttx/wireless/bluetooth/bt_gatt.h>
#include <nuttx/wireless/bluetooth/bt_ioctl.h>
#include <netpacket/bluetooth.h>
#include <sys/socket.h>
#include <stdatomic.h>

#ifdef CONFIG_RAMLOG_SYSLOG
#include <syslog.h>
#include <nuttx/syslog/syslog.h>
static int log_begin(int level)
{
  nx_setlogmask(LOG_UPTO(level));
  int fd=open(CONFIG_RAMLOG_DEVPATH,O_RDONLY|O_NONBLOCK);
  if (fd<0) return 1;
  int ret=ioctl(fd,SYSLOGIOC_CLEAR,0);
  close(fd);
  if (ret<0) return 1;
  nx_syslog(LOG_WARNING,"PR7_WARNING_MARKER\n");
  nx_syslog(LOG_ERR,"PR7_ERROR_MARKER\n");
  printf("PR7 log_mask=%d\n",level);
  return 0;
}
static int log_count(void)
{
  int fd=open(CONFIG_RAMLOG_DEVPATH,O_RDONLY|O_NONBLOCK);
  if (fd<0) return 1;
  unsigned acl=0, warning=0, error=0, bytes=0, used=0;
  char buffer[256],line[256];
  ssize_t size;
  while (bytes<CONFIG_RAMLOG_BUFSIZE && (size=read(fd,buffer,sizeof(buffer)))>0)
    {
      bytes+=size;
      for (ssize_t i=0;i<size;i++)
        {
          if (buffer[i]=='\n')
            {
              line[used]=0;
              acl+=strstr(line,"conn handle ") && strstr(line," buf len ");
              warning+=strstr(line,"PR7_WARNING_MARKER")!=NULL;
              error+=strstr(line,"PR7_ERROR_MARKER")!=NULL;
              used=0;
            }
          else if (used<sizeof(line)-1)
            {
              line[used++]=buffer[i];
            }
        }
    }
  close(fd);
  printf("PR7 ramlog_bytes=%u acl_messages=%u warning_markers=%u error_markers=%u\n",bytes,acl,warning,error);
  return warning!=1 || error!=1;
}
#endif
static struct bt_uuid_s service_uuid = {
  .type=BT_UUID_128, .u.u128={0x01,0x00,0x00,0x00,0x00,0x00,0xc7,0x44,0xd1,0x43,0x47,0x22,0x52,0x50,0x58,0x4e}
};
static struct bt_uuid_s value_uuid = {
  .type=BT_UUID_128, .u.u128={0x02,0x00,0x00,0x00,0x00,0x00,0xc7,0x44,0xd1,0x43,0x47,0x22,0x52,0x50,0x58,0x4e}
};
static struct bt_gatt_chrc_s characteristic = {
  .properties=BT_GATT_CHRC_READ, .value_handle=3, .uuid=&value_uuid
};
static atomic_uint ble_reads;
static int ble_read(struct bt_conn_s *conn, const struct bt_gatt_attr_s *attr,
                    void *buf, uint8_t len, uint16_t off)
{
  static const uint8_t value[20] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19};
  int ret=bt_gatt_attr_read(conn,attr,buf,len,off,value,sizeof(value));
  if (ret>0 && off==0) atomic_fetch_add(&ble_reads,1);
  return ret;
}
static struct bt_gatt_attr_s attrs[] = {
  BT_GATT_PRIMARY_SERVICE(1,&service_uuid),
  BT_GATT_CHARACTERISTIC(2,&characteristic),
  {.handle=3,.uuid=&value_uuid,.read=ble_read,.perm=BT_GATT_PERM_READ}
};
static int ble_start(void)
{
  struct btreq_s req={0};
  struct bt_eir_s ad[3]={0},sd[2]={0};
  int fd=socket(AF_BLUETOOTH,SOCK_RAW,BTPROTO_L2CAP);
  if (fd<0) return 1;
  strlcpy(req.btr_name,"bnep0",sizeof(req.btr_name));
  int stopped=ioctl(fd,SIOCBTADVSTOP,(unsigned long)(uintptr_t)&req);
  printf("PR7 adv_stop=%d errno=%d\n",stopped,stopped<0?errno:0);
  if (stopped<0) { close(fd); return 1; }
  atomic_store(&ble_reads,0);
  bt_gatt_register(attrs,sizeof(attrs)/sizeof(attrs[0]));
  ad[0].len=2;ad[0].type=BT_EIR_FLAGS;ad[0].data[0]=BT_LE_AD_GENERAL|BT_LE_AD_NO_BREDR;
  ad[1].len=17;ad[1].type=BT_EIR_UUID128_SOME;memcpy(ad[1].data,service_uuid.u.u128,16);
  sd[0].len=7;sd[0].type=BT_EIR_NAME_COMPLETE;memcpy(sd[0].data,"pr-lab",6);
  req.btr_advtype=BT_LE_ADV_IND;req.btr_advad=ad;req.btr_advsd=sd;
  int ret=ioctl(fd,SIOCBTADVSTART,(unsigned long)(uintptr_t)&req);
  printf("PR7 adv_start=%d errno=%d\n",ret,ret<0?errno:0);
  close(fd);
  return ret<0;
}
static int uuid_test(void)
{
  unsigned failures=0;
  for (uint32_t v=0;v<=UINT16_MAX;v++)
    {
      struct bt_uuid_s short_id={.type=BT_UUID_16,.u.u16=v};
      struct bt_uuid_s full={.type=BT_UUID_128,.u.u128={0xfb,0x34,0x9b,0x5f,0x80,0,0,0x80,0,0x10,0,0,v&255,v>>8,0,0}};
      if (bt_uuid_cmp(&short_id,&full)!=0 || bt_uuid_cmp(&full,&short_id)!=0) failures++;
      full.u.u128[0]^=1;
      if (bt_uuid_cmp(&short_id,&full)==0) failures++;
    }
  printf("PR5 uuid_values=65536 failures=%u\n",failures);
  return failures!=0;
}
#endif

int main(int argc, char **argv)
{
  if (argc<2) return 1;
#ifdef CONFIG_ARCH_CHIP_RP23XX
  if (strcmp(argv[1],"dma")==0) return dma_test(false);
  if (strcmp(argv[1],"dma-ack")==0) return dma_test(true);
#endif
#ifdef CONFIG_NETUTILS_DHCPC
  if (strcmp(argv[1],"dhcp")==0) return review_dhcp_pad();
#endif
#ifdef CONFIG_VIDEO_STREAM
  if (strcmp(argv[1],"video")==0) return video_test();
#endif
#ifdef CONFIG_WIRELESS_BLUETOOTH
  if (strcmp(argv[1],"uuid")==0) return uuid_test();
#ifdef CONFIG_RAMLOG_SYSLOG
  if (strcmp(argv[1],"logwarn")==0) return log_begin(LOG_WARNING);
  if (strcmp(argv[1],"loginfo")==0) return log_begin(LOG_INFO);
  if (strcmp(argv[1],"logcount")==0) return log_count();
#endif
  if (strcmp(argv[1],"ble")==0) return ble_start();
  if (strcmp(argv[1],"ble-count")==0) { printf("PR7 ble_reads=%u\n",atomic_load(&ble_reads)); return 0; }
#endif
#ifdef CONFIG_ARCH_XTENSA
  if (strcmp(argv[1],"wchar")==0)
    {
      int ok = WCHAR_MIN==__WCHAR_MIN__ && WCHAR_MAX==__WCHAR_MAX__;
      printf("PR9 wchar_bytes=%zu min=%ld max=%ld compiler_min=%ld compiler_max=%ld PASS=%d\n",
             sizeof(wchar_t),(long)WCHAR_MIN,(long)WCHAR_MAX,(long)__WCHAR_MIN__,(long)__WCHAR_MAX__,ok);
      return !ok;
    }
#endif
  return 1;
}
