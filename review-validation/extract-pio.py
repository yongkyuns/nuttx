"""Extract the current production counter setup and instruction words for target testing."""
from pathlib import Path
import sys
source=Path(sys.argv[1]).read_text()
destination=Path(sys.argv[2])
begin=source.index("  bit_length =",source.index("static int my_read("))
stop="  rp23xx_pio_sm_put(rp_io->pio, rp_io->pio_sm, bit_length);"
end=source.index(stop,begin)+len(stop)
(destination/"cyw43439-pio-count-setup.h").write_text(source[begin:end]+"\n")
begin=source.index("static const uint16_t cyw_program_instructions[]")
end=source.index("\n};",begin)+3
(destination/"cyw43439-pio-program.h").write_text(source[begin:end]+"\n")
