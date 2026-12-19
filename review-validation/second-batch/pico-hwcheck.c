/* Native Pico test application for the two BCMF changes. */
#include <nuttx/config.h>
#include <nuttx/wireless/wireless.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
extern int gspi_fixture(void);

static int encoding_test(void)
{
  int fd=socket(AF_INET,SOCK_DGRAM,0);
  if (fd<0) return 1;
  struct iwreq req={0};
  struct iw_encode_ext *ext=calloc(1,sizeof(*ext)+8);
  if (!ext) { close(fd); return 1; }
  strlcpy(req.ifr_name,"wlan0",sizeof(req.ifr_name));
  req.u.encoding.pointer=(caddr_t)ext;
  req.u.encoding.length=sizeof(*ext)+8;
  ext->alg=IW_ENCODE_ALG_CCMP;
  ext->key_len=8;
  /* Stage a fixed local test key; no association is requested in this test. */
  memcpy(ext->key,"test-key",8);
  int stage=ioctl(fd,SIOCSIWENCODEEXT,(unsigned long)(uintptr_t)&req);
  ext->alg=IW_ENCODE_ALG_NONE;
  ext->key_len=0;
  req.u.encoding.length=sizeof(*ext);
  req.u.encoding.flags=IW_ENCODE_DISABLED;
  int clear=ioctl(fd,SIOCSIWENCODEEXT,(unsigned long)(uintptr_t)&req);
  int error=clear<0?errno:0;
  req.u.encoding.flags=0;
  int invalid=ioctl(fd,SIOCSIWENCODEEXT,(unsigned long)(uintptr_t)&req);
  int invalid_error=invalid<0?errno:0;
  printf("ENCODING_IOCTL stage=%d clear=%d error=%d implicit_none=%d error=%d\n",stage,clear,error,invalid,invalid_error);
  free(ext);close(fd);
  return !(stage==0 && clear==0 && invalid==-1 && invalid_error==EINVAL);
}

int main(int argc,char **argv)
{
  if (argc!=2) return 1;
  if (strcmp(argv[1],"encoding")==0) return encoding_test();
  if (strcmp(argv[1],"gspi")==0) return gspi_fixture();
  return 1;
}
