#include "nickel.h"
/* Symbol sizes expose target ABI sizes without a working linker or runtime. */
unsigned char nickel_state_bytes[sizeof(Nickel)];
unsigned char nickel_voice_bytes[sizeof(NickelVoice)];
unsigned char nickel_track_bytes[sizeof(NickelTrack)];
