/*
 * What the game's AHI start (amiga_snd.cpp, SNDDMA_Init) does, step by step,
 * with the mode, the rate, the buffer and the sample type as arguments, and a
 * two second 440 Hz tone at the end. For the HDMI mode of the A1200 (Emu68),
 * where AHIC_Play failed with error 5 in the game (2026-11-27).
 *
 *   ahitest [MODE <hex id>|DEFAULT] [FREQ n] [FRAMES n] [MONO] [SECONDS n]
 *
 * Every AHI call's result is printed.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <exec/exec.h>
#include <devices/ahi.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/ahi.h>

struct Library *AHIBase;

int main(int argc, char **argv)
{
	struct MsgPort *port;
	struct AHIRequest *req;
	struct AHIAudioCtrl *ctrl;
	struct AHISampleInfo sample;
	ULONG mode = AHI_DEFAULT_ID, freq = 22050, frames = 16384, stereo = 1, seconds = 2;
	ULONG mixfreq = 0, bits = 0, maxch = 0, r;
	char name[80];
	short *buf;
	int i;

	for (i = 1; i < argc; i++)
	{
		if (!strcmp(argv[i], "MODE") && i + 1 < argc)
		{
			i++;
			mode = !strcmp(argv[i], "DEFAULT") ? AHI_DEFAULT_ID : strtoul(argv[i], NULL, 16);
		}
		else if (!strcmp(argv[i], "FREQ") && i + 1 < argc)
			freq = atoi(argv[++i]);
		else if (!strcmp(argv[i], "FRAMES") && i + 1 < argc)
			frames = atoi(argv[++i]);
		else if (!strcmp(argv[i], "SECONDS") && i + 1 < argc)
			seconds = atoi(argv[++i]);
		else if (!strcmp(argv[i], "MONO"))
			stereo = 0;
	}

	port = CreateMsgPort();
	req = (struct AHIRequest *)CreateIORequest(port, sizeof(*req));
	if (!port || !req || OpenDevice((STRPTR)"ahi.device", AHI_NO_UNIT, (struct IORequest *)req, 0))
	{
		printf("cannot open ahi.device\n");
		return 20;
	}
	AHIBase = (struct Library *)req->ahir_Std.io_Device;
	printf("ahi.device %d.%d\n", AHIBase->lib_Version, AHIBase->lib_Revision);

	if (mode == AHI_DEFAULT_ID)
	{
		/* what unit 0's preferences name */
		printf("mode: AHI_DEFAULT_ID\n");
	}
	else
		printf("mode: %08lx\n", (unsigned long)mode);

	ctrl = AHI_AllocAudio(AHIA_AudioID, mode, AHIA_MixFreq, freq, AHIA_Channels, 1, AHIA_Sounds, 1, TAG_END);
	printf("AHI_AllocAudio(freq %lu): %s\n", (unsigned long)freq, ctrl ? "ok" : "FAILED");
	if (!ctrl)
		goto close;

	name[0] = 0;
	AHI_GetAudioAttrs(AHI_INVALID_ID, ctrl, AHIDB_BufferLen, sizeof(name), AHIDB_Name, (ULONG)name,
		AHIDB_MaxChannels, (ULONG)&maxch, AHIDB_Bits, (ULONG)&bits, TAG_END);
	r = AHI_ControlAudio(ctrl, AHIC_MixFreq_Query, (ULONG)&mixfreq, TAG_END);
	printf("mode name \"%s\", %lu bits, %lu channels, mix frequency %lu (query %lu)\n",
		name, (unsigned long)bits, (unsigned long)maxch, (unsigned long)mixfreq, (unsigned long)r);

	buf = (short *)AllocVec(frames * 2 * (stereo ? 2 : 1), MEMF_ANY | MEMF_CLEAR);
	if (!buf)
	{
		printf("no memory\n");
		goto free;
	}
	sample.ahisi_Type = stereo ? AHIST_S16S : AHIST_M16S;
	sample.ahisi_Address = buf;
	sample.ahisi_Length = frames;
	r = AHI_LoadSound(0, AHIST_DYNAMICSAMPLE, &sample, ctrl);
	printf("AHI_LoadSound(%s, %lu frames): %lu\n", stereo ? "S16S" : "M16S", (unsigned long)frames, (unsigned long)r);
	if (r)
		goto freebuf;

	for (i = 0; i < (int)frames; i++)
	{
		short v = (short)(8000.0 * sin(2.0 * 3.14159265 * 440.0 * i / freq));

		if (stereo)
			buf[i * 2] = buf[i * 2 + 1] = v;
		else
			buf[i] = v;
	}

	r = AHI_ControlAudio(ctrl, AHIC_Play, TRUE, TAG_END);
	printf("AHI_ControlAudio(AHIC_Play): %lu\n", (unsigned long)r);
	if (!r)
	{
		AHI_Play(ctrl, AHIP_BeginChannel, 0, AHIP_Freq, freq, AHIP_Vol, 0x10000, AHIP_Pan, 0x8000,
			AHIP_Sound, 0, AHIP_EndChannel, 0, TAG_END);
		printf("playing %lu s...\n", (unsigned long)seconds);
		Delay(50 * seconds);
		AHI_ControlAudio(ctrl, AHIC_Play, FALSE, TAG_END);
		printf("stopped\n");
	}
	AHI_UnloadSound(0, ctrl);
freebuf:
	FreeVec(buf);
free:
	AHI_FreeAudio(ctrl);
close:
	CloseDevice((struct IORequest *)req);
	DeleteIORequest((struct IORequest *)req);
	DeleteMsgPort(port);
	return 0;
}
