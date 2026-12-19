"""Run the existing NXRS regressions against one pinned upstream fix at a time."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

KIT = Path(__file__).resolve().parent
NXRS_REV = "51ca76026a5fcfb59a76e2be63febd8843b2a3f6"
FIXTURES = [
    "test-patches.py", "rp23xx-pio-dreq.c", "rp23xx-dma-status.c",
    "cyw43439-pio-count.c", "bt-uuid.c", "video-controls.c", "dhcpc-pad-option.c",
]


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def blob(data):
    return hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()


def apply_patch(directory, patch):
    return subprocess.run(
        ["git", "apply", "--whitespace=error", str(patch)], cwd=directory,
        env={**os.environ, "GIT_CEILING_DIRECTORIES": str(directory.parent)},
        capture_output=True, text=True,
    )


def run_case(module, root, source_dirs, case):
    repo = case["repo"]
    upstream = root / "external" / repo
    paths = [case["path"], *case["headers"]]
    for path in paths:
        save(upstream / path, (source_dirs[repo] / path).read_bytes())
    if blob((upstream / case["path"]).read_bytes()) != case["before_sha"]:
        raise RuntimeError(f"{case['slug']}: source does not match the receiving revision")
    patch = root / case["source"]
    save(patch, (KIT / case["patch"]).read_bytes())

    class Independent(module.PatchSeriesTests):
        def fixture(self, component, extra_files=()):
            if component != repo or extra_files:
                raise RuntimeError("Unexpected fixture inputs")
            directory = self.base / component
            for path in paths:
                save(directory / path, (upstream / path).read_bytes())
            return directory, upstream, [patch], {}

        def apply(self, component, source):
            return apply_patch(source, patch)

    # Verify the actual patch bytes independently of the test method.
    with tempfile.TemporaryDirectory(dir=root) as temp:
        source = Path(temp)
        for path in paths:
            save(source / path, (upstream / path).read_bytes())
        applied = apply_patch(source, patch)
        if applied.returncode != 0:
            raise RuntimeError(applied.stderr)
        if blob((source / case["path"]).read_bytes()) != case["after_sha"]:
            raise RuntimeError(f"{case['slug']}: patched source does not match the draft")

    return unittest.TextTestRunner(verbosity=2).run(
        unittest.TestSuite([Independent(case["method"])])
    ).wasSuccessful()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("nuttx", type=Path, help="unpatched NuttX tree")
    parser.add_argument("apps", type=Path, help="unpatched NuttX apps tree")
    parser.add_argument("nxrs", type=Path, help="NXRS repository containing the pinned test revision")
    parser.add_argument("--case", help="run only the named case from cases.json")
    args = parser.parse_args()
    cases = json.loads((KIT / "cases.json").read_text())
    if args.case:
        cases = [case for case in cases if case["slug"] == args.case]
        if not cases:
            parser.error("unknown case")
    source_dirs = {"nuttx": args.nuttx.resolve(), "nuttx-apps": args.apps.resolve()}
    with tempfile.TemporaryDirectory(prefix="upstream-validation-") as temp:
        root = Path(temp)
        for filename in FIXTURES:
            path = f"tests/nuttx-std/{filename}"
            save(root / path, subprocess.check_output(
                ["git", "-C", str(args.nxrs.resolve()), "show", f"{NXRS_REV}:{path}"]
            ))
        spec = importlib.util.spec_from_file_location(
            "patch_test", root / "tests/nuttx-std/test-patches.py"
        )
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        results = [run_case(module, root, source_dirs, case) for case in cases]
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
