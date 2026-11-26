# RM-4 direct codec / audio-task interface

This standalone API follows the earlier RM-4 style rather than the later
48-byte Nokia codec descriptor. The earlier parent research repository
identified the direct audio task wrapper at `0x010769E4`, calling the render
entry `0x0107638C`. A later generic descriptor has not been demonstrated for
RM-4. The table below describes the source-level correspondence; none of the
portable names are claimed to be recovered original C symbols or binary ABI.

| Original RM-4 v8.11 address | Reconstructed behavior | Standalone API |
|---|---|---|
| `01075EBA` | Constructor / caller state allocation | `nickel_live_init`, `nickel_midi_open` |
| `01075F5C` | Timing / tick setup | internal initialization, configured sample rate |
| `01075FEC` | Track initialization | `nickel_midi_open`, `nickel_rewind` |
| `0107638C` | Synthesis and half-buffer rendering | `nickel_render_half`, `nickel_render`, `nickel_render_tick` |
| `0107641E` | Playback-completion query | `nickel_idle` |
| `01076464` | NRT initialization | `nickel_nrt_init` |
| `010764AA` | NRT note-on | `nickel_nrt_on`, `nickel_nrt_queue_on` |
| `01076560` | NRT note-off | `nickel_nrt_off`, `nickel_nrt_queue_off` |
| `010765EE`, `01076626` | Ramp and envelope engine | internal linear envelope |
| `01076770` | Frequency-to-phase step | internal note pitch calculation |
| `010767C2`, `0107680E`, `01076846`, `010768A2` | ROM oscillator and PCM kernels | internal optimized mixer |

Original behavior: the task initializes the synthesis object, attaches
tracks, renders alternating native half-buffers, checks completion, and
submits PCM / vibration notifications. The standalone library omits the
phone's allocator, DSP/audio transport, task scheduler and pointer ABI.
Instead it exposes explicit initialization and caller-owned state, numerical
PCM, bounded input source, render capacity, callback and completion.

## Function contracts

- `nickel_live_init`: voice count 0 selects compile-time maximum; control tick
  must be 1..`NICKEL_RATE/20` internal samples. Returns 1 on success, 0 on invalid
  configuration. Initializes a fresh `Nickel`. Stop before reinitializing if
  a motor callback is attached.
- `nickel_midi_open` / `nickel_midi_open_memory`: validate/open borrowed source;
  return 1 or 0. `NickelSource.read` must return byte 0..255 or -1. Source
  callback and contents must remain available until stop/reopen.
- `nickel_rewind`: clear voices, controllers, queue and seek to initial events;
  preserve part overrides and attached callback. Returns 1/0.
- `nickel_event`: one decoded MIDI channel message; no UART byte or running status
  parser for live input. Returns 1 if accepted, 0 on invalid/busy. Unsupported
  MIDI messages may be accepted but ignored. Must be called at tick boundaries.
- `nickel_set_part`: part volume override, ROM instrument override and signed
  semitone transpose; applies to subsequently triggered notes (volume is also
  read during envelope updates for voices already bound to that part). Returns
  1/0; changes must occur at tick boundaries.
- `nickel_render`: outputs signed numerical mono words in -16384..16383.
  Capacity is in words, must be 1..32767 and at least one internal sample's
  output factor. It may return a short count on MIDI completion. Zero means
  MIDI EOF. Negative means invalid or parser error; discard the current buffer
  on negative result. Live mode fills requested capacity rounded down to the
  output factor, including silence.
- `nickel_render_u8` (optional): unsigned 8-bit PCM, 128 silence, same streaming
  semantics; conversion is not additional synthesis quantization.
- `nickel_render_tick`: render the remainder of the current native/live control
  tick or a full new tick, requiring sufficient output capacity.
- `nickel_half_words`: required maximum capacity for either alternating native
  half. `nickel_render_half` uses that capacity and requires aligned state. It
  reproduces native padding. Do not mix with partial reads until aligned.
  Fixed half/tick functions are unavailable for standard-timed MIDI; use the
  streaming function there.
- `nickel_idle`: reports no pending tracks, NRT events, active voices or partial
  output state. Invalid/stopped objects are also idle; check errors from read.
- `nickel_stop`: clear synthesis/notifications and invalidate an initialized object.
- `nickel_set_vibration`: caller supplies motor callback; native profile routes
  channel 16 to it instead of audio. No direct GPIO dependency.
- NRT: direct commands use explicit tone-frequency table. The optional queue
  is initialized by `nickel_nrt_init`; chronological timestamps are in control
  ticks. Same-key repeated queued note-on suppression and note-off insertion
  follow native queue semantics. Queue saturation is rejected without adding
  a partial command. NRT and live rendering continue producing silence after
  completion; use `nickel_idle` to determine when to stop.

The native parser intentionally retains known quirks (initial delta is reset,
fixed tempo discovered during scan, some controller behaviors and limited
mapping). GM approximation and standard timing are opt-in extensions. Native
note-off and unsupported drum behavior are not silently replaced by the GM
mode changes. The test corpus is not an exhaustive original firmware proof.
