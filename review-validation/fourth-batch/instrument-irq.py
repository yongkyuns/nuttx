"""Test actual RP2350 GPIO IRQ enable state before normal radio startup."""
from pathlib import Path
import sys

path = Path(sys.argv[1]) / 'arch/arm/src/rp23xx/rp23xx_cyw43439.c'
text = path.read_text()
# Keep transfer start/end bound to the actual implementation in each image.
transfer_start = 'my_transfer_irq(gspi, true)' if 'static void my_transfer_irq(' in text else 'my_interrupt_enable(gspi, false)'
transfer_end = 'my_transfer_irq(gspi, false)' if 'static void my_transfer_irq(' in text else 'my_interrupt_enable(gspi, true)'
fixture = """
/* Test-only probe. The radio remains powered off, and the ordinary driver
 * installs its own handler after this bounded register-state check.
 */

char review_irq_a[9];
char review_irq_b[7];
int review_irq_attach_result;

static int review_irq_handler(int irq, void *context, void *arg)
{
  return 0;
}

static char review_irq_bit(uint8_t pin)
{
  uint32_t enables = getreg32(RP23XX_IO_BANK0_PROC_INTE(pin, 0));
  return (enables & (0xfu << ((pin % 8) * 4))) ? '1' : '0';
}

static void review_irq_test(gspi_dev_t *gspi)
{
  rp23xx_gspi_t *io = gspi->io_dev;
  uint8_t pin = io->gpio_intr;

  rp23xx_gpio_init(pin);
  review_irq_attach_result =
    rp23xx_gpio_irq_attach(pin, RP23XX_GPIO_INTR_EDGE_HIGH,
                          review_irq_handler, NULL);
  if (review_irq_attach_result < 0)
    {
      return;
    }

  /* Balanced requests leave the stock nesting counter at its initial value.
   * The patched path leaves both the requested enable and transfer state off.
   */

  my_interrupt_enable(gspi, true);
  review_irq_a[0] = review_irq_bit(pin);
  my_interrupt_enable(gspi, true);
  review_irq_a[1] = review_irq_bit(pin);
  TRANSFER_START;
  review_irq_a[2] = review_irq_bit(pin);
  my_interrupt_enable(gspi, false);
  review_irq_a[3] = review_irq_bit(pin);
  TRANSFER_END;
  review_irq_a[4] = review_irq_bit(pin);
  my_interrupt_enable(gspi, true);
  review_irq_a[5] = review_irq_bit(pin);
  my_interrupt_enable(gspi, false);
  review_irq_a[6] = review_irq_bit(pin);
  my_interrupt_enable(gspi, false);
  review_irq_a[7] = review_irq_bit(pin);

  my_interrupt_enable(gspi, true);
  review_irq_b[0] = review_irq_bit(pin);
  TRANSFER_START;
  review_irq_b[1] = review_irq_bit(pin);
  my_interrupt_enable(gspi, true);
  review_irq_b[2] = review_irq_bit(pin);
  TRANSFER_END;
  review_irq_b[3] = review_irq_bit(pin);
  my_interrupt_enable(gspi, false);
  review_irq_b[4] = review_irq_bit(pin);
  my_interrupt_enable(gspi, false);
  review_irq_b[5] = review_irq_bit(pin);

  rp23xx_gpio_disable_irq(pin);
  rp23xx_gpio_irq_attach(pin, RP23XX_GPIO_INTR_EDGE_HIGH, NULL, NULL);
}

"""
fixture = fixture.replace('TRANSFER_START', transfer_start).replace('TRANSFER_END', transfer_end)
marker = '/****************************************************************************\n * Name: my_deinit'
assert text.count(marker) == 1
text = text.replace(marker, fixture + marker, 1)
call = '  err = bcmf_gspi_initialize(gspi);'
assert text.count(call) == 1
text = text.replace(call, '  review_irq_test(gspi);\n\n' + call, 1)
path.write_text(text)
