#!/usr/bin/env python3
"""Extract named TONE records from decoded PPM images without modifying payloads.

The data files themselves are not licensed by this script. Supply original
firmware locally. A TONE sequence beginning 00 02 fc 09 identifies the corpus-observed legacy
monophonic format. The historical extraction directory name nrt-candidates
is retained for compatibility with the parent archive.
"""
import argparse
import collections
import csv
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def be(data):
    return int.from_bytes(data, "big")


def identify(data):
    for signature, kind, extension in (
        (b"MThd", "midi", ".mid"),
        (b"MThp", "packed-midi", ".mthp"),
        (b"MThc", "packed-midi", ".mthc"),
        (b"audio/g722", "adpcm", ".adp"),
        (b"\x00\x02\xfc\x09", "nrt-candidates", ".tone"),
    ):
        if data.startswith(signature):
            return kind, extension
    return "unclassified", ".bin"


def records(data):
    # TONE chunk: checksum, length, name, 12-byte version field.
    marker = b"TONEversion"
    start = data.find(marker)
    if start < 8:
        raise ValueError("No named TONE chunk found")
    end = start - 8 + be(data[start - 4:start])
    if end > len(data) or end <= start + 16:
        raise ValueError("Invalid TONE chunk length")
    pos = start + 16
    while pos < end:
        if end - pos < 16:
            if data[pos:end] == bytes.fromhex("000000100000000000000000"):
                break
            if any(data[pos:end]):
                raise ValueError(f"Nonzero TONE tail at {pos:#x}")
            break
        size = be(data[pos:pos + 4])
        if not size and not any(data[pos:end]):
            break
        if size < 16 or size > end - pos:
            raise ValueError(f"Invalid TONE record at {pos:#x}")
        tag = data[pos + 4:pos + 8].decode("ascii", errors="replace")
        flags = data[pos + 8:pos + 12]
        hdr = data[pos + 12:pos + 16]
        name_size = 2 * hdr[1]
        body = pos + 16 + name_size
        if body > pos + size:
            raise ValueError(f"Invalid name extent at {pos:#x}")
        name = data[pos + 16:body].decode("utf-16-be").rstrip("\0")
        available = pos + size - body - 4
        declared = be(hdr[2:4])
        # Large TONE resources have a wrapping 16-bit length. Resolve the
        # high bits using the enclosing record and 4-byte alignment.
        full = declared + ((available - declared) // 65536) * 65536
        pad = available - full
        if not 0 <= full <= available or not 0 <= pad <= 3:
            raise ValueError(f"Unresolved payload length at {pos:#x}: {available}, {declared}")
        yield pos, body, size, tag, name, flags.hex(), hdr.hex(), data[body:body + full], pad, data[pos + size - 4:pos + size].hex()
        pos += size


def safe_name(name):
    return re.sub(r"[^\w .-]+", "_", name, flags=re.UNICODE).strip(" .") or "unnamed"


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("images", type=Path, help="images.json from decode.py")
    p.add_argument("decoded", type=Path, help="directory containing SHA256.bin images")
    p.add_argument("--output", type=Path, default=ROOT / "assets/phone_content")
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    images = json.loads(a.images.read_text())
    seen = {}
    rows = []
    aliases = []
    for image in images:
        if image["role"] != "PPM":
            continue
        sha = image["sha256"]
        archive = image["archive"]
        if sha in seen:
            aliases.append((archive, seen[sha], sha))
            continue
        group = safe_name(archive) + "-" + sha[:8]
        seen[sha] = group
        aliases.append((archive, group, sha))
        data = (a.decoded / (sha + ".bin")).read_bytes()
        if hashlib.sha256(data).hexdigest() != sha:
            raise ValueError("Decoded image hash mismatch")
        for pos, body, size, tag, name, flags, header, payload, pad, trailer in records(data):
            kind, ext = identify(payload)
            name_on_disk = safe_name(tag) + " - " + safe_name(name) + ext
            relative = Path(group, kind, name_on_disk)
            target = a.output / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            if target.exists() and target.read_bytes() != payload:
                raise ValueError(f"Ambiguous output path {target}")
            target.write_bytes(payload)
            rows.append(dict(archive=archive, image_sha256=sha, name=name, tag=tag,
                             record_address=hex(image["base"] + pos),
                             payload_address=hex(image["base"] + body), record_bytes=size,
                             payload_bytes=len(payload), padding_bytes=pad, trailer_word=trailer, flags=flags,
                             record_header=header, format=kind,
                             sha256=hashlib.sha256(payload).hexdigest(), path=relative.as_posix()))
    with (a.output / "manifest.csv").open("w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=rows[0].keys())
        w.writeheader()
        w.writerows(rows)
    with (a.output / "image_aliases.csv").open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["archive", "content_directory", "image_sha256"])
        w.writerows(aliases)
    print("Records:", len(rows), "from", len(seen), "distinct PPM images")
    for kind, count in sorted(collections.Counter(r["format"] for r in rows).items()):
        unique = len({r["sha256"] for r in rows if r["format"] == kind})
        print(f"{kind}: {count} records, {unique} distinct payloads")


if __name__ == "__main__":
    main()
