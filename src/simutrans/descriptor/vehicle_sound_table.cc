/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "vehicle_sound_table.h"

#include "sound_desc.h"
#include "vehicle_desc.h"

#include "../builder/vehikelbauer.h"
#include "../dataobj/tabfile.h"
#include "../simdebug.h"
#include "../utils/simstring.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>


namespace {

struct sound_value_t
{
	bool is_none = false;
	std::string filename;
};

typedef std::map<std::string, sound_value_t> sound_map_t;

static sound_map_t pak_sounds;
static sound_map_t addon_sounds;
static std::map<const vehicle_desc_t *, vehicle_sound_profile_t> resolved_sounds;
static std::map<std::string, sint16> loaded_samples;
static const vehicle_sound_profile_t no_profile;
static bool action_mappings[2] = { false, false };

static const char *const action_names[] = {
	"accelerate",
	"brake"
};

static const char *const waytype_names[] = {
	"road",
	"track",
	"water",
	"air",
	"monorail_track",
	"maglev_track",
	"tram_track",
	"narrowgauge_track"
};

static const char *const engine_names[] = {
	"steam",
	"diesel",
	"electric",
	"bio",
	"sail",
	"fuel_cell",
	"hydrogene",
	"battery",
	"unknown"
};

static const vehicle_sound_action_t action_values[] = {
	vehicle_sound_accelerate,
	vehicle_sound_brake
};

static std::string with_separator(const std::string &path)
{
	if(!path.empty() && path.back() != '/' && path.back() != '\\') {
		return path + "/";
	}
	return path;
}


static bool is_numeric(const std::string &value)
{
	if(value.empty()) {
		return false;
	}
	for(char c : value) {
		if(!isdigit((unsigned char)c)) {
			return false;
		}
	}
	return true;
}


static void parse_value(tabfileobj_t &contents, sound_map_t &sounds, const char *key, const char *filename)
{
	const char *raw = contents.get_string(key, NULL);
	if(raw == NULL) {
		return;
	}

	std::string value = ltrim(raw);
	while(!value.empty() && value.back() <= 32) {
		value.pop_back();
	}

	if(value.empty()) {
		dbg->warning("vehicle_sound_table_t::init()", "Empty value for %s in %s", key, filename);
		return;
	}
	if(is_numeric(value)) {
		dbg->warning("vehicle_sound_table_t::init()",
			"Numeric value for %s in %s is not supported", key, filename);
		return;
	}

	sound_value_t sound;
	if(value == "none") {
		sound.is_none = true;
	}
	else {
		sound.filename = value;
	}
	sounds[key] = sound;
}


static bool contains_action(const sound_map_t &sounds, vehicle_sound_action_t action)
{
	const char *prefix = action == vehicle_sound_accelerate ? "accelerate." : "brake.";
	const size_t prefix_length = strlen(prefix);
	for(const auto &entry : sounds) {
		if(entry.first.compare(0, prefix_length, prefix) == 0) {
			return true;
		}
	}
	return false;
}


static void read_table(const std::string &filename, sound_map_t &sounds)
{
	tabfile_t tabfile;
	if(!tabfile.open(filename)) {
		return;
	}
	tabfileobj_t contents;
	if(!tabfile.read(contents)) {
		return;
	}

	for(const char *action : action_names) {
		std::string key = std::string(action) + ".default";
		parse_value(contents, sounds, key.c_str(), filename.c_str());

		for(const char *waytype : waytype_names) {
			key = std::string(action) + "." + waytype;
			parse_value(contents, sounds, key.c_str(), filename.c_str());
			for(const char *engine : engine_names) {
				key = std::string(action) + "." + waytype + "." + engine;
				parse_value(contents, sounds, key.c_str(), filename.c_str());
			}
		}
	}

	// sound[0] through sound[255] belong to the legacy sound table and are
	// deliberately not interpreted by the vehicle profile reader.
	for(uint16 i = 0; i <= 255; i++) {
		char key[16];
		sprintf(key, "sound[%u]", i);
		contents.get(key);
	}
	contents.unused(NULL);
}


static sint16 load_sample(const std::string &filename)
{
	const auto cached = loaded_samples.find(filename);
	if(cached != loaded_samples.end()) {
		return cached->second;
	}

	const sint16 sample = sound_desc_t::get_sound_id(filename.c_str());
	loaded_samples[filename] = sample;
	return sample;
}


static bool select_value(const sound_value_t &value, vehicle_sound_profile_t &profile, vehicle_sound_action_t action)
{
	if(value.is_none) {
		if(action == vehicle_sound_accelerate) {
			profile.accelerate = NO_SOUND;
			profile.has_accelerate_mapping = true;
			profile.accelerate_filename.clear();
		}
		else {
			profile.brake = NO_SOUND;
			profile.has_brake_mapping = true;
			profile.brake_filename.clear();
		}
		return true;
	}

	const sint16 sample = load_sample(value.filename);
	if(sample == NO_SOUND) {
		return false;
	}

	if(action == vehicle_sound_accelerate) {
		profile.accelerate = sample;
		profile.has_accelerate_mapping = true;
		profile.accelerate_filename = value.filename;
	}
	else {
		profile.brake = sample;
		profile.has_brake_mapping = true;
		profile.brake_filename = value.filename;
	}
	return true;
}


static const char *get_waytype_name(waytype_t waytype)
{
	switch(waytype) {
		case road_wt:       return "road";
		case track_wt:      return "track";
		case water_wt:      return "water";
		case air_wt:        return "air";
		case monorail_wt:   return "monorail_track";
		case maglev_wt:     return "maglev_track";
		case tram_wt:       return "tram_track";
		case narrowgauge_wt:return "narrowgauge_track";
		default:            return NULL;
	}
}


static const char *get_engine_name(uint8 engine_type)
{
	switch((sint8)engine_type) {
		case vehicle_desc_t::steam:     return "steam";
		case vehicle_desc_t::diesel:    return "diesel";
		case vehicle_desc_t::electric:  return "electric";
		case vehicle_desc_t::bio:       return "bio";
		case vehicle_desc_t::sail:      return "sail";
		case vehicle_desc_t::fuel_cell: return "fuel_cell";
		case vehicle_desc_t::hydrogene: return "hydrogene";
		case vehicle_desc_t::battery:   return "battery";
		case vehicle_desc_t::unknown:   return "unknown";
		default:                        return "unknown";
	}
}


static bool select_filename(const std::string &filename, vehicle_sound_profile_t &profile, vehicle_sound_action_t action)
{
	if(is_numeric(filename)) {
		dbg->warning("vehicle_sound_table_t::load_vehicle_sounds()",
			"Numeric value for vehicle sound action %s is not supported", action_names[action]);
		return false;
	}
	sound_value_t value;
	value.is_none = filename == "none";
	if(!value.is_none) {
		value.filename = filename;
	}
	return select_value(value, profile, action);
}


static bool select_map_value(
	const sound_map_t &sounds,
	const std::string &key,
	vehicle_sound_profile_t &profile,
	vehicle_sound_action_t action)
{
	const auto found = sounds.find(key);
	return found != sounds.end() && select_value(found->second, profile, action);
}


static bool resolve_action(
	const vehicle_desc_t *desc,
	vehicle_sound_action_t action,
	vehicle_sound_profile_t &profile)
{
	const char *vehicle_filename = action == vehicle_sound_accelerate
		? desc->get_sound_accelerate()
		: desc->get_sound_brake();
	if(vehicle_filename[0] && select_filename(vehicle_filename, profile, action)) {
		if(action == vehicle_sound_accelerate) {
			profile.accelerate_vehicle_disabled = !STRICMP(vehicle_filename, "none");
			profile.accelerate_vehicle_mapping = true;
		}
		else {
			profile.brake_vehicle_disabled = !STRICMP(vehicle_filename, "none");
			profile.brake_vehicle_mapping = true;
		}
		return true;
	}

	const char *const waytype = get_waytype_name(desc->get_waytype());
	if(waytype == NULL) {
		return false;
	}
	const char *const engine = get_engine_name(desc->get_engine_type());
	const char *const action_name = action_names[action];

	const std::string waytype_engine_key = std::string(action_name) + "." + waytype + "." + engine;
	const std::string waytype_key = std::string(action_name) + "." + waytype;
	const std::string default_key = std::string(action_name) + ".default";

	// A missing WAV invalidates only that entry, not the remainder of the
	// fallback chain.
	if(select_map_value(addon_sounds, waytype_engine_key, profile, action)
		|| select_map_value(pak_sounds, waytype_engine_key, profile, action)
		|| select_map_value(addon_sounds, waytype_key, profile, action)
		|| select_map_value(pak_sounds, waytype_key, profile, action)
		|| select_map_value(addon_sounds, default_key, profile, action)
		|| select_map_value(pak_sounds, default_key, profile, action)) {
		return true;
	}
	return false;
}


static vehicle_sound_profile_t resolve_profile(const vehicle_desc_t *desc)
{
	vehicle_sound_profile_t profile;

	if(desc->get_sound_accelerate()[0]) {
		dbg->message("vehicle_sound_table_t::load_vehicle_sounds()", "Vehicle %s uses sound_accelerate=%s",
			desc->get_name(), desc->get_sound_accelerate());
	}
	if(desc->get_sound_brake()[0]) {
		dbg->message("vehicle_sound_table_t::load_vehicle_sounds()", "Vehicle %s uses sound_brake=%s",
			desc->get_name(), desc->get_sound_brake());
	}

	for(const vehicle_sound_action_t action : action_values) {
		resolve_action(desc, action, profile);
	}

	// No action mapping means that the historical start sound must retain its
	// old source and event conditions.
	if(!profile.has_accelerate_mapping) {
		profile.accelerate = desc->get_sound();
		profile.accelerate_filename = sound_desc_t::get_sound_filename(profile.accelerate);
	}
	return profile;
}

} // namespace


void vehicle_sound_table_t::init(const std::string &pak_dir, const std::string &addon_dir, bool addons)
{
	pak_sounds.clear();
	addon_sounds.clear();
	resolved_sounds.clear();
	loaded_samples.clear();
	action_mappings[0] = false;
	action_mappings[1] = false;

	read_table(with_separator(pak_dir) + "sound/sound.tab", pak_sounds);
	if(addons && !addon_dir.empty()) {
		read_table(with_separator(addon_dir) + "sound/sound.tab", addon_sounds);
	}
}


void vehicle_sound_table_t::load_vehicle_sounds()
{
	const waytype_t waytypes[] = {
		road_wt, track_wt, water_wt, air_wt,
		monorail_wt, maglev_wt, tram_wt, narrowgauge_wt
	};
	for(const waytype_t waytype : waytypes) {
		for(const vehicle_desc_t *desc : vehicle_builder_t::get_info(waytype)) {
			resolved_sounds[desc] = resolve_profile(desc);
			const vehicle_sound_profile_t &profile = resolved_sounds[desc];
			action_mappings[vehicle_sound_accelerate] |= profile.has_accelerate_mapping;
			action_mappings[vehicle_sound_brake] |= profile.has_brake_mapping;
		}
	}
}


const vehicle_sound_profile_t &vehicle_sound_table_t::get_profile(const vehicle_desc_t *desc)
{
	if(desc == NULL) {
		return no_profile;
	}

	const auto found = resolved_sounds.find(desc);
	if(found != resolved_sounds.end()) {
		return found->second;
	}
	const vehicle_sound_profile_t &profile =
		resolved_sounds.emplace(desc, resolve_profile(desc)).first->second;
	action_mappings[vehicle_sound_accelerate] |= profile.has_accelerate_mapping;
	action_mappings[vehicle_sound_brake] |= profile.has_brake_mapping;
	return profile;
}


vehicle_sound_result_t vehicle_sound_table_t::resolve_accelerate(const vehicle_desc_t *desc, bool legacy_departure)
{
	vehicle_sound_result_t result;
	const vehicle_sound_profile_t &profile = get_profile(desc);
	const bool use_vehicle_mapping = profile.accelerate_vehicle_mapping;
	const bool use_legacy = !use_vehicle_mapping && legacy_departure && desc && desc->get_sound() != NO_SOUND;
	const bool use_profile_mapping = use_vehicle_mapping || (!use_legacy && profile.has_accelerate_mapping);
	result.sample = use_profile_mapping ? profile.accelerate : use_legacy ? desc->get_sound() : NO_SOUND;
	result.filename = result.sample == NO_SOUND ? "" : use_profile_mapping
		? profile.accelerate_filename.c_str()
		: sound_desc_t::get_sound_filename(desc->get_sound());
	result.legacy = use_legacy;
	return result;
}


vehicle_sound_result_t vehicle_sound_table_t::resolve_brake(const vehicle_desc_t *desc)
{
	vehicle_sound_result_t result;
	const vehicle_sound_profile_t &profile = get_profile(desc);
	result.sample = profile.has_brake_mapping ? profile.brake : NO_SOUND;
	result.filename = result.sample == NO_SOUND ? "" : profile.brake_filename.c_str();
	return result;
}


bool vehicle_sound_table_t::has_action_mappings()
{
	return action_mappings[vehicle_sound_accelerate] || action_mappings[vehicle_sound_brake];
}


bool vehicle_sound_table_t::has_action_mappings(vehicle_sound_action_t action)
{
	return action_mappings[action];
}


bool vehicle_sound_table_t::has_global_action_mappings(vehicle_sound_action_t action)
{
	return contains_action(pak_sounds, action) || contains_action(addon_sounds, action);
}


