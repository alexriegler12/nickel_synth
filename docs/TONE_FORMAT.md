# Legacy monophonic ringtone command streams

All 31 recovered non-MIDI records start with `00 02 FC 09` and end with
`07 0B`. The C89 reader in `nktone.c` parses the observed grammar, keeps
control events visible, and uses a bounded loop stack and byte callback.

| Byte | Operand | Interpretation/status |
|---|---|---|
| 00 02 FC 09 | — | Observed header |
| 05 | repeat count | Start finite repeat block (count interpretation provisional) |
| 06 | — | End repeat block |
| 09 | — | Standalone control; effect unverified |
| 0A | one byte | Control, observed operands 01, 08, 0F, FE, F7, 0A; effect unverified |
| 40 | duration | Rest |
| 6E–A8 | duration | Candidate note code; actual corpus uses 6E–A2 |
| 07 0B | — | End of one ringtone pass |

Historical external corroboration: NokiaPort's binary RE ringtone examples
(https://nokiaport.de/Softtune/tones_re.html) show similar byte sequences.
Gammu's `libgammu/service/gsmring.c`, Binary2RTTL/RTTL2Binary, describes finite
repeat blocks, pauses, and 8 ms units for the Nokia 7110. This is a clue, not
RM-4-specific evidence. No Gammu code is incorporated into the C parser.

The preview assumes 8 ms per duration unit, uses the candidate note mapping
`opcode - 0x40` into the recovered firmware NRT table, merges consecutive
identical note codes, and ignores control effects. It adds 100 ms of release
at the end. These choices are explicitly provisional; do not treat preview
PCM hashes as original firmware captures. The independent Python recursive
parser tests expansion against the C iterative parser and checks complete
consumption, resource hashes, nonzero output and predicted output length.
The original PPM interpreter and its gain, timing, repeat and note translation
must be located and executed before claiming monophonic ringtone PCM parity.
