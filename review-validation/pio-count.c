/* Temporary qualification: execute the CYW43439 RX loop on RP2350 silicon.
 * The input is held high by a GPIO pull-up. Autopush emits full words, then a
 * test-only explicit push returns the remaining ISR bits after the actual loop.
 */
#include <nuttx/config.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include "rp23xx_pio.h"
#include "rp23xx_pio_instructions.h"
#include "rp23xx_gpio.h"

#include "cyw43439-pio-program.h"

enum { gspi_f1_backplane = 1 };
struct io_s { unsigned pio; unsigned pio_sm; };

static unsigned measure(struct io_s *rp_io, unsigned off, unsigned function,
                        unsigned length, unsigned *samples, unsigned *tail)
{
  uint32_t bit_length;
  unsigned pio=rp_io->pio, sm=rp_io->pio_sm;
  rp23xx_pio_sm_config config=rp23xx_pio_get_default_sm_config();
  rp23xx_sm_config_set_wrap(&config,off,off+7);
  rp23xx_sm_config_set_in_shift(&config,false,true,32);
  rp23xx_sm_config_set_out_shift(&config,false,true,32);
  rp23xx_sm_config_set_sideset(&config,1,false,false);
  rp23xx_sm_config_set_sideset_pins(&config,3);
  rp23xx_sm_config_set_in_pins(&config,2);
  rp23xx_pio_sm_init(pio,sm,off+4,&config);

  /* This is extracted directly from the selected driver revision. */
#include "cyw43439-pio-count-setup.h"
  rp23xx_pio_sm_exec(pio,sm,pio_encode_out(pio_y,32));
  rp23xx_pio_sm_set_enabled(pio,sm,true);

  unsigned words=0, invalid=0;
  *samples=0;
  *tail=0;
  bool done=false;
  for (unsigned wait=0;wait<500;wait++)
    {
      while (!rp23xx_pio_sm_is_rx_fifo_empty(pio,sm))
        {
          uint32_t word=rp23xx_pio_sm_get(pio,sm);
          *samples+=__builtin_popcount(word);
          *tail=word;
          words++;
          if (word!=UINT32_MAX && word!=0 && word!=1) invalid++;
        }
      if (rp23xx_pio_sm_get_pc(pio,sm)==off+7 &&
          rp23xx_pio_sm_is_rx_fifo_empty(pio,sm))
        {
          done=true;
          break;
        }
      usleep(1000);
    }
  rp23xx_pio_sm_set_enabled(pio,sm,false);
  return !(done && words>0 && invalid==0 &&
           words==(32*((length+3)/4)+(function==gspi_f1_backplane?32:0))/32+1);
}

int main(int argc,char **argv)
{
  static const unsigned lengths[]={1,2,3,4,5,7,8,13,64,255,511,2048};
  uint16_t instructions[8];
  memcpy(instructions,cyw_program_instructions,sizeof(cyw_program_instructions));
  /* Add a tail push and terminal jump after the unmodified native read loop. */
  instructions[6]=pio_encode_push(false,true);
  instructions[7]=pio_encode_jmp(7);
  if (instructions[4]!=0x4001 || instructions[5]!=0x1084) return 1;
  const rp23xx_pio_program_t program={instructions,8,-1};
  struct io_s io={0};
  int sm=rp23xx_pio_claim_unused_sm(io.pio,false);
  if (sm<0 || !rp23xx_pio_can_add_program(io.pio,&program)) return 1;
  io.pio_sm=sm;
  unsigned off=rp23xx_pio_add_program(io.pio,&program);

  /* GP2 input only, internally pulled up. No radio or other pad is driven. */
  rp23xx_gpio_init(2);
  rp23xx_gpio_setdir(2,false);
  rp23xx_gpio_set_pulls(2,true,false);
  rp23xx_pio_gpio_init(io.pio,2);

  unsigned cases=0, exact=0, extra=0, invalid=0;
  for (unsigned function=0;function<3;function++)
    for (unsigned i=0;i<sizeof(lengths)/sizeof(lengths[0]);i++)
      {
        unsigned length=lengths[i],samples,tail;
        unsigned expected=32*((length+3)/4)+(function==gspi_f1_backplane?32:0);
        unsigned fail=measure(&io,off,function,length,&samples,&tail);
        printf("PIO_COUNT function=%u bytes=%u expected=%u measured=%u tail=0x%08x valid=%u\n",
               function,length,expected,samples,tail,!fail);
        cases++;
        invalid+=fail;
        exact+=!fail && samples==expected && tail==0;
        extra+=!fail && samples==expected+1 && tail==1;
      }
  rp23xx_pio_remove_program(io.pio,&program,off);
  rp23xx_pio_sm_unclaim(io.pio,io.pio_sm);
  printf("PIO_COUNT_SUMMARY cases=%u exact=%u extra=%u invalid=%u\n",
         cases,exact,extra,invalid);
  return !(cases==36 && invalid==0 && exact==36);
}
