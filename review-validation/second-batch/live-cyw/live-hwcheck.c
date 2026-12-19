/* Test-only real-driver counters and bounded ordinary UDP traffic. */
#include <nuttx/config.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>
#include "review-probe.h"

static atomic_uint counters[REVIEW_COUNTERS];

void review_probe_inc(unsigned counter)
{
  atomic_fetch_add_explicit(&counters[counter],1,memory_order_relaxed);
}

static void report(void)
{
  unsigned count[REVIEW_COUNTERS];
  for (unsigned i=0;i<REVIEW_COUNTERS;i++)
    count[i]=atomic_load_explicit(&counters[i],memory_order_relaxed);
  printf("CYW_RX calls=%u header_length=%u header_rejected=%u credit=%u padded=%u credit_freed=%u bad=%u bad_freed=%u rx_alloc_fail=%u\n",
         count[RX_CALLS],count[RX_HEADER_LENGTH],count[RX_HEADER_REJECTED],
         count[RX_CREDIT],count[RX_CREDIT_PADDED],count[RX_CREDIT_RELEASED],
         count[RX_BAD_HEADER],count[RX_BAD_RELEASED],count[RX_ALLOC_FAIL]);
  printf("CYW_POOL capacity=%u inits=%u alloc=%u free=%u outstanding=%ld rx_fail=%u tx_fail=%u\n",
         CONFIG_IEEE80211_BROADCOM_FRAME_POOL_SIZE,count[POOL_INIT],
         count[POOL_ALLOC],count[POOL_FREE],(long)count[POOL_ALLOC]-(long)count[POOL_FREE],
         count[POOL_RX_FAIL],count[POOL_TX_FAIL]);
}

static int send_udp(int argc,char **argv)
{
  if (argc!=6 && argc!=7) return 1;
  unsigned delay=argc==7?strtoul(argv[6],NULL,10):10000;
  if(delay>100000) return 1;
  unsigned port=strtoul(argv[3],NULL,10),count=strtoul(argv[4],NULL,10),
           size=strtoul(argv[5],NULL,10);
  if (port==0 || port>65535 || count==0 || count>2000 || size<4 || size>1200)
    return 1;
  struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons(port)};
  if (inet_pton(AF_INET,argv[2],&address.sin_addr)!=1) return 1;
  int fd=socket(AF_INET,SOCK_DGRAM,0);
  if (fd<0) return 1;
  struct timeval timeout={.tv_usec=250000};
  if (setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout))<0)
    { close(fd);return 1; }
  uint8_t payload[1200];
  memset(payload,0x5a,sizeof(payload));
  unsigned sent=0,failures=0,consecutive=0,attempted=0;
  struct timespec start,now;
  clock_gettime(CLOCK_MONOTONIC,&start);
  for (unsigned i=0;i<count;i++)
    {
      uint32_t n=htonl(i);
      memcpy(payload,&n,sizeof(n));
      ssize_t result=sendto(fd,payload,size,0,(struct sockaddr *)&address,sizeof(address));
      attempted++;
      if(result==size){sent++;consecutive=0;}
      else{failures++;consecutive++;}
      if(consecutive>=8)break;
      clock_gettime(CLOCK_MONOTONIC,&now);
      if(now.tv_sec-start.tv_sec>=45)break;
      if(delay) usleep(delay);
    }
  close(fd);
  printf("CYW_UDP offered=%u attempted=%u sent=%u failed=%u bytes=%u\n",
         count,attempted,sent,failures,size);
  return !(sent==count);
}

int main(int argc,char **argv)
{
  if(argc==2 && strcmp(argv[1],"stats")==0){report();return 0;}
  if(argc>=2 && strcmp(argv[1],"send")==0)return send_udp(argc,argv);
  return 1;
}
