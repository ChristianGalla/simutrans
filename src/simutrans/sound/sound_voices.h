/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef SOUND_SOUND_VOICES_H
#define SOUND_SOUND_VOICES_H

#include "../simtypes.h"


enum sound_priority_t {
	SOUND_PRIORITY_AMBIENT = 1,
	SOUND_PRIORITY_CROSSING,
	SOUND_PRIORITY_TRAFFIC,
	SOUND_PRIORITY_CRITICAL,
	SOUND_PRIORITY_INTERACTION
};

enum sound_request_result_t {
	SOUND_REQUEST_DROPPED,
	SOUND_REQUEST_VOICE,
	SOUND_REQUEST_QUEUED
};

const unsigned int SOUND_MIN_VOICES = 4;
const unsigned int SOUND_MAX_VOICES = 255;
const unsigned int SOUND_DEFAULT_VOICES = 16;

/**
 * Backend-independent priority-aware allocation of sound-effect voices.
 * Audio callbacks only mix; all state changes are made from the main thread.
 */
sound_request_result_t sound_voices_request(sint16 sample, uint8 volume, sound_priority_t priority, bool vehicle_event, uint32 now);

/// Drains expired and playable queued requests. Call once per rendered frame.
void sound_voices_update(uint32 now);

/// Sets the voice count, clamped to the supported 4..255 range.
void sound_voices_set_count(unsigned int count);

unsigned int sound_voices_get_count();

/// Discards queued requests. It does not stop already playing voices.
void sound_voices_clear_queue();

#endif
