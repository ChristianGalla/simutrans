/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef VEHICLE_CONVOI_SOUND_H
#define VEHICLE_CONVOI_SOUND_H


#include "../simtypes.h"


class convoi_t;


/**
 * Transient one-shot sound state for one convoy.
 *
 * The helper observes movement state and requests sounds without changing any
 * simulation values. It is deliberately not saved with the convoy.
 */
class convoi_sound_t
{
public:
	convoi_sound_t();

	/// Initializes state without producing a sound after a savegame load.
	void reset();

	/// Observes a state transition and may request an acceleration sound.
	void update_state(convoi_t const& cnv, uint8 previous_state);

	/// Requests acceleration from an existing legacy departure call site.
	void play_legacy_departure(convoi_t const& cnv);

	/// Requests a mapped acceleration when the start is outside the step observer.
	void play_new_departure(convoi_t const& cnv);

	/// Observes speed/route state and may request one stop-braking sound.
	void update_braking(convoi_t const& cnv);

private:
	uint32 last_acceleration_time;
	uint16 previous_stop_index;
	bool have_acceleration_time;
	bool braking_latched;
	bool braking_initialized;
	bool state_transition_handled;

	bool play_acceleration(convoi_t const& cnv, bool legacy_departure);
	void play_braking(convoi_t const& cnv);
	void reset_after_start();

	static bool is_standstill_state(uint8 state);
	static bool is_moving_state(uint8 state);
};


#endif
