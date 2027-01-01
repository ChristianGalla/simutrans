/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

/*
 * Apple OSX Core Audio MIDI routine added by Leopard
 */

#include "sound.h"

#import <Foundation/NSArray.h>
#import <Foundation/NSString.h>
#import <AVFoundation/AVFoundation.h>
#import <stdio.h>


static NSMutableArray *sound_files;
static NSMutableArray *voice_players;


bool dr_init_sound()
{
	printf("Sound system Initialise\n");
	printf("Wave File database\n");
	sound_files = [[NSMutableArray alloc] initWithCapacity: 128];
	voice_players = [[NSMutableArray alloc] init];
	printf("Sound system Initialisation complete\n");
	return true;
}


int dr_load_sample(char const* const filename)
{
	NSURL* const url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: filename]];
	AVAudioPlayer* const player = [[AVAudioPlayer alloc] initWithContentsOfURL: url error: nil];
	if (!player) {
		printf("** Warning, unable to open wav file %s\n", filename);
		return -1;
	}

	[player release];
	@synchronized(sound_files) {
		[sound_files addObject: url];
	}

	int const i = [sound_files count] - 1;
	printf("Load WAV (%d): %s\n", i, filename);
	return i;
}


void dr_set_voice_count(const unsigned int count)
{
	@synchronized(voice_players) {
		while ([voice_players count] > count) {
			id const player = [voice_players lastObject];
			if (player != [NSNull null]) {
				[player stop];
			}
			[voice_players removeLastObject];
		}
		while ([voice_players count] < count) {
			[voice_players addObject: [NSNull null]];
		}
	}
}


bool dr_start_sample(const unsigned int voice, const int key, const int volume)
{
	if (key < 0 || key >= (int)[sound_files count] || voice >= [voice_players count]) {
		return false;
	}

	NSURL *const url = [sound_files objectAtIndex: key];
	AVAudioPlayer *const player = [[AVAudioPlayer alloc] initWithContentsOfURL: url error: nil];
	if (!player) {
		return false;
	}
	[player setVolume: (volume < 0 ? 0 : volume > 255 ? 255 : volume) / 255.f];
	[player prepareToPlay];
	[player play];

	@synchronized(voice_players) {
		id const old_player = [voice_players objectAtIndex: voice];
		if (old_player != [NSNull null]) {
			[old_player stop];
		}
		[voice_players replaceObjectAtIndex: voice withObject: player];
	}
	[player release];
	return true;
}


bool dr_voice_busy(const unsigned int voice)
{
	@synchronized(voice_players) {
		if (voice >= [voice_players count]) {
			return false;
		}
		id const player = [voice_players objectAtIndex: voice];
		return player != [NSNull null]  &&  [player isPlaying];
	}
}
