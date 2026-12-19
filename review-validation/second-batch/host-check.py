"""Exercise each second-wave fix separately against its original source."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess as sp
import sys
import tempfile

KIT=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location("extract",KIT/"extract-fixtures.py")
extract=importlib.util.module_from_spec(spec);spec.loader.exec_module(extract)


def blob(data):
    return hashlib.sha1(b"blob "+str(len(data)).encode()+b"\0"+data).hexdigest()


def generate(name,root,dest,upstream):
    if name=="bcmf-disabled-encoding":
        text=(root/"drivers/wireless/ieee80211/bcm43xxx/bcmf_driver.c").read_text()
        (dest/"bcmf-function.h").write_text(extract.function(text,"bcmf_wl_set_encode_ext"))
        return KIT/"encoding-fixture.c"
    if name=="bcmf-gspi-rx-ownership":
        extract.extract_gspi(root,dest)
        return KIT/"gspi-fixture.c"
    if name=="bluetooth-write-command":
        text=(root/"wireless/bluetooth/bt_att.c").read_text()
        header=(upstream/"wireless/bluetooth/bt_att.h").read_text()
        definitions="\n".join(re.search(r"begin_packed_struct struct "+tag+r"\s*\{.*?end_packed_struct;",header,re.S)[0] for tag in ("bt_att_write_req_s","bt_att_write_cmd_s"))
        (dest/"att-native.h").write_text(definitions+"\n"+extract.function(text,"att_write_req")+extract.function(text,"att_write_cmd"))
        return KIT/"att-fixture.c"
    if name=="bluetooth-disconnect-reason":
        text=(root/"wireless/bluetooth/bt_hcicore.c").read_text()
        header=(upstream/"include/nuttx/wireless/bluetooth/bt_hci.h").read_text()
        event=re.search(r"begin_packed_struct struct bt_hci_evt_disconn_complete_s\s*\{.*?end_packed_struct;",header,re.S)[0]
        (dest/"disconnect-native.h").write_text(event+"\n"+extract.function(text,"hci_disconn_complete"))
        return KIT/"disconnect-fixture.c"
    raise ValueError(name)


def archive_test(root,dest):
    member=dest/"member.c";main=dest/"main.c"
    main.write_text('#include <stdio.h>\nint value(void); int main(void) { printf("%d\\n",value()); return 0; }\n')
    for value in (7,11):
        member.write_text(f"int value(void) {{ return {value}; }}\n")
        sp.run(["cc","-c","member.c","-o","member.o"],cwd=dest,check=True)
        sp.run(["bash",str(root/"tools/macar-qcs.sh"),"libtest.a","member.o"],cwd=dest,check=True)
    members=sp.check_output(["ar","t","libtest.a"],cwd=dest,text=True).splitlines()
    sp.run(["cc","main.c","libtest.a","-o","test"],cwd=dest,check=True)
    value=int(sp.check_output([str(dest/"test")],cwd=dest,text=True))
    print(f"MAC_ARCHIVE members={members.count('member.o')} linked_value={value}")
    return 0 if members.count("member.o")==1 and value==11 else 1


def run(upstream,case):
    name=case["slug"]
    with tempfile.TemporaryDirectory(prefix="nuttx-second-host-") as td:
        root=Path(td)
        for label in ("stock","patched"):
            tree=root/label;tree.mkdir()
            for file in case["files"]:
                path=file["path"];data=(upstream/path).read_bytes()
                assert blob(data)==file["before_sha"],f"{name}: incorrect receiving source"
                dest=tree/path;dest.parent.mkdir(parents=True,exist_ok=True);dest.write_bytes(data)
            if label=="patched":
                sp.run(["git","apply",str(KIT/"patches/nuttx"/(name+".patch"))],cwd=tree,
                       env={**os.environ,"GIT_CEILING_DIRECTORIES":str(root)},check=True)
                for file in case["files"]:
                    assert blob((tree/file["path"]).read_bytes())==file["after_sha"]
            print(name,label,flush=True)
            dest=root/("test-"+label);dest.mkdir()
            if name=="sim-macos-archive-replace":
                if sys.platform!="darwin":raise RuntimeError("The archive test requires macOS")
                status=archive_test(tree,dest)
            else:
                fixture=generate(name,tree,dest,upstream)
                binary=dest/"test"
                sp.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-Wno-sign-compare",
                        "-fsanitize=address,undefined","-fno-sanitize-recover=all",
                        "-I",str(dest),str(fixture),"-o",str(binary)],check=True)
                status=sp.run([str(binary)],check=False,timeout=20).returncode
            assert status==(1 if label=="stock" else 0),(label,status)
    print(name,"matched before/after PASS",flush=True)


if __name__=="__main__":
    upstream=Path(sys.argv[1]).resolve()
    cases=json.loads((KIT/"cases.json").read_text())
    selected=[case for case in cases if len(sys.argv)==2 or case["slug"]==sys.argv[2]]
    if not selected or len(sys.argv)>3:raise SystemExit("Specify the unpatched NuttX tree and optionally a case slug.")
    for case in selected:run(upstream,case)
