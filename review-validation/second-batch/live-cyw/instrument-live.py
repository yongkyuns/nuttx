"""Instrument only the disposable source tree, preserving either draft's logic."""
from pathlib import Path
import sys

root=Path(sys.argv[1])
driver=root/"drivers/wireless/ieee80211/bcm43xxx"
path=driver/"bcmf_gspi_f2_frame.c"
text=path.read_text()
text=text.replace('#include <string.h>', '#include <string.h>\n#include "review-probe.h"', 1)
begin=text.index("int bcmf_gspi_read_f2_frame(")
end=text.index("\n}\n",begin)
s=text[begin:end]
def one(old,new):
    global s
    assert s.count(old)==1,old
    s=s.replace(old,new,1)
one("  uint16_t                    checksum;","  uint16_t                    checksum;\n  bool review_credit = false;\n  bool review_bad = false;\n\n  review_probe_inc(RX_CALLS);\n  if (frame_length == sizeof(f2_frame_header_t))\n    {\n      review_probe_inc(RX_HEADER_LENGTH);\n    }")
one("      return -EINVAL;\n    }\n\n  iframe =","      if (frame_length == sizeof(f2_frame_header_t))\n        {\n          review_probe_inc(RX_HEADER_REJECTED);\n        }\n      return -EINVAL;\n    }\n\n  iframe =")
one("      wlinfo(\"fail alloc\\n\");","      review_probe_inc(RX_ALLOC_FAIL);\n      wlinfo(\"fail alloc\\n\");")
one("      wlerr(\"Checksum failed:","      review_bad = true;\n      review_probe_inc(RX_BAD_HEADER);\n      wlerr(\"Checksum failed:")
one("      /* Flow control update packet with no data */","      /* Flow control update packet with no data */\n\n      review_credit = true;\n      review_probe_inc(RX_CREDIT);\n      if (frame_length > FC_UPDATE_PKT_LENGTH)\n        {\n          review_probe_inc(RX_CREDIT_PADDED);\n        }")
one("  bcmf_interface_free_frame(priv, iframe);","  bcmf_interface_free_frame(priv, iframe);\n  if (review_credit)\n    {\n      review_probe_inc(RX_CREDIT_RELEASED);\n    }\n  if (review_bad)\n    {\n      review_probe_inc(RX_BAD_RELEASED);\n    }")
path.write_text(text[:begin]+s+text[end:])

path=driver/"bcmf_interface.c"
text=path.read_text()
text=text.replace('#include "bcmf_interface.h"', '#include "bcmf_interface.h"\n#include "review-probe.h"',1)
assert 'review-probe.h' in text
begin=text.index("void bcmf_initialize_interface_frames(")
text=text[:begin]+text[begin:].replace("  list_initialize(&free_interface_frames);","  review_probe_inc(POOL_INIT);\n  list_initialize(&free_interface_frames);",1)
begin=text.index("void bcmf_interface_free_frame(")
text=text[:begin]+text[begin:].replace("  list_add_head(&free_interface_frames, &iframe->list_entry);","  list_add_head(&free_interface_frames, &iframe->list_entry);\n  review_probe_inc(POOL_FREE);",1)
begin=text.index("*bcmf_interface_allocate_frame(")
text=text[:begin]+text[begin:].replace("              nxmutex_unlock(&ibus->queue_lock);\n              break;","              review_probe_inc(POOL_ALLOC);\n              nxmutex_unlock(&ibus->queue_lock);\n              break;",1)
begin=text.index("*bcmf_interface_allocate_frame(")
text=text[:begin]+text[begin:].replace("          wlinfo(\"No avail buffer\\n\");","          review_probe_inc(tx ? POOL_TX_FAIL : POOL_RX_FAIL);\n          wlinfo(\"No avail buffer\\n\");",1)
path.write_text(text)
