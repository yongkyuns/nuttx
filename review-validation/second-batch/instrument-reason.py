"""Instrument the private qualification copy, never the review patch."""
from pathlib import Path
import sys

root=Path(sys.argv[1]);app=Path(sys.argv[2])
header=(root/"wireless/bluetooth/bt_conn.h").read_text()
(app/"reason-config.h").write_text("#define HAVE_DISCONNECT_REASON "+str(int("uint8_t disconn_reason;" in header))+"\n")
path=root/"wireless/bluetooth/bt_hcicore.c"
text=path.read_text()
start=text.index("static void hci_disconn_complete(")
end=text.index("\n}\n",start)
section=text[start:end]
marker="  bt_l2cap_disconnected(conn);"
assert section.count(marker)==1 and "review_hci_reason" not in section
section=section.replace(marker,"  extern void review_hci_reason(uint8_t reason);\n  review_hci_reason(evt->reason);\n"+marker)
path.write_text(text[:start]+section+text[end:])
