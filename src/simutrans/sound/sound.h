/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef SOUND_SOUND_H
#define SOUND_SOUND_H


/**
 * Sound initialisation routine
 */
bool dr_init_sound();

/**
 * loads a sample
 *
 * @param filename
 * @return a handle for that sample or -1 on failure
 */
int dr_load_sample(const char* filename);

/**
 * Changes the number of effect voices. New voices are idle.
 * Implementations clamp the count to the supported range.
 */
void dr_set_voice_count(unsigned int count);

/**
 * Replaces the contents of a voice with a sample.
 * @return false when the voice or sample is invalid
 */
bool dr_start_sample(unsigned int voice, int key, int volume);

/// Returns whether the voice is currently playing.
bool dr_voice_busy(unsigned int voice);

#endif
