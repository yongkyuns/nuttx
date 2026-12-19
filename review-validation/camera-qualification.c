/* Test-only M5Stack CoreS3 GC0308 scalar control qualification.
 * Actual camera sensor and I2C bus; capture data callbacks are idle because
 * the test exercises scalar controls only, and never requests a video frame.
 */
#include <nuttx/config.h>
#include <nuttx/i2c/i2c_master.h>
#include <nuttx/video/gc0308.h>
#include <nuttx/video/imgdata.h>
#include <nuttx/video/imgsensor.h>
#include <nuttx/video/v4l2_cap.h>
#include <nuttx/video/video.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include "esp32s3_i2c.h"

#define EXPANDER 0x58
#define SENSOR 0x21
#define CAMERA_RESET 1 /* AW9523 P1_0 */
#define MIRROR_REGISTER 0x14

static int read_reg(struct i2c_master_s *i2c, uint8_t addr,
                    uint8_t reg, uint8_t *value)
{
  struct i2c_config_s config={.frequency=100000,.address=addr,.addrlen=7};
  return i2c_writeread(i2c,&config,&reg,1,value,1);
}

static int write_reg(struct i2c_master_s *i2c, uint8_t addr,
                     uint8_t reg, uint8_t value)
{
  struct i2c_config_s config={.frequency=100000,.address=addr,.addrlen=7};
  uint8_t bytes[2]={reg,value};
  return i2c_write(i2c,&config,bytes,sizeof(bytes));
}

static int reset_bit(struct i2c_master_s *i2c,uint8_t reg,bool set)
{
  uint8_t value;
  int ret=read_reg(i2c,EXPANDER,reg,&value);
  if (ret<0) return ret;
  value=set?value|CAMERA_RESET:value&~CAMERA_RESET;
  return write_reg(i2c,EXPANDER,reg,value);
}

static const struct imgsensor_ops_s *native_ops;
static struct imgsensor_ops_s measured_ops;
static unsigned get_size,set_size;

static int measured_get(struct imgsensor_s *sensor,uint32_t id,uint32_t size,
                        imgsensor_value_t *value)
{
  if (id==V4L2_CID_HFLIP) get_size=size;
  return native_ops->get_value(sensor,id,size,value);
}

static int measured_set(struct imgsensor_s *sensor,uint32_t id,uint32_t size,
                        imgsensor_value_t value)
{
  if (id==V4L2_CID_HFLIP) set_size=size;
  return native_ops->set_value(sensor,id,size,value);
}

static int idle_data(struct imgdata_s *data) { return 0; }
static const struct imgdata_ops_s data_ops={.init=idle_data,.uninit=idle_data};
static struct imgdata_s data={.ops=&data_ops};

int real_camera_test(void)
{
  struct i2c_master_s *i2c=esp32s3_i2cbus_initialize(0);
  if (i2c==NULL) { printf("PR8_CAMERA I2C initialization failed\n"); return 1; }

  /* Change only the documented camera reset pin; preserve all other bits. */
  int ret=reset_bit(i2c,0x03,false);
  if (ret>=0) ret=reset_bit(i2c,0x13,true);
  if (ret>=0) ret=reset_bit(i2c,0x05,false);
  if (ret>=0) { usleep(10000); ret=reset_bit(i2c,0x03,true); }
  if (ret<0) { printf("PR8_CAMERA reset=%d\n",ret); return 1; }
  usleep(120000);
  uint8_t id=0;
  ret=write_reg(i2c,SENSOR,0xfe,0);
  if (ret>=0) ret=read_reg(i2c,SENSOR,0x00,&id);
  printf("PR8_CAMERA chip_id=0x%02x status=%d\n",id,ret);
  if (ret<0 || id!=0x9b) return 1;

  struct imgsensor_s *sensor=gc0308_initialize(i2c,320,240);
  if (sensor==NULL) { printf("PR8_CAMERA sensor initialization failed\n"); return 1; }
  native_ops=sensor->ops;
  measured_ops=*native_ops;
  measured_ops.get_value=measured_get;
  measured_ops.set_value=measured_set;
  sensor->ops=&measured_ops;
  struct imgsensor_s *sensors[]={sensor};
  ret=capture_register("/dev/physical-camera",&data,sensors,1);
  printf("PR8_CAMERA register=%d\n",ret);
  if (ret<0) return 1;
  int fd=open("/dev/physical-camera",O_RDWR);
  if (fd<0) { printf("PR8_CAMERA open_errno=%d\n",errno); return 1; }
  struct v4l2_control ctrl={.id=V4L2_CID_HFLIP};
  int g=ioctl(fd,VIDIOC_G_CTRL,(unsigned long)(uintptr_t)&ctrl);
  unsigned first_size=get_size;
  int before=ctrl.value;
  int requested=!before;
  ctrl.value=requested;
  int s=ioctl(fd,VIDIOC_S_CTRL,(unsigned long)(uintptr_t)&ctrl);
  unsigned write_size=set_size;
  /* The physical sensor applies the control on a subsequent frame. */
  usleep(50000);
  uint8_t reg=0;
  int wire=read_reg(i2c,SENSOR,MIRROR_REGISTER,&reg);
  int g2=ioctl(fd,VIDIOC_G_CTRL,(unsigned long)(uintptr_t)&ctrl);
  unsigned reread_size=get_size;
  int after=ctrl.value;
  ctrl.id=V4L2_CID_BRIGHTNESS;
  int err=ioctl(fd,VIDIOC_G_CTRL,(unsigned long)(uintptr_t)&ctrl);
  int error=errno;
  ctrl.id=V4L2_CID_HFLIP;
  ctrl.value=before;
  int restored=ioctl(fd,VIDIOC_S_CTRL,(unsigned long)(uintptr_t)&ctrl);
  usleep(50000);
  uint8_t restored_reg=0;
  int restored_wire=read_reg(i2c,SENSOR,MIRROR_REGISTER,&restored_reg);
  printf("PR8_CAMERA get=%d size=%u value=%d set=%d size=%u requested=%d physical_register_status=%d mirror_bit=%d reread=%d size=%u value=%d unsupported=%d errno=%d restore=%d restored_register_status=%d restored_mirror_bit=%d\n",
         g,first_size,before,s,write_size,requested,wire,reg&1,g2,reread_size,
         after,err,error,restored,restored_wire,restored_reg&1);
  close(fd);
  capture_unregister("/dev/physical-camera");
  return !(g==0 && first_size==4 && s==0 && write_size==4 && wire==0 &&
           (reg&1)==requested && g2==0 && reread_size==4 && after==requested &&
           err==-1 && error==ENOTTY && restored==0 && restored_wire==0 &&
           (restored_reg&1)==before);
}
