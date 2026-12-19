/* Test-only application for native Pico 2 W before/after comparison. */
#include <nuttx/config.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

extern int review_cyw_errno;
extern int review_cyw_null;

static int udp(bool local, unsigned port)
{
  int receiver = socket(AF_INET, SOCK_DGRAM, 0);
  int sender = -1;
  int failed = 1;
  struct timeval timeout = {.tv_usec = 350000};
  struct sockaddr_in dest = {.sin_family = AF_INET,
                             .sin_port = htons(port),
                             .sin_addr.s_addr = htonl(local ? INADDR_LOOPBACK : INADDR_ANY)};
  socklen_t len = sizeof(dest);
  if (receiver < 0 ||
      setsockopt(receiver, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) < 0 ||
      bind(receiver, (struct sockaddr *)&dest, sizeof(dest)) < 0 ||
      getsockname(receiver, (struct sockaddr *)&dest, &len) < 0)
    {
      goto out;
    }

  if (local)
    {
      sender = socket(AF_INET, SOCK_DGRAM, 0);
      if (sender < 0)
        {
          goto out;
        }
    }

  unsigned passes = 0;
  const char *names[] = {"zero-blocking", "data-blocking", "zero-nonblocking", "empty-nonblocking"};
  unsigned expected[] = {0, 1, 0, 0};
  for (unsigned round = 0; round < 3; round++)
    {
      for (unsigned test = 0; test < 4; test++)
        {
          const uint8_t value = 0x5a;
          printf("UDP_READY round=%u case=%s\n", round + 1, names[test]);
          fflush(stdout);
          int ready = 0;
          if (test != 3)
            {
              if (local &&
                  sendto(sender, &value, expected[test], 0,
                         (struct sockaddr *)&dest, sizeof(dest)) != expected[test])
                {
                  printf("UDP_SEND failed errno=%d\n", errno);
                  continue;
                }

              struct pollfd pfd = {.fd = receiver, .events = POLLIN};
              ready = poll(&pfd, 1, 1500);
              if (ready != 1 || !(pfd.revents & POLLIN))
                {
                  printf("UDP_RESULT case=%s poll=%d failed\n", names[test], ready);
                  continue;
                }
            }

          struct sockaddr_in peer = {0};
          socklen_t peerlen = sizeof(peer);
          uint8_t data = 0;
          struct timespec start;
          struct timespec end;
          clock_gettime(CLOCK_MONOTONIC, &start);
          ssize_t result = recvfrom(receiver, &data, sizeof(data),
                                    test >= 2 ? MSG_DONTWAIT : 0,
                                    (struct sockaddr *)&peer, &peerlen);
          int error = result < 0 ? errno : 0;
          clock_gettime(CLOCK_MONOTONIC, &end);
          long elapsed = (end.tv_sec - start.tv_sec) * 1000L +
                         (end.tv_nsec - start.tv_nsec) / 1000000L;
          bool valid = test == 3 ? result < 0 && (error == EAGAIN || error == EWOULDBLOCK)
                                : result == expected[test] && peerlen == sizeof(peer) &&
                                  peer.sin_family == AF_INET && peer.sin_port != 0 &&
                                  (test != 1 || data == value);
          passes += valid;
          printf("UDP_RESULT case=%s poll=%d ret=%ld errno=%d ms=%ld pass=%u\n",
                 names[test], ready, (long)result, error, elapsed, (unsigned)valid);
          fflush(stdout);
        }
    }

  printf("UDP_SUMMARY passed=%u/12\n", passes);
  failed = passes != 12;
out:
  if (sender >= 0) close(sender);
  if (receiver >= 0) close(receiver);
  return failed;
}

int main(int argc, char **argv)
{
  if (argc == 2 && strcmp(argv[1], "udp-local") == 0)
    {
      return udp(true, 0);
    }

  if (argc == 3 && strcmp(argv[1], "udp-peer") == 0)
    {
      unsigned port = strtoul(argv[2], NULL, 10);
      return port > 0 && port <= 65535 ? udp(false, port) : 1;
    }

  if (argc == 2 && strcmp(argv[1], "errno") == 0)
    {
      printf("CYW_SETUP null=%d errno=%d caller_result=%d\n",
             review_cyw_null, review_cyw_errno, -review_cyw_errno);
      return !(review_cyw_null && review_cyw_errno == EIO);
    }

  if (argc == 3 && strcmp(argv[1], "log") == 0)
    {
      int fd = open(CONFIG_RAMLOG_DEVPATH, O_WRONLY);
      if (fd < 0) return 1;
      ssize_t n = write(fd, argv[2], strlen(argv[2]));
      if (n >= 0) write(fd, "\n", 1);
      close(fd);
      return n != strlen(argv[2]);
    }

  return 1;
}
