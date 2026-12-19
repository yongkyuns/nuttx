"""Test-only one-shot initialization error before normal Pico radio bring-up."""
from pathlib import Path
import re
import sys
root = Path(sys.argv[1])
driver = root / "drivers/wireless/ieee80211/bcm43xxx/bcmf_gspi.c"
board = root / "boards/arm/rp23xx/raspberrypi-pico-2-w/src/rp23xx_bringup.c"
text = driver.read_text()
old = "int bcmf_gspi_initialize(FAR struct gspi_dev_s *gspi)\n{\n  int ret;\n  FAR struct bcmf_dev_s *priv;"
new = "bool review_fail_cyw_init;\n\n" + old + """

  if (review_fail_cyw_init)
    {
      review_fail_cyw_init = false;
      return -EIO;
    }"""
assert text.count(old) == 1
driver.write_text(text.replace(old, new))
text = board.read_text()
old = "gspi_dev_t *g_cyw43439 = NULL;"
new = old + """
extern bool review_fail_cyw_init;
int review_cyw_errno;
int review_cyw_null;
"""
assert text.count(old) == 1
text = text.replace(old, new)
old = "  g_cyw43439 = rp23xx_cyw_setup(GPIO_CYW43439_ON,"
# Match the actual board constants, rather than introducing a second pin map.
m = re.search(r"  g_cyw43439 = rp23xx_cyw_setup\((.*?)\);", text, re.S)
assert m
new = """  review_fail_cyw_init = true;
  gspi_dev_t *probe = rp23xx_cyw_setup(""" + m.group(1) + """);
  review_cyw_errno = errno;
  review_cyw_null = probe == NULL;
  if (!review_cyw_null)
    {
      return -EIO;
    }

""" + old
assert text.count(old) == 1
board.write_text(text.replace(old, new))
