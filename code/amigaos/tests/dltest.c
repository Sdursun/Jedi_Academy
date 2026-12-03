/*
 * Is a MiniGL display list cheaper to draw than the same vertex arrays?
 * PiStorm3D converts every vertex of every glDrawElements (byte order, GPU
 * buffer) on the 68k; if a display list keeps the converted vertexes, static
 * geometry (the world, misc_model_static) could be compiled once.
 *
 * Draws the same grid mesh (32 x 31 vertexes, 1860 triangles) COPIES times a
 * frame, moved with glTranslatef, three ways:
 *
 *   A  arrays as the game uses them: vertex stride 16, colour UBYTE,
 *      texcoord, glLockArrays, glDrawElements with GL_UNSIGNED_INT
 *   B  one display list (glBegin/glEnd: a glDrawElements in a list draws
 *      nothing on PiStorm3D 30), glCallList
 *   C  A with GL_UNSIGNED_SHORT indexes
 *
 * For each: the time in the draw calls (68k work) and the whole frame with
 * mglSwitchDisplay, over FRAMES frames, from the E-clock. A frame of each is
 * read back (glReadPixels) and compared with A's.
 *
 * Usage: dltest [copies] [frames]   (default 30 100)
 *        dltest show <0-4> <seconds>  one way on screen, for a screenshot
 *
 * A1200, PiStorm3D 30 (2026-12-03): A 4.4 ms, B 8.3 ms, C 5.7 ms for 30 copies.
 * The list is replayed by the 68k, it does not keep the vertexes in the GPU.
 * Build, from code/amigaos: ./build.sh tests
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dos/dos.h>
#include <devices/timer.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/timer.h>
#include <proto/minigl.h>

#define SCREEN_W 640
#define SCREEN_H 480
#define GRID_W   32
#define GRID_H   31
#define NUM_VERTS ( GRID_W * GRID_H )
#define NUM_TRIS  ( ( GRID_W - 1 ) * ( GRID_H - 1 ) * 2 )
#define NUM_IDX   ( NUM_TRIS * 3 )
#define TEX_SIZE 64
#define READ_W   200
#define READ_H   150
#define MANY_LISTS 200
#define SMALL_IDX  ( 6 * 31 * 3 )	/* 3 rows of the grid: ~100 vertexes */

struct Device *TimerBase;

static float xyz[NUM_VERTS][4];
static float st[NUM_VERTS][2];
static GLubyte rgba[NUM_VERTS][4];
static GLuint idx32[NUM_IDX];
static GLushort idx16[NUM_IDX];
static GLubyte texdata[TEX_SIZE * TEX_SIZE * 4];
static GLubyte shotA[READ_W * READ_H * 4], shot[READ_W * READ_H * 4];

static int copies = 30;

static void MakeMesh(void)
{
	int x, y, n = 0;

	for (y = 0; y < GRID_H; y++)
	{
		for (x = 0; x < GRID_W; x++)
		{
			const int i = y * GRID_W + x;

			xyz[i][0] = x * 2.0f - GRID_W;
			xyz[i][1] = y * 2.0f - GRID_H;
			xyz[i][2] = (float)((x * 7 + y * 3) % 5) * 0.4f;
			xyz[i][3] = 1.0f;
			st[i][0] = x / 8.0f;
			st[i][1] = y / 8.0f;
			rgba[i][0] = (GLubyte)(128 + x * 4);
			rgba[i][1] = (GLubyte)(128 + y * 4);
			rgba[i][2] = 200;
			rgba[i][3] = 255;
		}
	}
	for (y = 0; y < GRID_H - 1; y++)
	{
		for (x = 0; x < GRID_W - 1; x++)
		{
			const int i = y * GRID_W + x;

			idx32[n++] = i;
			idx32[n++] = i + GRID_W;
			idx32[n++] = i + 1;
			idx32[n++] = i + 1;
			idx32[n++] = i + GRID_W;
			idx32[n++] = i + GRID_W + 1;
		}
	}
	for (n = 0; n < NUM_IDX; n++)
		idx16[n] = (GLushort)idx32[n];

	for (n = 0; n < TEX_SIZE * TEX_SIZE; n++)
	{
		const int c = ((n % TEX_SIZE) / 8 + (n / TEX_SIZE) / 8) & 1 ? 255 : 120;

		texdata[n * 4 + 0] = c;
		texdata[n * 4 + 1] = c;
		texdata[n * 4 + 2] = c;
		texdata[n * 4 + 3] = 255;
	}
}

static void SetArrays(void)
{
	glEnableClientState(GL_VERTEX_ARRAY);
	glEnableClientState(GL_COLOR_ARRAY);
	glEnableClientState(GL_TEXTURE_COORD_ARRAY);
	glVertexPointer(3, GL_FLOAT, 16, xyz);
	glColorPointer(4, GL_UNSIGNED_BYTE, 0, rgba);
	glTexCoordPointer(2, GL_FLOAT, 0, st);
}

/* PiStorm3D records a glDrawElements in a display list as nothing (the list
   draws nothing): the list is compiled from glBegin/glEnd, in blocks that fit
   the vertex buffer */
static void CompileList(GLuint list, int count, int colors)
{
	int i;

	glNewList(list, GL_COMPILE);
	for (i = 0; i < count; i++)
	{
		const int v = idx32[i];

		if (i % 1020 == 0)
		{
			if (i)
				glEnd();
			glBegin(GL_TRIANGLES);
		}
		if (colors)
			glColor4ub(rgba[v][0], rgba[v][1], rgba[v][2], rgba[v][3]);
		glTexCoord2f(st[v][0], st[v][1]);
		glVertex3f(xyz[v][0], xyz[v][1], xyz[v][2]);
	}
	glEnd();
	glEndList();
}

static void PlaceCopy(int c)
{
	glLoadIdentity();
	glTranslatef((float)((c % 6) - 2.5f) * 22.0f, (float)((c / 6) % 5 - 2) * 20.0f, -150.0f - (c / 30) * 10.0f);
}

/* mode 0 = A, 1 = B, 2 = C */
static void DrawFrame(int mode, GLuint list)
{
	int c;

	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	for (c = 0; c < copies; c++)
	{
		PlaceCopy(c);
		if (mode == 1)
		{
			glCallList(list);
			continue;
		}
		glLockArrays(0, NUM_VERTS);
		if (mode == 0)
			glDrawElements(GL_TRIANGLES, NUM_IDX, GL_UNSIGNED_INT, idx32);
		else
			glDrawElements(GL_TRIANGLES, NUM_IDX, GL_UNSIGNED_SHORT, idx16);
		glUnlockArrays();
	}
}

static double Seconds(const struct EClockVal *a, const struct EClockVal *b, ULONG freq)
{
	const double ta = (double)a->ev_hi * 4294967296.0 + a->ev_lo;
	const double tb = (double)b->ev_hi * 4294967296.0 + b->ev_lo;

	return (tb - ta) / freq;
}

int main(int argc, char **argv)
{
	const char *names[3] = { "A arrays, GL_UNSIGNED_INT ", "B display list            ", "C arrays, GL_UNSIGNED_SHORT" };
	struct MsgPort *port;
	struct timerequest *tr;
	double drawTime[3] = { 0, 0, 0 }, frameTime[3] = { 0, 0, 0 }, compileTime = 0;
	long diffMax[3] = { 0, 0, 0 }, diffCount[3] = { 0, 0, 0 };
	GLenum listError = GL_NO_ERROR;
	double manyCompile[2], manyDelete[2];
	GLubyte colorTest[8];
	int frames = 100, mode, f, i, pass, showMode = -1;
	ULONG freq = 0;
	GLuint list = 0, tex = 0;
	struct EClockVal t0, t1, t2;

	if (argc > 3 && argv[1][0] == 's')
	{
		/* dltest show <mode> <seconds> */
		showMode = atoi(argv[2]);
		frames = atoi(argv[3]);
	}
	else
	{
		if (argc > 1) copies = atoi(argv[1]);
		if (argc > 2) frames = atoi(argv[2]);
	}

	port = CreateMsgPort();
	tr = (struct timerequest *)CreateIORequest(port, sizeof(*tr));
	if (!port || !tr || OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)tr, 0))
	{
		printf("Cannot open timer.device\n");
		return 20;
	}
	TimerBase = tr->tr_node.io_Device;

	MakeMesh();

	if (!MiniGLOpen())
	{
		printf("Cannot open minigl.library\n");
		return 20;
	}
	mglChooseWindowMode(GL_FALSE);
	mglChoosePixelDepth(32);
	mglChooseNumberOfBuffers(2);
	/* as the game (amiga_glimp.cpp): a Z buffer, and a vertex buffer larger than
	   the default 256, which drops what does not fit without an error */
	mglChooseZBufferDepth(24);
	mglChooseVertexBufferSize(2048);
	if (!mglCreateContext(0, 0, SCREEN_W, SCREEN_H))
	{
		printf("Cannot create a %dx%d MiniGL context\n", SCREEN_W, SCREEN_H);
		MiniGLClose();
		return 20;
	}
	mglLockMode(MGL_LOCK_AUTOMATIC);

	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TEX_SIZE, TEX_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, texdata);
	glEnable(GL_TEXTURE_2D);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

	glViewport(0, 0, SCREEN_W, SCREEN_H);
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glFrustum(-4.0, 4.0, -3.0, 3.0, 4.0, 1000.0);
	glMatrixMode(GL_MODELVIEW);
	glEnable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glClearColor(0.1f, 0.1f, 0.15f, 1.0f);

	SetArrays();

	if (showMode >= 0)
	{
		/* show one way for some seconds, for a screenshot: 0 A, 1 B, 2 C,
		   3 a list without the colour array with glColor red, 4 the same with arrays */
		GLuint showList = glGenLists(1);

		if (showMode >= 3)
			glDisableClientState(GL_COLOR_ARRAY);
		CompileList(showList, NUM_IDX, showMode < 3);
		glColor4ub(255, 255, 255, 255);
		for (f = 0; f < frames * 10; f++)
		{
			if (showMode >= 3)
			{
				int c;

				glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
				glColor4ub(255, 40, 40, 255);
				for (c = 0; c < copies; c++)
				{
					PlaceCopy(c);
					if (showMode == 3)
						glCallList(showList);
					else
					{
						glLockArrays(0, NUM_VERTS);
						glDrawElements(GL_TRIANGLES, NUM_IDX, GL_UNSIGNED_INT, idx32);
						glUnlockArrays();
					}
				}
			}
			else
				DrawFrame(showMode, showList);
			mglSwitchDisplay();
			Delay(5);
			if (SetSignal(0, 0) & SIGBREAKF_CTRL_C)
				break;
		}
		glDeleteLists(showList, 1);
		glDeleteTextures(1, &tex);
		mglDeleteContext();
		MiniGLClose();
		CloseDevice((struct IORequest *)tr);
		DeleteIORequest((struct IORequest *)tr);
		DeleteMsgPort(port);
		return 0;
	}

	/* B's list: the same arrays and indexes, compiled once */
	freq = ReadEClock(&t0);
	list = glGenLists(1);
	CompileList(list, NUM_IDX, 1);
	listError = glGetError();
	ReadEClock(&t1);
	compileTime = Seconds(&t0, &t1, freq);

	/* two passes (A B C A B C), the first to warm up */
	for (pass = 0; pass < 2; pass++)
	{
		for (mode = 0; mode < 3; mode++)
		{
			double dt = 0, ft = 0;

			for (f = 0; f < frames; f++)
			{
				ReadEClock(&t0);
				DrawFrame(mode, list);
				ReadEClock(&t1);
				if (f == frames - 1)
				{
					glReadPixels(SCREEN_W / 2 - READ_W / 2, SCREEN_H / 2 - READ_H / 2, READ_W, READ_H, GL_RGBA, GL_UNSIGNED_BYTE,
						mode == 0 ? shotA : shot);
					if (mode != 0)
					{
						for (i = 0; i < READ_W * READ_H * 4; i++)
						{
							long d = (long)shotA[i] - (long)shot[i];

							if ((i & 3) == 3) continue;
							if (d < 0) d = -d;
							if (d > diffMax[mode]) diffMax[mode] = d;
							if (d > 2) diffCount[mode]++;
						}
					}
				}
				mglSwitchDisplay();
				ReadEClock(&t2);
				dt += Seconds(&t0, &t1, freq);
				ft += Seconds(&t0, &t2, freq);
				if (SetSignal(0, 0) & SIGBREAKF_CTRL_C)
					break;
			}
			if (pass == 1)
			{
				drawTime[mode] = dt / frames;
				frameTime[mode] = ft / frames;
			}
		}
	}

	/* many lists: the compile time of each, small and large */
	{
		static GLuint lists[MANY_LISTS];
		int n;

		for (n = 0; n < 2; n++)
		{
			const int count = n ? NUM_IDX : SMALL_IDX;

			ReadEClock(&t0);
			for (i = 0; i < MANY_LISTS; i++)
			{
				lists[i] = glGenLists(1);
				CompileList(lists[i], count, 1);
			}
			ReadEClock(&t1);
			manyCompile[n] = Seconds(&t0, &t1, freq) / MANY_LISTS;
			ReadEClock(&t0);
			for (i = 0; i < MANY_LISTS; i++)
				glDeleteLists(lists[i], 1);
			ReadEClock(&t1);
			manyDelete[n] = Seconds(&t0, &t1, freq) / MANY_LISTS;
		}
	}

	/* a list without the colour array: does it take glColor at the call? */
	{
		GLuint nocolor = glGenLists(1);
		GLubyte arraysPixel[4], listPixel[4];

		glDisableClientState(GL_COLOR_ARRAY);
		CompileList(nocolor, NUM_IDX, 0);

		glColor4ub(255, 255, 255, 255);	/* compiled with white current: the call below asks red */
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glLoadIdentity();
		glTranslatef(0.0f, 0.0f, -40.0f);
		glColor4ub(255, 40, 40, 255);
		glLockArrays(0, NUM_VERTS);
		glDrawElements(GL_TRIANGLES, NUM_IDX, GL_UNSIGNED_INT, idx32);
		glUnlockArrays();
		glReadPixels(SCREEN_W / 2, SCREEN_H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, arraysPixel);
		mglSwitchDisplay();

		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glLoadIdentity();
		glTranslatef(0.0f, 0.0f, -40.0f);
		glColor4ub(255, 40, 40, 255);
		glCallList(nocolor);
		glReadPixels(SCREEN_W / 2, SCREEN_H / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, listPixel);
		mglSwitchDisplay();
		glDeleteLists(nocolor, 1);
		memcpy(colorTest, arraysPixel, 4);
		memcpy(colorTest + 4, listPixel, 4);
	}

	glDeleteLists(list, 1);
	glDeleteTextures(1, &tex);

	/* Nothing may print while the context is open */
	mglDeleteContext();
	MiniGLClose();
	CloseDevice((struct IORequest *)tr);
	DeleteIORequest((struct IORequest *)tr);
	DeleteMsgPort(port);

	printf("%d copies x %d vertexes, %d triangles = %d vertexes a frame, %d frames\n",
		copies, NUM_VERTS, NUM_TRIS, copies * NUM_VERTS, frames);
	printf("list compile: %.2f ms, glGetError after it: 0x%lx\n", compileTime * 1000.0, (unsigned long)listError);
	for (mode = 0; mode < 3; mode++)
	{
		printf("%s  draw calls %6.2f ms  frame %6.2f ms", names[mode], drawTime[mode] * 1000.0, frameTime[mode] * 1000.0);
		if (mode)
			printf("  image vs A: max diff %ld, %ld values > 2", diffMax[mode], diffCount[mode]);
		printf("\n");
	}
	printf("%d lists of %d indexes: compile %.3f ms each, delete %.3f ms each\n", MANY_LISTS, SMALL_IDX,
		manyCompile[0] * 1000.0, manyDelete[0] * 1000.0);
	printf("%d lists of %d indexes: compile %.3f ms each, delete %.3f ms each\n", MANY_LISTS, NUM_IDX,
		manyCompile[1] * 1000.0, manyDelete[1] * 1000.0);
	printf("no colour array, glColor 255,40,40 at the call: arrays pixel %d,%d,%d, list pixel %d,%d,%d\n",
		colorTest[0], colorTest[1], colorTest[2], colorTest[4], colorTest[5], colorTest[6]);
	return 0;
}
