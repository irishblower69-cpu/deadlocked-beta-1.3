/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The port's sound engine (port/audio's SoundPlayer) as the sound library's replacement
 * (lib/snd.c) and each game's command-batch flush call it: banks, sounds, volumes. The
 * window's audio output pulls deadrac_sound_render. Handles are the engine's; 0 is none.
 * Thread-safe: the output renders on its own thread. */
#ifndef OPENRAC_SOUND_ENGINE_H
#define OPENRAC_SOUND_ENGINE_H

#define OPENRAC_SOUND_SNAPSHOT_SIZE (8u * 1024u * 1024u)

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 989snd's IOP commands that the port answers from a batch (the numbers the EE library sends). */
enum {
    OPENRAC_SND_SET_MASTER_VOLUME = 0x9,
    OPENRAC_SND_PLAY_VOL_PAN_PMPB = 0x11,
    OPENRAC_SND_STOP_ALL_SOUNDS = 0x18,
    OPENRAC_SND_SET_SOUND_PARAMS = 0x21,
    OPENRAC_SND_SET_REVERB_EX = 0x50,
};

/* A bank file in host memory, or read from the disc image at sector + offset. */
uint32_t deadrac_sound_load_bank(const void* bytes, size_t size);
uint32_t deadrac_sound_load_bank_from_disc(uint32_t sector, uint32_t offset);
void deadrac_sound_unload_bank(uint32_t bank);

uint32_t deadrac_sound_play(
    uint32_t bank, int32_t sound, int32_t volume, int32_t pan, int32_t pitch_mod, int32_t pitch_bend
);
/* snd_SetSoundParams: bit 0 volume, bits 1-2 pan, bit 3 pitch modifier, bit 4 pitch bend.
 * Returns the handle while the sound plays, else 0. */
uint32_t deadrac_sound_set_params(
    uint32_t sound, int32_t mask, int32_t volume, int32_t pan, int32_t pitch_mod, int32_t pitch_bend
);
int deadrac_sound_playing(uint32_t sound);
/* The reverb the tones flagged for it go through (audio/reverb.h): snd_SetReverbEx(core, type,
 * depth, delay, feedback), libsd's effect types (0 off), depth 0..0x7fff; snd_AutoReverb's glide of
 * the depth over `delta` ticks. One effect serves both of the console's cores. OPENRAC_AUDIO_REVERB=0
 * keeps it silent. */
void deadrac_sound_set_reverb(
    int32_t core, int32_t type, int32_t depth, int32_t delay, int32_t feedback
);
void deadrac_sound_auto_reverb(int32_t core, int32_t depth, int32_t delta);
void deadrac_sound_stop(uint32_t sound);
void deadrac_sound_stop_all(void);
void deadrac_sound_set_master_volume(int32_t group, int32_t volume);
void deadrac_sound_pause_groups(uint32_t mask);
void deadrac_sound_continue_groups(uint32_t mask);
void deadrac_sound_stop_groups(uint32_t mask);
/* A gain of the port's own on the streams of volume group `group` (0 to 1; a mod's scene ducking
 * the music, deadrac_api.music_volume), over the game's volumes, eased over a tenth of a second. */
void deadrac_sound_set_stream_gain(int32_t group, float gain);

/* One 989snd command from the EE's batch (u16 command, u16 size, then `size` bytes); returns the
 * IOP's reply word. Commands the port does not take yet answer 0. */
uint32_t deadrac_sound_command(uint32_t command, const void* data, uint32_t size);

/* VAG streams (music, speech): a mono VAG file at a disc sector, read and decoded on a thread of
 * its own, mixed after the sounds. Handles have bit 30 set, so they are never a sound's.
 * `queue_on`: a live stream's handle to play this one after (the same stream: either handle
 * names it). Flags: 1 start paused, 4 loop. `group`: the master volume group (1 music). */
#define OPENRAC_STREAM_TAG 0x40000000u
uint32_t deadrac_stream_play(
    uint32_t sector, int32_t volume, int32_t group, uint32_t queue_on, uint32_t flags
);
/* The same in stereo from two mono VAG files of one length, the right channel's and the left's;
 * a left sector of 0 is deadrac_stream_play. */
uint32_t deadrac_stream_play_stereo(
    uint32_t sector,
    uint32_t left_sector,
    int32_t volume,
    int32_t group,
    uint32_t queue_on,
    uint32_t flags
);
int deadrac_stream_live(uint32_t stream);
int deadrac_stream_buffered(uint32_t stream);
/* Milliseconds left in the part playing (a loop: in this pass), 0 once ended; while the part is
 * still being decoded, its whole length from the VAG header. */
int32_t deadrac_stream_remaining_ms(uint32_t stream);
void deadrac_stream_stop(uint32_t stream); /* 0: every stream */
void deadrac_stream_pause(uint32_t stream, int paused);
/* Hold background music at its current sample through a reward presentation. */
void deadrac_music_hold(int held);
void deadrac_stream_set_volume(uint32_t stream, int32_t volume);

/* Interleaved stereo, 48 kHz: the sounds and the streams, mixed in float. _float writes them to
 * `interleaved` (1 = full scale, not limited: the caller's output has the one limiter,
 * audio/limiter.h); the 16-bit form mixes, limits and converts (OPENRAC_AUDIO_TICKED, tests). */
void deadrac_sound_render_float(float* interleaved, size_t frames);
void deadrac_sound_render(int16_t* interleaved, size_t frames);
/* While held (the port's menu holds the game), the sounds and the streams stop where they are and
 * the mix is silence: no voice, envelope or stream moves on, so they stay in step with the game. */
void deadrac_sound_hold(int held);
/* The game ran a tick. While no tick has come for a while (a level or a scene loading, any long
 * hitch), the mix is held as deadrac_sound_hold holds it, so the sound waits for the picture and
 * stays in step with it. Before the first tick nothing is held. */
void deadrac_sound_ticked(void);
/* How long, in nanoseconds, the mix plays on after the game's last tick before it holds: 50 ms, or
 * two ticks when the game runs slower than that, so a slow game's sound does not stop between
 * ticks. The tick clock catches up a lateness up to this. */
int64_t deadrac_sound_stall_ns(void);
/* The silence, in nanoseconds, the mix played since the last call because the game stood (a stall
 * or the port's menu). The tick clock drops the same time, so the picture and the sound stay in
 * step after any stall. */
int64_t deadrac_sound_take_held_ns(void);
/* The output's limiter turned `limited` frames down since its last word, to `lowest` at most: for
 * OPENRAC_AUDIO_STATS's report of the mix. */
void deadrac_sound_limited(size_t limited, float lowest);

/* An output that mixes ahead of its device (platform/audio.h) says how many of the frames rendered
 * the device has not taken yet. The game then reads the sound back as it is heard, as it does from
 * an output that plays each frame as it is rendered: a sound or stream that ended in frames not
 * heard yet still plays, and a stream's time left counts them. NULL (the default): every frame is
 * heard as it is rendered. Called from the game's thread; `unheard` may be called from any. */
void deadrac_sound_set_unheard(size_t (*unheard)(void* user), void* user);

/* The mods' own sounds (deadrac_mod.h, interface 1.12), mixed after the streams at the sound
 * effects' master volume (group 0, which follows the Options page's Sound volume): a sound's
 * samples (interleaved, `channels` 1 or 2, at `rate`) kept, its id returned (-1: refused); a voice
 * of it played at `volume` (1 its own) and `pitch` (1 its own speed), looped or once, its handle
 * returned (0: none free); a voice's volume and pitch changed (a volume below 0 changes nothing),
 * 1 while it plays, 0 once it has ended; a voice stopped. */
int deadrac_sound_mod_add(const int16_t* samples, size_t frames, int channels, uint32_t rate);
uint32_t deadrac_sound_mod_play(int sound, float volume, float pitch, int loop);
int deadrac_sound_mod_set(uint32_t voice, float volume, float pitch);
void deadrac_sound_mod_stop(uint32_t voice);

/* Nonzero: a stream's file is read before deadrac_stream_play returns, not on a thread of its own,
 * so it is ready at the same tick on every run (OPENRAC_AUDIO_TICKED, main.cpp). */
void deadrac_stream_read_at_once(int at_once);

/* Stops the threads reading a track and waits for them: called before the program exits, so that
 * the globals the readers use are not taken away under them (a crash at quit, when the player
 * closed the window while a track was being read). */
void deadrac_sound_stop_readers(void);

/* The voices the sound effects share: how many tones can sound at once. 48, the console library's,
 * unless the game sets more before its first sound (at most 512). With 48, a fight of many enemies
 * takes them all, and a new sound such as the player's shot cuts one off or is left out. */
extern int deadrac_sound_voice_count;

/* Fixed-size opaque payload for rebuilding loaded banks and volume groups. */
size_t deadrac_sound_snapshot_size(void);
int deadrac_sound_snapshot_save(void* output, size_t capacity);
int deadrac_sound_snapshot_load(const void* input, size_t size);

#ifdef __cplusplus
}
#endif

#endif
