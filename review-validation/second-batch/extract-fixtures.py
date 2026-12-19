"""Extract the actual BCMF RX function/header for the native test fixture."""
from pathlib import Path
import re
import sys


def function(text, name):
    pattern=r"^(?:static )?(?:int|uint8_t|void)\s+"+re.escape(name)+r"\([^;]*?\)\s*\n\{"
    begin=re.search(pattern,text,re.M).start()
    end=text.index("\n}\n",begin)+3
    return text[begin:end]


def extract_gspi(root, dest):
    text=(root/"drivers/wireless/ieee80211/bcm43xxx/bcmf_gspi_f2_frame.c").read_text()
    begin=text.index("begin_packed_struct struct f2_frame_header_s")
    end=text.index("\n/****************************************************************************",begin)
    (dest/"bcmf-gspi-header.h").write_text(text[begin:end])
    (dest/"bcmf-gspi-functions.h").write_text(function(text,"process_f2_frame_header")+
                                            function(text,"bcmf_gspi_read_f2_frame"))


if __name__=="__main__":
    extract_gspi(Path(sys.argv[1]),Path(sys.argv[2]))
