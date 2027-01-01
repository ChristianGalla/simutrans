/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include "sound_voices.h"

#include "sound.h"

#include <algorithm>
#include <climits>
#include <vector>


static const unsigned int MAX_QUEUED_REQUESTS = 32;
static const uint32 REQUEST_EXPIRY_MS = 500;


struct voice_state_t
{
	sound_priority_t priority;
	unsigned int order;
	bool vehicle_event;

	voice_state_t()
		: priority(SOUND_PRIORITY_AMBIENT), order(0), vehicle_event(false)
	{
	}
};


struct sound_request_t
{
	sint16 sample;
	uint8 volume;
	sound_priority_t priority;
	uint32 requested_at;
	unsigned int order;
	bool vehicle_event;
};


static std::vector<voice_state_t> voice_states(SOUND_DEFAULT_VOICES);
static std::vector<sound_request_t> request_queue;
static unsigned int request_order = 0;
static unsigned int voice_count = SOUND_DEFAULT_VOICES;


static bool request_expired(const sound_request_t &request, const uint32 now)
{
	return (uint32)(now - request.requested_at) >= REQUEST_EXPIRY_MS;
}


static int start_request(const sound_request_t &request)
{
	for(  unsigned int voice = 0;  voice < voice_count;  voice++  ) {
		if(  !dr_voice_busy(voice)  ) {
			if(  !dr_start_sample(voice, request.sample, request.volume)  ) {
				return -2;
			}
			voice_states[voice].priority = request.priority;
			voice_states[voice].order = request.order;
			voice_states[voice].vehicle_event = request.vehicle_event;
			return (int)voice;
		}
	}

	int candidate = -1;
	sound_priority_t candidate_priority = (sound_priority_t)INT_MAX;
	unsigned int candidate_order = UINT_MAX;

	for(  unsigned int voice = 0;  voice < voice_count;  voice++  ) {
		if(  dr_voice_busy(voice)  &&  voice_states[voice].priority < request.priority  ) {
			const voice_state_t &state = voice_states[voice];
			if(  state.priority < candidate_priority  ||
				(state.priority == candidate_priority  &&  state.order < candidate_order)  ) {
				candidate = (int)voice;
				candidate_priority = state.priority;
				candidate_order = state.order;
			}
		}
	}

	if(  candidate < 0  &&  request.vehicle_event  ) {
		candidate_order = UINT_MAX;
		for(  unsigned int voice = 0;  voice < voice_count;  voice++  ) {
			const voice_state_t &state = voice_states[voice];
			if(  dr_voice_busy(voice)  &&  state.vehicle_event  &&  state.order < candidate_order  ) {
				candidate = (int)voice;
				candidate_order = state.order;
			}
		}
	}

	if(  candidate < 0  ) {
		return -1;
	}
	if(  !dr_start_sample((unsigned int)candidate, request.sample, request.volume)  ) {
		return -2;
	}
	voice_states[candidate].priority = request.priority;
	voice_states[candidate].order = request.order;
	voice_states[candidate].vehicle_event = request.vehicle_event;
	return candidate;
}


sound_request_result_t sound_voices_request(const sint16 sample, const uint8 volume, const sound_priority_t priority, const bool vehicle_event, const uint32 now)
{
	if(  sample < 0  ) {
		return SOUND_REQUEST_DROPPED;
	}

	const sound_request_t request = { sample, volume, priority, now, request_order++, vehicle_event };
	const int voice = start_request(request);
	if(  voice >= 0  ) {
		return SOUND_REQUEST_VOICE;
	}
	if(  voice == -2  ) {
		return SOUND_REQUEST_DROPPED;
	}

	if(  request_queue.size() < MAX_QUEUED_REQUESTS  ) {
		request_queue.push_back(request);
		return SOUND_REQUEST_QUEUED;
	}

	unsigned int dropped = 0;
	for(  unsigned int i = 1;  i < request_queue.size();  i++  ) {
		const sound_request_t &old = request_queue[dropped];
		const sound_request_t &candidate = request_queue[i];
		if(  candidate.priority < old.priority  ||
			(candidate.priority == old.priority  &&  candidate.order < old.order)  ) {
			dropped = i;
		}
	}

	const sound_request_t &oldest_lowest = request_queue[dropped];
	if(  request.priority < oldest_lowest.priority  ) {
		return SOUND_REQUEST_DROPPED;
	}
	request_queue.erase(request_queue.begin() + dropped);
	request_queue.push_back(request);
	return SOUND_REQUEST_QUEUED;
}


void sound_voices_update(const uint32 now)
{
	request_queue.erase(
		std::remove_if(request_queue.begin(), request_queue.end(), [now](const sound_request_t &request) {
			return request_expired(request, now);
		}),
		request_queue.end()
	);

	for(  size_t i = 0;  i < request_queue.size();  ) {
		const int voice = start_request(request_queue[i]);
		if(  voice >= 0  ||  voice == -2  ) {
			request_queue.erase(request_queue.begin() + i);
		}
		else {
			i++;
		}
	}
}


void sound_voices_set_count(unsigned int count)
{
	count = std::max(SOUND_MIN_VOICES, std::min(count, SOUND_MAX_VOICES));
	dr_set_voice_count(count);
	voice_states.resize(count);
	voice_count = count;
}


unsigned int sound_voices_get_count()
{
	return voice_count;
}


void sound_voices_clear_queue()
{
	request_queue.clear();
}
