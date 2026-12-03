/*
 * pcsample: where a running program spends its time, by sampling its
 * program counter (for the server's v3dv and for a game).
 *
 *   pcsample <CLI number> <samples> <interval us> <file> [RAW | STACK[=<n>] | TAG=<hex address>]
 *
 * STACK adds to each sample the hunk 0 offsets of the code addresses found
 * in the next 3 KB of the stack (up to 24): mostly the callers, for
 * tools/pcprof.py's inclusive view. STACK=<n> looks at the next 16 KB and
 * writes up to n of them, for deep recursion (CM_TraceThroughTree).
 *
 * A task of priority 20 wakes every <interval> microseconds (timer.device)
 * and looks at the target, which then is not running (one CPU). If the
 * target is ready (it was interrupted), the PC exec saved on its stack when
 * it switched it out is read; if it waits (Wait()), that is counted. Each
 * PC is written as its code hunk and the offset in it ("h o" in hex), for
 * spike/pcsym.py to turn into function names with the unstripped program.
 *
 * Where exec keeps the PC on the stack depends on exec; RAW writes the 64
 * longwords above the saved stack pointer of each sample instead, to find
 * it (the word that is always inside a code hunk). The offset found is
 * TAG=<address>: the longword there is written with each sample (the
 * server's current command: T:v3dvk-current.txt), for spike/pcsym.py's
 * TAG filter.
 *
 * given by the variable PCSAMPLE_OFFSET (in longwords), default 32: on the A1200 (Kickstart 3.2, Emu68) exec saves the FPU first, 30 longwords, then two of its control registers, then the PC.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <dos/dosextens.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/dos.h>

#define MAX_HUNKS 32
#define STACK_LONGS 768
#define DEEP_STACK_LONGS 4096

static ULONG hunk_start[MAX_HUNKS], hunk_end[MAX_HUNKS];
static int hunks;

static int hunk_of(ULONG pc, ULONG *offset) {
	int i;
	for (i = 0; i < hunks; ++i)
		if (pc >= hunk_start[i] && pc < hunk_end[i]) {
			*offset = pc - hunk_start[i];
			return i;
		}
	return -1;
}

int main(int argc, char **argv) {
	struct timerequest *tr;
	struct MsgPort *port;
	struct Process *target;
	struct CommandLineInterface *cli;
	BPTR seg;
	FILE *out;
	long n, samples, interval, i, ready = 0, waiting = 0, other = 0, outside = 0, word = 32;
	int raw = argc > 5 && strcmp(argv[5], "RAW") == 0;
	int stack = argc > 5 && strncmp(argv[5], "STACK", 5) == 0 && (argv[5][5] == 0 || argv[5][5] == '=');
	int maxFound = stack && argv[5][5] == '=' ? atoi(argv[5] + 6) : 24;
	long stackLongs = maxFound > 24 ? DEEP_STACK_LONGS : STACK_LONGS;
	volatile ULONG *tag = argc > 5 && strncmp(argv[5], "TAG=", 4) == 0 ? (volatile ULONG *) strtoul(argv[5] + 4, NULL, 16) : NULL;
	char value[16];
	if (argc < 5) {
		printf("pcsample <CLI number> <samples> <interval us> <file> [RAW | STACK[=<n>] | TAG=<hex>]\n");
		return 20;
	}
	if (GetVar((STRPTR) "PCSAMPLE_OFFSET", (STRPTR) value, sizeof(value), 0) > 0) word = atol(value);
	n = atol(argv[1]);
	samples = atol(argv[2]);
	interval = atol(argv[3]);
	target = FindCliProc(n);
	if (!target || !(cli = BADDR(target->pr_CLI)) || !cli->cli_Module) {
		printf("pcsample: no program in CLI %ld\n", n);
		return 20;
	}
	/* The program's hunks: a BPTR chain; each hunk's size in bytes is the
	 * longword before it, its code after the link. */
	for (seg = cli->cli_Module; seg && hunks < MAX_HUNKS; seg = *(BPTR *) BADDR(seg)) {
		ULONG *h = (ULONG *) BADDR(seg);
		hunk_start[hunks] = (ULONG) (h + 1);
		hunk_end[hunks] = (ULONG) h + h[-1] - 4;
		++hunks;
	}
	if (!(out = fopen(argv[4], "w"))) return 20;
	fprintf(out, "# %s, %d hunks:", target->pr_Task.tc_Node.ln_Name ? target->pr_Task.tc_Node.ln_Name : "?", hunks);
	for (i = 0; i < hunks; ++i) fprintf(out, " %08lx-%08lx", hunk_start[i], hunk_end[i]);
	fprintf(out, "\n");
	port = CreateMsgPort();
	tr = (struct timerequest *) CreateIORequest(port, sizeof(*tr));
	if (!port || !tr || OpenDevice((STRPTR) TIMERNAME, UNIT_MICROHZ, (struct IORequest *) tr, 0)) return 20;
	SetTaskPri(FindTask(NULL), 20);
	for (i = 0; i < samples; ++i) {
		static ULONG copy[DEEP_STACK_LONGS]; ULONG state, tagValue = 0;
		int k;
		tr->tr_node.io_Command = TR_ADDREQUEST;
		tr->tr_time.tv_secs = 0;
		tr->tr_time.tv_micro = interval;
		DoIO((struct IORequest *) tr);
		Disable();
		state = target->pr_Task.tc_State;
		if (state == TS_READY) memcpy(copy, target->pr_Task.tc_SPReg, (stack ? stackLongs : 64) * sizeof(ULONG));
		if (tag) tagValue = *tag;
		Enable();
		if (state == TS_WAIT) {
			++waiting;
			continue;
		}
		if (state != TS_READY) {
			++other;
			continue;
		}
		++ready;
		if (raw) {
			for (k = 0; k < 64; ++k) {
				ULONG offset;
				int h = hunk_of(copy[k], &offset);
				if (h >= 0)
					fprintf(out, " [%d]%lx", h, offset);
				else
					fprintf(out, " %lx", copy[k]);
			}
			fprintf(out, "\n");
		} else {
			/* exec's frame, from the saved stack pointer up, as found on the
			 * A1200 (Kickstart 3.2, Emu68; spike/rawan.py over RAW dumps: a
			 * code address at byte 116 in 202 of 219 samples): when the
			 * task used the FPU a 0xFFFF word, a word, the FPU's control
			 * registers and FP0-FP7, 112 bytes; then the FSAVE frame, whose
			 * second byte is its size after the four-byte header (Emu68's:
			 * 41 00 00 00); then the PC. */
			const UBYTE *p = (const UBYTE *) copy;
			ULONG pc, offset;
			int h;
			if (p[0] == 0xff && p[1] == 0xff) p += 112;
			p += p[0] ? 4 + p[1] : 4;
			if (word != 32) p = (const UBYTE *) &copy[word]; /* PCSAMPLE_OFFSET given: that longword */
			pc = ((ULONG) p[0] << 24) | ((ULONG) p[1] << 16) | ((ULONG) p[2] << 8) | p[3];
			h = hunk_of(pc, &offset);
			if (h < 0) {
				++outside;
				fprintf(out, "x %lx", pc);
			} else
				fprintf(out, "%d %lx", h, offset);
			if (tag) fprintf(out, " %lx", tagValue);
			if (stack) {
				/* STACK: the code addresses found further up the stack, most
				 * of them return addresses (callers), some stale words */
				/* by words: exec keeps the SR, a word, after the PC */
				const UWORD *q = (const UWORD *) (p + 4);
				int found = 0;
				while (q < (const UWORD *) (copy + stackLongs) - 1 && found < maxFound) {
					ULONG v = ((ULONG) q[0] << 16) | q[1];
					if (!(v & 1) && hunk_of(v, &offset) == 0) {
						fprintf(out, " %lx", offset);
						++found;
						q += 2;
					} else
						q++;
				}
			}
			fprintf(out, "\n");
		}
	}
	fprintf(out, "# samples %ld: ready %ld (outside the program %ld), waiting %ld, other %ld\n", samples, ready, outside,
		waiting, other);
	fclose(out);
	CloseDevice((struct IORequest *) tr);
	DeleteIORequest((struct IORequest *) tr);
	DeleteMsgPort(port);
	printf("pcsample: %ld samples, ready %ld (outside %ld), waiting %ld, other %ld\n", samples, ready, outside, waiting,
		other);
	return 0;
}
