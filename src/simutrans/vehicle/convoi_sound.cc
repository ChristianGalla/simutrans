/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "convoi_sound.h"

#include <algorithm>
#include <vector>

#include "../dataobj/environment.h"
#include "../descriptor/vehicle_desc.h"
#include "../descriptor/vehicle_sound_table.h"
#include "../ground/grund.h"
#include "../halthandle.h"
#include "../obj/depot.h"
#include "../simconvoi.h"
#include "../simdebug.h"
#include "../simhalt.h"
#include "../simsound.h"
#include "../sys/simsys.h"
#include "../world/simworld.h"
#include "vehicle.h"


static const char *get_request_result_name(const sound_request_result_t result)
{
	switch(result) {
		case SOUND_REQUEST_VOICE:
			return "voice";
		case SOUND_REQUEST_QUEUED:
			return "queued";
		case SOUND_REQUEST_DROPPED:
		default:
			return "dropped";
	}
}


static bool is_rail_waytype(const waytype_t waytype)
{
	return waytype == track_wt  ||  waytype == tram_wt  ||  waytype == monorail_wt  ||
		waytype == maglev_wt  ||  waytype == narrowgauge_wt;
}


convoi_sound_t::convoi_sound_t()
	: last_acceleration_time(0),
	previous_stop_index(0),
	have_acceleration_time(false),
	braking_latched(false),
	braking_initialized(false),
	state_transition_handled(false)
{
}


void convoi_sound_t::reset()
{
	last_acceleration_time = 0;
	previous_stop_index = 0;
	have_acceleration_time = false;
	braking_latched = false;
	braking_initialized = false;
	state_transition_handled = false;
}


bool convoi_sound_t::is_standstill_state(const uint8 state)
{
	return state == convoi_t::LOADING  ||  state == convoi_t::ROUTING_1  ||
		state == convoi_t::CAN_START  ||  state == convoi_t::CAN_START_ONE_MONTH  ||
		state == convoi_t::CAN_START_TWO_MONTHS  ||  state == convoi_t::WAITING_FOR_CLEARANCE  ||
		state == convoi_t::WAITING_FOR_CLEARANCE_ONE_MONTH  ||
		state == convoi_t::WAITING_FOR_CLEARANCE_TWO_MONTHS;
}


bool convoi_sound_t::is_moving_state(const uint8 state)
{
	return state == convoi_t::DRIVING  ||  state == convoi_t::LEAVING_DEPOT;
}


void convoi_sound_t::update_state(convoi_t const& cnv, const uint8 previous_state)
{
	const uint8 state = (uint8)cnv.get_state();
	const bool transition_handled = state_transition_handled;
	state_transition_handled = false;
	if(  is_standstill_state(previous_state)  &&  is_moving_state(state)  ) {
		if(  !transition_handled  ) {
			play_acceleration(cnv, false);
		}
		reset_after_start();
	}
	else if(  state == convoi_t::ROUTING_1  ||  state == convoi_t::LOADING  ) {
		braking_latched = false;
		braking_initialized = false;
	}
}


void convoi_sound_t::play_legacy_departure(convoi_t const& cnv)
{
	play_acceleration(cnv, true);
	state_transition_handled = true;
	reset_after_start();
}


void convoi_sound_t::play_new_departure(convoi_t const& cnv)
{
	play_acceleration(cnv, false);
	reset_after_start();
}


bool convoi_sound_t::play_acceleration(convoi_t const& cnv, const bool legacy_departure)
{
	if(  !env_t::vehicle_acceleration_sounds  ||  cnv.get_vehicle_count() == 0  ) {
		return false;
	}

	const uint32 now = dr_time();
	bool allow_mapped = !have_acceleration_time  ||  (uint32)(now - last_acceleration_time) >= 5000;
	bool requested = false;
	bool have_powered_vehicle = false;
	bool admitted_mapped_request = false;
	std::vector<sint16> samples;

	for(  uint8 i = 0;  i < cnv.get_vehicle_count();  i++  ) {
		vehicle_t const *vehicle = cnv.get_vehicle(i);
		const vehicle_desc_t *desc = vehicle->get_desc();
		if(  desc->get_power() > 0  ) {
			have_powered_vehicle = true;
			const bool allow_legacy = legacy_departure  &&  i == 0;
			const vehicle_sound_result_t result = vehicle_sound_table_t::resolve_accelerate(desc, allow_legacy);
			if(  result.sample != NO_SOUND  &&  (!result.legacy ? allow_mapped : true)  &&
				std::find(samples.begin(), samples.end(), result.sample) == samples.end()  ) {
				samples.push_back(result.sample);
				const char *filename = result.filename != NULL  &&  *result.filename ? result.filename : "legacy sample";
				const sound_request_result_t status = world()->play_vehicle_sound_area_clipped(vehicle->get_pos().get_2d(), result.sample);
				dbg->message("convoi_sound_t::play_acceleration()",
					"Convoy %s, vehicle %s, action accelerate, file %s: %s",
					cnv.get_name(), desc->get_name(), filename, get_request_result_name(status));
				requested = true;
				admitted_mapped_request |= !result.legacy;
			}
		}
	}

	if(  !have_powered_vehicle  ) {
		const vehicle_t *vehicle = cnv.front();
		const vehicle_sound_result_t result = vehicle_sound_table_t::resolve_accelerate(vehicle->get_desc(), legacy_departure);
		if(  result.sample != NO_SOUND  &&  (!result.legacy ? allow_mapped : true)  &&
			std::find(samples.begin(), samples.end(), result.sample) == samples.end()  ) {
			samples.push_back(result.sample);
			const char *filename = result.filename != NULL  &&  *result.filename ? result.filename : "legacy sample";
			const sound_request_result_t status = world()->play_vehicle_sound_area_clipped(vehicle->get_pos().get_2d(), result.sample);
			dbg->message("convoi_sound_t::play_acceleration()",
				"Convoy %s, vehicle %s, action accelerate, file %s: %s",
				cnv.get_name(), vehicle->get_desc()->get_name(), filename, get_request_result_name(status));
			requested = true;
			admitted_mapped_request |= !result.legacy;
		}
	}
	else if(  legacy_departure  ) {
		const vehicle_t *front = cnv.front();
		const vehicle_sound_result_t result = vehicle_sound_table_t::resolve_accelerate(front->get_desc(), true);
		if(  result.legacy  &&  result.sample != NO_SOUND  &&
			std::find(samples.begin(), samples.end(), result.sample) == samples.end()  ) {
			const sound_request_result_t status = world()->play_vehicle_sound_area_clipped(front->get_pos().get_2d(), result.sample);
			dbg->message("convoi_sound_t::play_acceleration()",
				"Convoy %s, vehicle %s, action accelerate, file legacy sample: %s",
				cnv.get_name(), front->get_desc()->get_name(), get_request_result_name(status));
			requested = true;
		}
	}

	if(  admitted_mapped_request  ) {
		have_acceleration_time = true;
		last_acceleration_time = now;
	}
	return requested;
}


void convoi_sound_t::play_braking(convoi_t const& cnv)
{
	if(  !env_t::vehicle_braking_sounds  ||  cnv.get_vehicle_count() == 0  ) {
		return;
	}

	std::vector<sint16> samples;
	bool have_powered_vehicle = false;
	for(  uint8 i = 0;  i < cnv.get_vehicle_count();  i++  ) {
		vehicle_t const *vehicle = cnv.get_vehicle(i);
		const vehicle_desc_t *desc = vehicle->get_desc();
		if(  desc->get_power() > 0  ) {
			have_powered_vehicle = true;
			const vehicle_sound_result_t result = vehicle_sound_table_t::resolve_brake(desc);
			if(  result.sample != NO_SOUND  &&  std::find(samples.begin(), samples.end(), result.sample) == samples.end()  ) {
				samples.push_back(result.sample);
				const char *filename = result.filename != NULL  &&  *result.filename ? result.filename : "unknown sample";
				const sound_request_result_t status = world()->play_vehicle_sound_area_clipped(vehicle->get_pos().get_2d(), result.sample);
				dbg->message("convoi_sound_t::play_braking()",
					"Convoy %s, vehicle %s, action brake, file %s: %s",
					cnv.get_name(), desc->get_name(), filename, get_request_result_name(status));
			}
		}
	}

	if(  !have_powered_vehicle  ) {
		vehicle_t const *vehicle = cnv.front();
		const vehicle_sound_result_t result = vehicle_sound_table_t::resolve_brake(vehicle->get_desc());
		if(  result.sample != NO_SOUND  &&  std::find(samples.begin(), samples.end(), result.sample) == samples.end()  ) {
			const char *filename = result.filename != NULL  &&  *result.filename ? result.filename : "unknown sample";
			const sound_request_result_t status = world()->play_vehicle_sound_area_clipped(vehicle->get_pos().get_2d(), result.sample);
			dbg->message("convoi_sound_t::play_braking()",
				"Convoy %s, vehicle %s, action brake, file %s: %s",
				cnv.get_name(), vehicle->get_desc()->get_name(), filename, get_request_result_name(status));
		}
	}
}


void convoi_sound_t::update_braking(convoi_t const& cnv)
{
	if(  cnv.get_vehicle_count() == 0  ) {
		return;
	}

	const route_t &route = *cnv.get_route();
	const vehicle_t *front = cnv.front();
	const uint16 stop_index = (uint16)cnv.get_next_stop_index();
	const bool is_initial_observation = !braking_initialized;
	if(  previous_stop_index < stop_index  ) {
		braking_latched = false;
	}
	previous_stop_index = stop_index;
	braking_initialized = true;
	if(  is_initial_observation  ||  braking_latched  ||  cnv.get_state() != convoi_t::DRIVING  ) {
		return;
	}

	bool route_end_braking = false;
	if(  !route.empty()  &&  front->get_route_index() < route.get_count()  ) {
		const uint16 tiles_left = route.get_count() - 1 - front->get_route_index();
		grund_t const *destination = world()->lookup(route.back());
		const bool depot_destination = destination != NULL  &&  destination->get_depot() != NULL;
		const bool halt_destination = haltestelle_t::get_halt(
			route.back(), cnv.get_owner(), front->get_waytype() == water_wt).is_bound();
		route_end_braking = tiles_left <= 3  &&  (depot_destination  ||  halt_destination)  &&
			cnv.akt_speed > kmh_to_speed(10);
	}

	const bool rail_stop_braking = is_rail_waytype(front->get_desc()->get_waytype())  &&
		cnv.brake_speed_soll < cnv.speed_limit  &&  cnv.brake_speed_soll < cnv.akt_speed;

	if(  route_end_braking  ||  rail_stop_braking  ) {
		braking_latched = true;
		play_braking(cnv);
	}
}


void convoi_sound_t::reset_after_start()
{
	braking_latched = false;
}
