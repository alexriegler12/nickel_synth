# Original ringtone names from the RM-4 v8.11 PPM

The source was freshly recovered from the original user-provided
`RM-004 v.08.11 2300.rar`, containing `rm4_08.110` (MCU) and `rm4_08.11ej`
(PPM). The decoded PPM has base `0x01170000`, length 451,004 bytes and SHA-256
`03ecee1fe6ffd21152bfb451b5a468063ee869032f54974ac24c458430b807fa`.
The name table is not stored inside the monophonic bytecode. The PPM `TONE`
chunk at `0x01192240` is 0x5B64 bytes long. It contains 36 named records,
including 31 legacy monophonic streams and five MIDI files. Names are the
original Unicode strings, not inferred from the melody or matched to an
online list. All 36 names, four-character tags, original record and payload
addresses, lengths, headers, flags, padding, trailer words and payload bytes
were checked against the freshly decoded PPM.

Each record starts with a big-endian length (4 bytes), tag (4 ASCII bytes),
flags (4 bytes), and header (4 bytes). The header's second byte is the
UTF-16BE name length in 16-bit code units, including the terminating NUL.
The name starts at record +16; its length is twice that byte. The two final
header bytes specify payload length. After the name come original payload,
0–3 alignment bytes and a four-byte trailer. The trailer is preserved as a
raw word, not asserted to be the handset menu position. For example `DOMI`
(`Do-mi-so`) is at `0x01192ADC`, name at `0x01192AEC`, payload at
`0x01192AFE`, and has a 35-byte monophonic command stream.

`ringtones/monophonic_names.csv` records the exact original UTF-16BE name
bytes (including NUL), name addresses, tags, payload locations and hashes.
`ringtones/manifest.csv` holds the full 36-record provenance. File names
retain the names and punctuation from the PPM. The earlier label
`nrt-candidates` remains only in the historical extraction metadata; the
current corpus is under `ringtones/Monophonic/` and the interpreter format
has been validated. No claim is made about other PPM language packs,
unnamed service tones in the MCU, or exact menu ordering.

## Reproduce from original flash files

Extract the RAR archive with a local archive utility and provide both flash
files to the included research-only decoder (Python 3 and NumPy required;
original images are not distributed):

```
python3 research/decode_rm4.py --mcu rm4_08.110 --ppm rm4_08.11ej --output firmware
python3 research/check_ppm.py firmware/ppm.bin --catalog /tmp/monophonic_names.csv
```

The decoder checks the exact decoded SHA-256 of both images. Its DCT4
transformation is the one used by the earlier Series 30 research repository;
source attribution is retained in the script. `tests/reference/rm4_images.json`
records the exact original flash metadata. `docs/PPM_NAME_TEST.txt` records
the fresh name and payload checks.
