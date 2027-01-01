/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef DESCRIPTOR_VEHICLE_SOUND_TABLE_H
#define DESCRIPTOR_VEHICLE_SOUND_TABLE_H


#include "../simtypes.h"
#include "sound_desc.h"

#include <string>


class vehicle_desc_t;


enum vehicle_sound_action_t
{
	vehicle_sound_accelerate,
	vehicle_sound_brake
};


struct vehicle_sound_result_t
{
	sint16 sample = NO_SOUND;
	const char *filename = "";
	bool legacy = false;
};


/**
 * Resolved action sounds for one vehicle descriptor.
 *
 * A mapping is present when a vehicle or sound.tab explicitly selected a
 * filename or `none`.  Without an acceleration mapping, accelerate contains
 * the legacy vehicle sound so existing departure behavior remains available.
 */
struct vehicle_sound_profile_t
{
	sint16 accelerate = NO_SOUND;
	sint16 brake = NO_SOUND;
	std::string accelerate_filename;
	std::string brake_filename;
	bool has_accelerate_mapping = false;
	bool has_brake_mapping = false;
	bool accelerate_vehicle_disabled = false;
	bool brake_vehicle_disabled = false;
	bool accelerate_vehicle_mapping = false;
	bool brake_vehicle_mapping = false;

	sint16 get(vehicle_sound_action_t action) const
	{
		return action == vehicle_sound_accelerate ? accelerate : brake;
	}

	bool has_mapping(vehicle_sound_action_t action) const
	{
		return action == vehicle_sound_accelerate ? has_accelerate_mapping : has_brake_mapping;
	}

	const char *get_filename(vehicle_sound_action_t action) const
	{
		return action == vehicle_sound_accelerate
			? accelerate_filename.c_str()
			: brake_filename.c_str();
	}

	bool is_vehicle_disabled(vehicle_sound_action_t action) const
	{
		return action == vehicle_sound_accelerate
			? accelerate_vehicle_disabled
			: brake_vehicle_disabled;
	}
};


/**
 * Loads vehicle action mappings and resolves them after all pak sounds exist.
 *
 * Pak and add-on sound.tab mappings are kept separate to preserve their
 * precedence.  Sound samples are deduplicated by filename and all resolution
 * results are cached by descriptor, so runtime callers perform no file access.
 */
class vehicle_sound_table_t
{
public:
	/**
	 * Read the pakset profile and, when @p addon_dir is non-empty, the add-on
	 * profile, then resolve every currently registered vehicle descriptor.
	 */
	static void init(const std::string &pak_dir, const std::string &addon_dir, bool addons);

	/// Resolve and sample-load all currently registered vehicle descriptors.
	static void load_vehicle_sounds();

	/**
	 * Return the cached profile.  A descriptor seen after load_vehicle_sounds() is
	 * resolved lazily using the already-loaded tables.
	 */
	static const vehicle_sound_profile_t &get_profile(const vehicle_desc_t *desc);

	/// Resolve acceleration, including the legacy departure sound only when requested.
	static vehicle_sound_result_t resolve_accelerate(const vehicle_desc_t *desc, bool legacy_departure);

	/// Resolve braking (which has no legacy vehicle sound fallback).
	static vehicle_sound_result_t resolve_brake(const vehicle_desc_t *desc);

	/// True if any vehicle field or sound.tab mapping supplies an action.
	static bool has_action_mappings();

	/// True if pakset or enabled add-on sound.tab contains this action mapping.
	static bool has_global_action_mappings(vehicle_sound_action_t action);

	/// True if vehicle fields or sound.tab mapping supply this action.
	static bool has_action_mappings(vehicle_sound_action_t action);
};


#endif
