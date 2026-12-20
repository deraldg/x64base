# @dottalk.file v1
# subsystem: docs
# layer: test
# owns: exact verified local reference-crosswalk test inputs
# project: project.x64base.runtime
# lane: AIF-171
# owner: member.derald
# status: candidate
# entry: python prepare_reference_inputs.py --source-root PATH --checkout-root PATH
# invoked_by: manual
"""Copy only three hash-pinned CSVs into ignored local evidence paths."""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path


def prepare(source, checkout):
    source, checkout = source.resolve(), checkout.resolve()
    if source == checkout:
        raise ValueError("source and destination must differ")
    manifest = json.loads(Path(__file__).with_name("reference-test-inputs.json").read_text())
    pending = []
    for item in manifest:
        origin, target = source / item["path"], checkout / item["path"]
        if not origin.resolve().is_relative_to(source) or not target.resolve().is_relative_to(checkout):
            raise ValueError("input path escapes its root")
        data = origin.read_bytes()
        if hashlib.sha256(data).hexdigest() != item["sha256"]:
            raise ValueError("source hash mismatch: " + item["path"])
        subprocess.run(["git", "-C", str(checkout), "check-ignore", "--quiet", "--", item["path"]], check=True)
        if target.exists() and target.read_bytes() != data:
            raise ValueError("refusing to replace different local input: " + item["path"])
        pending.append((target, data))
    # Every input and destination is checked before creating any local file.
    for target, data in pending:
        target.parent.mkdir(parents=True, exist_ok=True)
        if not target.exists():
            with target.open("xb") as handle:
                handle.write(data)
        if target.read_bytes() != data:
            raise ValueError("destination readback mismatch")
    print("PASS: three exact local CSV inputs; ignored evidence remains untracked")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, required=True)
    parser.add_argument("--checkout-root", type=Path, required=True)
    args = parser.parse_args()
    prepare(args.source_root, args.checkout_root)
