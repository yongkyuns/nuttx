/* Test-only application for native Pico 2 W review. */
#include <nuttx/config.h>
#include <nuttx/video/v4l2_cap.h>
#include <nuttx/video/imgdata.h>
#include <nuttx/video/imgsensor.h>
#include <nuttx/video/video.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

extern char review_irq_a[9];
extern char review_irq_b[7];
extern int review_irq_attach_result;

static bool sensor_active;
static bool data_active;
static bool fail_sensor;
static bool fail_data;
static unsigned sensor_inits;
static unsigned sensor_uninits;
static unsigned data_inits;
static unsigned data_uninits;

static bool sensor_available(struct imgsensor_s *sensor)
{
  return true;
}

static int sensor_init(struct imgsensor_s *sensor)
{
  sensor_inits++;
  if (fail_sensor) return -EIO;
  if (sensor_active) return -EBUSY;
  sensor_active = true;
  return 0;
}

static int sensor_uninit(struct imgsensor_s *sensor)
{
  sensor_uninits++;
  sensor_active = false;
  return 0;
}

static int data_init(struct imgdata_s *data)
{
  data_inits++;
  if (fail_data) return -EIO;
  if (data_active) return -EBUSY;
  data_active = true;
  return 0;
}

static int data_uninit(struct imgdata_s *data)
{
  data_uninits++;
  data_active = false;
  return 0;
}

static const struct imgsensor_ops_s sensor_ops =
{
  .is_available = sensor_available,
  .init = sensor_init,
  .uninit = sensor_uninit
};

static const struct imgdata_ops_s data_ops =
{
  .init = data_init,
  .uninit = data_uninit
};

static struct imgsensor_s sensor = {.ops = &sensor_ops};
static struct imgdata_s data = {.ops = &data_ops};
static struct imgsensor_s *sensors[] = {&sensor};

static int video_test(void)
{
  const char *path = "/dev/wave4video";
  int ret = capture_register(path, &data, sensors, 1);
  if (ret < 0)
    {
      printf("VIDEO register=%d\n", ret);
      return 1;
    }

  fail_sensor = true;
  int fd = open(path, O_RDWR);
  int error = fd < 0 ? errno : 0;
  bool sensor_failure = fd < 0 && error == ENODEV &&
                        sensor_inits == 1 && data_inits == 0 &&
                        sensor_uninits == 0 && !sensor_active;
  printf("VIDEO sensor_failure fd_negative=%u errno=%d data_init=%u pass=%u\n",
         (unsigned)(fd < 0), error, data_inits, (unsigned)sensor_failure);
  if (fd >= 0) close(fd);

  fail_sensor = false;
  fail_data = true;
  fd = open(path, O_RDWR);
  error = fd < 0 ? errno : 0;
  bool rolled_back = fd < 0 && error == EIO &&
                     data_inits == 1 && sensor_uninits == 1 &&
                     !sensor_active && !data_active;
  printf("VIDEO data_failure fd_negative=%u errno=%d sensor_uninit=%u active=%u pass=%u\n",
         (unsigned)(fd < 0), error, sensor_uninits,
         (unsigned)sensor_active, (unsigned)rolled_back);
  if (fd >= 0) close(fd);

  fail_data = false;
  fd = open(path, O_RDWR);
  error = fd < 0 ? errno : 0;
  bool retry = fd >= 0;
  printf("VIDEO retry opened=%u errno=%d\n", (unsigned)retry, error);
  if (fd >= 0) close(fd);
  if (sensor_active)
    {
      /* Restore the deliberately emulated lower half before the independent
       * successful first-open/last-close control on the stock image.
       */
      sensor_uninit(&sensor);
      printf("VIDEO fixture_cleanup=1\n");
    }

  unsigned si = sensor_inits, di = data_inits;
  unsigned su = sensor_uninits, du = data_uninits;
  int a = open(path, O_RDWR);
  int b = open(path, O_RDWR);
  if (a >= 0) close(a);
  bool held = sensor_active && data_active;
  if (b >= 0) close(b);
  bool normal = a >= 0 && b >= 0 && held &&
                !sensor_active && !data_active &&
                sensor_inits == si + 1 && data_inits == di + 1 &&
                sensor_uninits == su + 1 && data_uninits == du + 1;
  printf("VIDEO normal_two_opens held=%u final_released=%u pass=%u\n",
         (unsigned)held, (unsigned)(!sensor_active && !data_active),
         (unsigned)normal);
  capture_unregister(path);
  return !(sensor_failure && rolled_back && retry && normal);
}

int main(int argc, char **argv)
{
  if (argc != 2) return 1;
  if (strcmp(argv[1], "irq") == 0)
    {
      bool ok = review_irq_attach_result == 0 &&
                strcmp(review_irq_a, "11000100") == 0 &&
                strcmp(review_irq_b, "100100") == 0;
      printf("CYW_IRQ attach=%d repeated_enable=%s enable_during_transfer=%s pass=%u\n",
             review_irq_attach_result, review_irq_a, review_irq_b, (unsigned)ok);
      return !ok;
    }

  if (strcmp(argv[1], "video") == 0) return video_test();
  return 1;
}
