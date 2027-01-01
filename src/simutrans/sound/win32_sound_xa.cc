/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#include <windows.h>
#include <xaudio2.h>

#include "sound.h"
#include "../tpl/vector_tpl.h"

#include <algorithm>
#include <vector>


static vector_tpl<WAVEFORMATEXTENSIBLE> formats;
static vector_tpl<XAUDIO2_BUFFER> buffers;
static std::vector<IXAudio2SourceVoice *> source_voices;

static IXAudio2 *xaudio = NULL;
static IXAudio2MasteringVoice *master_voice = NULL;
static void destroy_voice(IXAudio2SourceVoice *&voice);

#ifdef SIM_BIG_ENDIAN
#define fourccRIFF 'RIFF'
#define fourccDATA 'data'
#define fourccFMT 'fmt '
#define fourccWAVE 'WAVE'
#else
#define fourccRIFF 'FFIR'
#define fourccDATA 'atad'
#define fourccFMT ' tmf'
#define fourccWAVE 'EVAW'
#endif


bool dr_init_sound()
{
	if(  xaudio  ) {
		return true;
	}
	if(  FAILED(XAudio2Create(&xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR))  ) {
		xaudio = NULL;
		return false;
	}
	if(  FAILED(xaudio->CreateMasteringVoice(&master_voice))  ) {
		xaudio->Release();
		xaudio = NULL;
		return false;
	}
	return true;
}


static HRESULT find_chunk(HANDLE file, const DWORD type, DWORD &size, DWORD &position)
{
	if(  SetFilePointer(file, 0, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER  &&  GetLastError() != NO_ERROR  ) {
		return HRESULT_FROM_WIN32(GetLastError());
	}

	DWORD chunk_type = 0;
	DWORD chunk_size = 0;
	DWORD file_type = 0;
	DWORD offset = 0;
	DWORD riff_size = 0;
	while(  true  ) {
		DWORD read = 0;
		if(  !ReadFile(file, &chunk_type, sizeof(chunk_type), &read, NULL)  ||  read != sizeof(chunk_type)  ||
			!ReadFile(file, &chunk_size, sizeof(chunk_size), &read, NULL)  ||  read != sizeof(chunk_size)  ) {
			return HRESULT_FROM_WIN32(GetLastError());
		}

		offset += 2 * sizeof(DWORD);
		if(  chunk_type == fourccRIFF  ) {
			riff_size = chunk_size;
			chunk_size = sizeof(DWORD);
			if(  !ReadFile(file, &file_type, sizeof(file_type), &read, NULL)  ||  read != sizeof(file_type)  ) {
				return HRESULT_FROM_WIN32(GetLastError());
			}
		}
		else if(  SetFilePointer(file, chunk_size, NULL, FILE_CURRENT) == INVALID_SET_FILE_POINTER  &&  GetLastError() != NO_ERROR  ) {
			return HRESULT_FROM_WIN32(GetLastError());
		}

		if(  chunk_type == type  ) {
			size = chunk_size;
			position = offset;
			return S_OK;
		}
		offset += chunk_size;
		if(  offset >= riff_size  &&  riff_size != 0  ) {
			return S_FALSE;
		}
	}
}


static HRESULT read_chunk_data(HANDLE file, void *buffer, const DWORD size, const DWORD position)
{
	if(  SetFilePointer(file, position, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER  &&  GetLastError() != NO_ERROR  ) {
		return HRESULT_FROM_WIN32(GetLastError());
	}
	DWORD read = 0;
	if(  !ReadFile(file, buffer, size, &read, NULL)  ) {
		return HRESULT_FROM_WIN32(GetLastError());
	}
	return read == size ? S_OK : E_FAIL;
}


int dr_load_sample(const char *filename)
{
	HANDLE file = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if(  file == INVALID_HANDLE_VALUE  ) {
		return -1;
	}
	if(  !xaudio  ) {
		CloseHandle(file);
		return -1;
	}

	DWORD size = 0;
	DWORD position = 0;
	DWORD file_type = 0;
	WAVEFORMATEXTENSIBLE format = { 0 };
	XAUDIO2_BUFFER buffer = { 0 };

	if(  FAILED(find_chunk(file, fourccRIFF, size, position))  ||
		FAILED(read_chunk_data(file, &file_type, sizeof(file_type), position))  ||
		file_type != fourccWAVE  ||
		FAILED(find_chunk(file, fourccFMT, size, position))  ||
		size < sizeof(WAVEFORMATEX)  ||
		FAILED(read_chunk_data(file, &format, std::min<DWORD>(size, sizeof(format)), position))  ||
		format.Format.nChannels == 0  ||
		format.Format.nSamplesPerSec == 0  ||
		format.Format.wBitsPerSample == 0  ) {
		CloseHandle(file);
		return -1;
	}

	if(  FAILED(find_chunk(file, fourccDATA, size, position))  ||  size == 0  ) {
		CloseHandle(file);
		return -1;
	}
	BYTE *data = new BYTE[size];
	if(  FAILED(read_chunk_data(file, data, size, position))  ) {
		delete[] data;
		CloseHandle(file);
		return -1;
	}
	CloseHandle(file);

	buffer.AudioBytes = size;
	buffer.pAudioData = data;
	buffer.Flags = XAUDIO2_END_OF_STREAM;

	IXAudio2SourceVoice *validation_voice = NULL;
	if(  FAILED(xaudio->CreateSourceVoice(&validation_voice, (const WAVEFORMATEX *)&format))  ||
		FAILED(validation_voice->SubmitSourceBuffer(&buffer))  ) {
		destroy_voice(validation_voice);
		delete[] data;
		return -1;
	}
	destroy_voice(validation_voice);

	formats.append(format);
	buffers.append(buffer);
	return formats.get_count() - 1;
}


static void destroy_voice(IXAudio2SourceVoice *&voice)
{
	if(  voice  ) {
		voice->DestroyVoice();
		voice = NULL;
	}
}


void dr_set_voice_count(const unsigned int count)
{
	const unsigned int old_count = (unsigned int)source_voices.size();
	for(  unsigned int voice = count;  voice < old_count;  voice++  ) {
		destroy_voice(source_voices[voice]);
	}
	source_voices.resize(count, NULL);
}


bool dr_start_sample(const unsigned int voice, const int sample_number, const int volume)
{
	if(  !xaudio  ||  voice >= source_voices.size()  ||
		sample_number < 0  ||  sample_number >= (int)formats.get_count()  ) {
		return false;
	}

	IXAudio2SourceVoice *source = NULL;
	if(  FAILED(xaudio->CreateSourceVoice(&source, (const WAVEFORMATEX *)&formats[sample_number]))  ||
		FAILED(source->SubmitSourceBuffer(&buffers[sample_number]))  ) {
		destroy_voice(source);
		return false;
	}
	source->SetVolume((std::max(0, std::min(volume, 255))) / 256.0f);
	if(  FAILED(source->Start())  ) {
		source->DestroyVoice();
		return false;
	}
	destroy_voice(source_voices[voice]);
	source_voices[voice] = source;
	return true;
}


bool dr_voice_busy(const unsigned int voice)
{
	if(  voice >= source_voices.size()  ||  source_voices[voice] == NULL  ) {
		return false;
	}
	XAUDIO2_VOICE_STATE state = { 0 };
	source_voices[voice]->GetState(&state);
	return state.BuffersQueued != 0;
}
