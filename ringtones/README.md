# Nokia 2300 factory audio resources

Original named TONE-record payloads from RM-004 v08.11, extracted in the parent Series 30 Audio Research Repository. All 36 payloads are byte-identical to the source archive and checked against its SHA-256 manifest. The collection covers the named records recovered from this PPM image, not all language packs or firmware versions.

- `MIDI/`: five standard MIDI files, directly playable by nickel_synth.
- `Tone candidates/`: 31 original proprietary `.tone` records with header `00 02 FC 09`. The relationship to the NRT application-level interpreter remains unverified. The bounded legacy command reader now parses all 31 and the host preview renders all 31. This is not a validated firmware raw-tone interpreter. The original filenames remain unchanged.
- `manifest.csv`: original titles, record tags, addresses, sizes, flags, original paths and SHA-256 hashes, plus the paths in this repository.

From the repository root:

```sh
make render
build/render "ringtones/MIDI/Nokia Tune.mid" 6 > nokia.s16le
ffplay -f s16le -ar 40000 -ac 1 nokia.s16le
```

See `../NOTICE.md` for the rights and redistribution caveats.

Run `make check` to test every asset. See [tone format](../docs/TONE_FORMAT.md).
