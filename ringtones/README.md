# Nokia 2300 factory audio resources

Original named TONE-record payloads from RM-004 v08.11, extracted in the parent Series 30 Audio Research Repository. All 36 payloads are byte-identical to the source archive and checked against its SHA-256 manifest. The collection covers the named records recovered from this PPM image, not all language packs or firmware versions.

- `MIDI/`: five standard MIDI files, directly playable by nickel_synth.
- `Monophonic/`: 31 original proprietary `.tone` records with header `00 02 FC 09`. The original command interpreter has now been executed for all 31. The portable reader matches its nominal note IDs, timestamps, duration and discrete gain traces in the tested contexts. The `--mcu` rendering mode now matches the complete original MCU-path PCM in all 31 cases. The immediate-note preview is not the reference mode. The original names and payloads are freshly verified against the PPM.
- `monophonic_names.csv`: original UTF-16BE name bytes, name addresses, tags, payload addresses and hashes.
- `manifest.csv`: original titles, record tags, addresses, sizes, flags, original paths and SHA-256 hashes, plus the paths in this repository.

From the repository root:

```sh
make render
build/render "ringtones/MIDI/Nokia Tune.mid" 6 > nokia.s16le
ffplay -f s16le -ar 40000 -ac 1 nokia.s16le
```

See `../NOTICE.md` for the rights and redistribution caveats.

Run `make check` to test every asset. See [tone format](../docs/TONE_FORMAT.md).

Use `make tone-pcm-render` and `build-mcu/toneplay --mcu "ringtones/Monophonic/Do-mi-so.tone" > tone.s16le` for the verified MCU path. See [name extraction](../docs/PPM_NAMES.md) and [PCM validation](../docs/MCU_TONE_PCM.md).
