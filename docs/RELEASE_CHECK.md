# Final README release check

This packaging revision adds the local README banner and navigation, documents
the tone-reader configuration options, and fixes the standalone schedule example.
No runtime synthesis or interpreter source was changed.

The following commands were run from a clean clone of the previous Git bundle:

```sh
make check
sh tools/profiles.sh
python3 tools/check_firmware.py --build bmul8
python3 tools/check_firmware.py --build bmono --mono
```

| Check | Result |
|---|---|
| Default synthesis | 13/13 exact, 3,779,376 PCM words |
| AVR-style partial products | 13/13 exact, 3,779,376 PCM words |
| Single-rate output | 13/13 exact, 1,889,688 PCM words |
| Factory monophonic MCU path | 31/31 exact, 11,470,400 samples |
| Additional MCU-path fixtures | 6/6 exact, 253,600 samples |
| Factory interpreter route/profile comparisons | 63/63 exact |
| Extended interpreter fixtures | 20/20 exact, 545 events |
| Reserved opcode cases | 86/86 passed |
| Factory asset hashes | 36/36 passed |
| MIDI and legacy preview renders | 5 MIDI, 31 legacy passed |
| Malformed stream fixtures | 6 passed |
| Strict C89 host build profiles | 5/5 passed |

These are freshly run portable-library regressions against retained independent
firmware references, not fresh firmware execution for this packaging revision.
See [VALIDATION.md](VALIDATION.md) for the original oracle method and its scope.
Physical hardware timing, alternative DSP output and exhaustive MIDI equivalence
remain outside the verified claims. See [NOTICE.md](../NOTICE.md) before public
redistribution.
