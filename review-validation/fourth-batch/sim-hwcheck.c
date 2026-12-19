/* Native simulator test application for a dynamically allocated UART PTY. */
#include <nuttx/config.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

int main(int argc, char **argv)
{
  int fd = open("/dev/ttyNXRSReview", O_RDWR | O_NONBLOCK);
  if (fd < 0)
    {
      printf("SIM_PTY open_errno=%d\n", errno);
      return 1;
    }

  struct termios tty;
  if (tcgetattr(fd, &tty) == 0)
    {
      tty.c_iflag = 0;
      tty.c_oflag = 0;
      tty.c_lflag = 0;
      tty.c_cc[VMIN] = 1;
      tty.c_cc[VTIME] = 0;
      tcsetattr(fd, TCSANOW, &tty);
    }

  const uint8_t expected[] = {0x11, 0x42, 0x58, 0xa5};
  const uint8_t reply[] = {0x5a, 0x04, 0x03, 0x02};
  uint8_t input[sizeof(expected)];
  size_t count = 0;

  /* The host waits for the real PTY announcement before sending bytes. */

  for (unsigned attempt = 0; attempt < 4 && count < sizeof(input); attempt++)
    {
      struct pollfd pfd = {.fd = fd, .events = POLLIN};
      if (poll(&pfd, 1, 1500) != 1 || !(pfd.revents & POLLIN))
        {
          break;
        }

      ssize_t n = read(fd, input + count, sizeof(input) - count);
      if (n <= 0) break;
      count += (size_t)n;
    }

  bool valid = count == sizeof(input) && memcmp(input, expected, count) == 0;
  ssize_t sent = valid ? write(fd, reply, sizeof(reply)) : -1;
  printf("SIM_PTY received=%u valid=%u sent=%ld\n",
         (unsigned)count, (unsigned)valid, (long)sent);
  close(fd);
  return !(valid && sent == sizeof(reply));
}
