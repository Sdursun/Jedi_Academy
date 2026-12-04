/*
 * JALauncher: the settings window in front of Jedi Academy.
 *
 * An MUI window on the Workbench screen with the settings that are worth
 * changing on an Amiga. They live in base/amiga.cfg, which autoexec_sp.cfg
 * runs at every start of the game, after openjk_sp.cfg, so they win over
 * what the game's menus saved. The launcher changes only its own "seta"
 * lines there and leaves the rest of the file (the fixed settings, key
 * bindings, sound) as it is.
 *
 * At the top: the version to start, MiniGL (jasp) or Vulkan (jasp_vk), and
 * the profile, which fills in the graphics settings for the machine:
 * PiStorm (the A1200 with Emu68 and the V3D GPU) or WinUAE (QuarkTex NG, the
 * host's GPU). Both are kept in amiga.cfg as comment lines.
 *
 * The "For WinUAE" group holds the Vulkan extras that are off by default
 * on every machine (r_vkmsaa, r_vkaniso, r_vkbloom, r_vkstencil): the A1200
 * cannot afford them, so the group is usable only with the WinUAE profile
 * and the Vulkan version.
 *
 * The language is chosen in the game's own menu (Setup, Text): the
 * launcher removes an se_language line it finds in amiga.cfg, which would
 * undo that choice at every start.
 *
 * Start saves and runs the chosen version from the launcher's own
 * directory, Save only saves, Cancel quits without saving.
 *
 *   JALauncher            the window (CLI or Workbench)
 *   JALauncher MAKEICON   writes JALauncher.info, the default tool icon
 *
 * Build (bebbo's m68k-amigaos-gcc; libmui.a has the varargs MUI_NewObject
 * and MUI_MakeObject, swapstack.o gives the program its own stack):
 *   m68k-amigaos-gcc -O2 -m68020 -noixemul -Wall -Wno-pointer-sign -s
 *     -o JALauncher jalauncher.c .../libnix/lib/swapstack.o -lmui -lamiga
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <intuition/intuition.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <libraries/mui.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/icon.h>
#include <proto/muimaster.h>
#include <clib/alib_protos.h>

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static const char version[] = "$VER: JALauncher 2.0 (04.12.2026)";

#define CFGNAME   "base/amiga.cfg"

struct IntuitionBase *IntuitionBase;
struct Library *IconBase, *MUIMasterBase;

/* MUI needs more than the 4 KB a Shell gives (the A1200 reset when the
   launcher started from one): libnix's swapstack.o, linked in, gives the
   program this much. */
unsigned long __stack = 65536;


/* ------------------------------------------------------------------ */
/* the settings                                                        */

enum { P_PISTORM, P_WINUAE, NPROFILES };
enum { V_MINIGL, V_VULKAN, NVERSIONS };

/* the choices kept as comment lines in amiga.cfg */
enum { T_PROFILE, T_VERSION, NTAGS };
static const char *tagnames[NTAGS] = { "// launcher profile: ", "// launcher version: " };
static const char *tagkeys[NTAGS][2] = { { "pistorm", "winuae" }, { "minigl", "vulkan" } };
static int tagvalue[NTAGS];

static const char *profilelabels[] = { "PiStorm (A1200)", "WinUAE", NULL };
static const char *versionlabels[] = { "MiniGL (jasp)", "Vulkan (jasp_vk)", NULL };
static const char *gamenames[] = { "jasp", "jasp_vk" };

/* r_mode numbers of the game (tr_init.cpp vidModes) */
static const char *modelabels[] = { "640 x 480", "800 x 600", "1024 x 768", "1280 x 1024",
                                    "1280 x 720", "1920 x 1080", NULL };
static const char *modevalues[] = { "3", "4", "6", "8", "13", "14" };

static const char *shadowlabels[] = { "Off", "Blob", NULL };
static const char *shadowvalues[] = { "0", "1" };   /* volumes: the WinUAE group */

static const char *filterlabels[] = { "Bilinear", "Trilinear", NULL };
static const char *filtervalues[] = { "GL_LINEAR_MIPMAP_NEAREST", "GL_LINEAR_MIPMAP_LINEAR" };

static const char *sublabels[] = { "Off", "All dialogue", "Cutscenes only", NULL };
static const char *subvalues[] = { "0", "1", "2" };

static const char *msaalabels[] = { "Off", "2x", "4x", NULL };
static const char *msaavalues[] = { "0", "2", "4" };

static const char *anisolabels[] = { "Off", "2x", "4x", "8x", "16x", NULL };
static const char *anisovalues[] = { "0", "2", "4", "8", "16" };

enum { K_CYCLE, K_CHECK };
enum { G_GRAPHICS, G_WINUAE, G_GAME, NGROUPS };

enum { S_MODE, S_SHADOWS, S_FILTER, S_DETAIL, S_SKY, S_GRASS, S_DLIGHT,
       S_MSAA, S_ANISO, S_BLOOM, S_STENCIL, S_SUBS, NSETTINGS };

struct setting {
	const char *cvar;
	const char *label;
	int kind;
	int group;
	const char **labels;      /* cycle: the choices */
	const char **values;      /* cycle: their cvar values */
	int invert;               /* checkbox: ticked means "0" (r_fastsky) */
	int profile[NPROFILES];   /* the profile's choice; -1 not a graphics setting */
	int deflt;                /* not a graphics setting: when amiga.cfg has no line */
};

static struct setting settings[NSETTINGS] = {
	/* PiStorm: the settings the game has been played with on the A1200 (2026-12-02).
	   WinUAE: everything on, but the Vulkan extras off as on the A1200.
	   Both at 800x600: on the A1200 it costs only 0.5-1 fps against 640x480
	   (the user's choices, 2026-12-04). */
	{ "r_mode",           "Resolution",        K_CYCLE, G_GRAPHICS, modelabels,   modevalues,   0, { 1, 1 }, 1 },
	{ "cg_shadows",       "Shadows",           K_CYCLE, G_GRAPHICS, shadowlabels, shadowvalues, 0, { 1, 1 }, 1 },
	{ "r_textureMode",    "Texture filter",    K_CYCLE, G_GRAPHICS, filterlabels, filtervalues, 0, { 1, 1 }, 1 },
	{ "r_detailtextures", "Detail textures",   K_CHECK, G_GRAPHICS, NULL,         NULL,         0, { 1, 1 }, 1 },
	{ "r_fastsky",        "Clouds in the sky", K_CHECK, G_GRAPHICS, NULL,         NULL,         1, { 1, 1 }, 1 },
	{ "r_surfaceSprites", "Grass",             K_CHECK, G_GRAPHICS, NULL,         NULL,         0, { 1, 1 }, 1 },
	{ "r_dynamiclight",   "Dynamic lights",    K_CHECK, G_GRAPHICS, NULL,         NULL,         0, { 1, 1 }, 1 },
	{ "r_vkmsaa",         "Antialiasing",      K_CYCLE, G_WINUAE,   msaalabels,   msaavalues,   0, { 0, 0 }, 0 },
	{ "r_vkaniso",        "Anisotropic filter", K_CYCLE, G_WINUAE,  anisolabels,  anisovalues,  0, { 0, 0 }, 0 },
	{ "r_vkbloom",        "Bloom",             K_CHECK, G_WINUAE,   NULL,         NULL,         0, { 0, 0 }, 0 },
	{ "r_vkstencil",      "Shadow volumes",    K_CHECK, G_WINUAE,   NULL,         NULL,         0, { 0, 0 }, 0 },
	{ "g_subtitles",      "Subtitles",         K_CYCLE, G_GAME,     sublabels,    subvalues,    0, { -1, -1 }, 0 },
};

static int value[NSETTINGS];   /* cycle index, or 0/1 for a checkbox */

/* ------------------------------------------------------------------ */
/* amiga.cfg                                                           */

static char *cfgtext;          /* the file, 0-terminated */
static long cfglen;

/* the game's own config: where a setting amiga.cfg lacks comes from */
static char *gametext;
static long gamelen;

static char *load_file(const char *name, long *len)
{
	char *text = NULL;
	BPTR fh = Open((STRPTR)name, MODE_OLDFILE);

	*len = 0;
	if (!fh)
		return NULL;
	Seek(fh, 0, OFFSET_END);
	*len = Seek(fh, 0, OFFSET_BEGINNING);
	if (*len > 0 && (text = AllocVec(*len + 1, MEMF_ANY)) != NULL)
	{
		if (Read(fh, text, *len) != *len)
		{
			FreeVec(text);
			text = NULL;
		}
		else
			text[*len] = 0;
	}
	if (!text)
		*len = 0;
	Close(fh);
	return text;
}

static int find_line(const char *cvar, long *start, long *end);

/* Settings the launcher no longer sets, whose lines in amiga.cfg would
   override the game's menus: taken out of the text, so the next save
   writes the file without them. */
static const char *obsolete[] = { "se_language", NULL };

static void load_cfg(void)
{
	long s, e;
	int i;

	cfgtext = load_file(CFGNAME, &cfglen);
	for (i = 0; obsolete[i]; i++)
		while (find_line(obsolete[i], &s, &e))
		{
			while (e < cfglen && (cfgtext[e] == '\r' || cfgtext[e] == '\n'))
				e++;
			memmove(cfgtext + s, cfgtext + e, cfglen - e + 1);
			cfglen -= e - s;
		}
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int strnieq(const char *a, const char *b, int n)
{
	while (n--)
	{
		if (lower(*a) != lower(*b))
			return 0;
		if (!*a)
			return 1;
		a++, b++;
	}
	return 1;
}

/* Finds the line that sets cvar: "seta cvar ..." or "set cvar ...". The
   line runs from *start to *end (the end-of-line characters not included). */
static int find_line_in(const char *text, long len, const char *cvar, long *start, long *end)
{
	long pos = 0;
	int n = strlen(cvar);

	while (text && pos < len)
	{
		long s = pos, e = pos;
		const char *p;

		while (e < len && text[e] != '\n' && text[e] != '\r')
			e++;
		p = text + s;
		while (*p == ' ' || *p == '\t')
			p++;
		if (strnieq(p, "seta", 4) && (p[4] == ' ' || p[4] == '\t'))
			p += 4;
		else if (strnieq(p, "set", 3) && (p[3] == ' ' || p[3] == '\t'))
			p += 3;
		else
			p = NULL;
		if (p)
		{
			while (*p == ' ' || *p == '\t')
				p++;
			if (strnieq(p, cvar, n) && (p[n] == ' ' || p[n] == '\t'))
			{
				*start = s;
				*end = e;
				return 1;
			}
		}
		pos = e;
		while (pos < len && (text[pos] == '\n' || text[pos] == '\r'))
			pos++;
	}
	return 0;
}

static int find_line(const char *cvar, long *start, long *end)
{
	return find_line_in(cfgtext, cfglen, cvar, start, end);
}

/* The comment line of a tag: from *start to *end. */
static int find_tag(int t, long *start, long *end)
{
	char *p;

	if (!cfgtext || !(p = strstr(cfgtext, tagnames[t])))
		return 0;
	*start = p - cfgtext;
	for (*end = *start; *end < cfglen && cfgtext[*end] != '\n' && cfgtext[*end] != '\r'; (*end)++)
		;
	return 1;
}

/* The value on a setting's line, without the quotes, into buf. */
static int read_value(const char *text, long len, const char *cvar, char *buf, int size)
{
	long s, e;
	const char *p, *q;
	int n;

	if (!find_line_in(text, len, cvar, &s, &e))
		return 0;
	p = text + s;
	while (p < text + e && *p != ' ' && *p != '\t') p++;        /* seta */
	while (p < text + e && (*p == ' ' || *p == '\t')) p++;
	while (p < text + e && *p != ' ' && *p != '\t') p++;        /* the name */
	while (p < text + e && (*p == ' ' || *p == '\t')) p++;
	if (p < text + e && *p == '"')
	{
		p++;
		for (q = p; q < text + e && *q != '"'; q++)
			;
	}
	else
		for (q = p; q < text + e && *q != ' ' && *q != '\t'; q++)
			;
	n = q - p;
	if (n >= size)
		n = size - 1;
	memcpy(buf, p, n);
	buf[n] = 0;
	return 1;
}

static void apply_profile(int p)
{
	int i;
	for (i = 0; i < NSETTINGS; i++)
		if (settings[i].profile[p] >= 0)
			value[i] = settings[i].profile[p];
}

static void read_settings(void)
{
	char buf[64];
	long s, e;
	int i, j, t;

	/* the saved profile and version, else PiStorm and MiniGL; the
	   profile's values stand in for missing lines */
	for (t = 0; t < NTAGS; t++)
	{
		tagvalue[t] = 0;
		if (find_tag(t, &s, &e))
			for (j = 0; j < 2; j++)
				if (strnieq(cfgtext + s + strlen(tagnames[t]), tagkeys[t][j], strlen(tagkeys[t][j])))
					tagvalue[t] = j;
	}
	for (i = 0; i < NSETTINGS; i++)
		value[i] = settings[i].profile[tagvalue[T_PROFILE]] >= 0
		           ? settings[i].profile[tagvalue[T_PROFILE]] : settings[i].deflt;

	for (i = 0; i < NSETTINGS; i++)
	{
		/* amiga.cfg, else what the game saved last (openjk_sp.cfg) */
		if (!read_value(cfgtext, cfglen, settings[i].cvar, buf, sizeof(buf))
		    && !read_value(gametext, gamelen, settings[i].cvar, buf, sizeof(buf)))
			continue;
		if (settings[i].kind == K_CYCLE)
		{
			for (j = 0; settings[i].labels[j]; j++)
				if (strnieq(buf, settings[i].values[j], 64))
					value[i] = j;
		}
		else
		{
			int on = atoi(buf) > 0;      /* the r_vk cvars' "-1" is off */
			value[i] = settings[i].invert ? !on : on;
		}
	}
	/* cg_shadows 2 (volumes) is the WinUAE group's checkbox; here it is a blob */
	if (read_value(cfgtext, cfglen, "cg_shadows", buf, sizeof(buf)) && buf[0] == '2')
		value[S_SHADOWS] = 1;
}

/* The WinUAE group counts only in WinUAE with the Vulkan version. */
static int winuae_extras(void)
{
	return tagvalue[T_PROFILE] == P_WINUAE && tagvalue[T_VERSION] == V_VULKAN;
}

static const char *cvar_value(int i)
{
	if (settings[i].group == G_WINUAE && !winuae_extras())
		return "0";
	if (i == S_SHADOWS && value[S_SHADOWS] && value[S_STENCIL] && winuae_extras())
		return "2";      /* with a stencil buffer: shadow volumes */
	if (settings[i].kind == K_CYCLE)
		return settings[i].values[value[i]];
	return (settings[i].invert ? !value[i] : value[i]) ? "1" : "0";
}

/* Writes amiga.cfg: each setting's line replaced where it is, the missing
   ones and the tag lines added at the end. */
static int save_cfg(void)
{
	const char *eol = "\n";
	char line[128];
	long pos;
	int i, added = 0;
	BPTR fh;
	long s[NSETTINGS + NTAGS], e[NSETTINGS + NTAGS];
	int have[NSETTINGS + NTAGS];

	if (cfgtext && strstr(cfgtext, "\r\n"))
		eol = "\r\n";

	for (i = 0; i < NSETTINGS; i++)
		have[i] = find_line(settings[i].cvar, &s[i], &e[i]);
	for (i = 0; i < NTAGS; i++)
		have[NSETTINGS + i] = find_tag(i, &s[NSETTINGS + i], &e[NSETTINGS + i]);

	fh = Open((STRPTR)CFGNAME, MODE_NEWFILE);
	if (!fh)
		return 0;

	/* the old text, with the known lines swapped as they come */
	pos = 0;
	while (cfgtext && pos < cfglen)
	{
		long next = cfglen;
		int which = -1;

		for (i = 0; i < NSETTINGS + NTAGS; i++)
			if (have[i] && s[i] >= pos && s[i] < next)
				next = s[i], which = i;
		Write(fh, cfgtext + pos, next - pos);
		if (which < 0)
			break;
		if (which >= NSETTINGS)
			sprintf(line, "%s%s", tagnames[which - NSETTINGS],
			        tagkeys[which - NSETTINGS][tagvalue[which - NSETTINGS]]);
		else
			sprintf(line, "seta %s \"%s\"", settings[which].cvar, cvar_value(which));
		pos = e[which];
		Write(fh, line, strlen(line));
	}

	/* the ones the file did not have */
	if (cfglen && cfgtext[cfglen - 1] != '\n')
		Write(fh, (APTR)eol, strlen(eol));
	for (i = 0; i < NSETTINGS + NTAGS; i++)
	{
		if (have[i])
			continue;
		if (!added++ && !strstr(cfgtext ? cfgtext : "", "// set by JALauncher"))
		{
			sprintf(line, "%s// set by JALauncher%s", eol, eol);
			Write(fh, line, strlen(line));
		}
		if (i >= NSETTINGS)
			sprintf(line, "%s%s%s", tagnames[i - NSETTINGS], tagkeys[i - NSETTINGS][tagvalue[i - NSETTINGS]], eol);
		else
			sprintf(line, "seta %s \"%s\"%s", settings[i].cvar, cvar_value(i), eol);
		Write(fh, line, strlen(line));
	}
	Close(fh);

	/* what is on disk now, for the next save */
	if (cfgtext)
		FreeVec(cfgtext);
	cfgtext = NULL;
	cfglen = 0;
	load_cfg();
	return 1;
}

/* ------------------------------------------------------------------ */
/* the window                                                          */

enum { ID_PROFILE = 1, ID_VERSION, ID_START, ID_SAVE };

static Object *app, *win, *profcyc, *vercyc, *winuaegrp, *gadget[NSETTINGS];

static int run_game(void)
{
	/* Asynchronous, input and output NIL: as with "Run >NIL: jasp" (with
	   no output handle the game quit during start-up); the launcher's
	   directory is the current one (CurrentDir in main). */
	char cmd[64];
	BPTR in = Open((STRPTR)"NIL:", MODE_OLDFILE);
	BPTR out = Open((STRPTR)"NIL:", MODE_NEWFILE);

	strcpy(cmd, gamenames[tagvalue[T_VERSION]]);
	if (!in || !out || SystemTags((STRPTR)cmd,
	                              SYS_Input, (ULONG)in,
	                              SYS_Output, (ULONG)out,
	                              SYS_Asynch, TRUE,
	                              NP_StackSize, 65536,
	                              TAG_END) == -1)
	{
		if (in) Close(in);
		if (out) Close(out);
		return 0;
	}
	return 1;
}

static void make_icon(void)
{
	struct DiskObject *dobj = GetDefDiskObject(WBTOOL);
	if (dobj)
	{
		if (!PutDiskObject((STRPTR)"PROGDIR:JALauncher", dobj))
			PutStr((STRPTR)"JALauncher: could not write the icon\n");
		FreeDiskObject(dobj);
	}
}

static Object *make_gadget(int i)
{
	if (settings[i].kind == K_CYCLE)
		gadget[i] = MUI_MakeObject(MUIO_Cycle, (ULONG)settings[i].label, (ULONG)settings[i].labels);
	else
		gadget[i] = MUI_MakeObject(MUIO_Checkmark, (ULONG)settings[i].label);
	return gadget[i];
}

/* A two-column group of a settings group: label, gadget. */
static Object *make_group(int group, const char *title)
{
	/* the children go in with the tags: MUI 3.8 does not lay out a
	   group that got them through OM_ADDMEMBER before the window opened */
	struct TagItem tags[8 + 4 * NSETTINGS];
	int i, n = 0;

	tags[n].ti_Tag = MUIA_Group_Columns, tags[n++].ti_Data = 2;
	tags[n].ti_Tag = MUIA_Frame, tags[n++].ti_Data = MUIV_Frame_Group;
	tags[n].ti_Tag = MUIA_FrameTitle, tags[n++].ti_Data = (ULONG)title;
	tags[n].ti_Tag = MUIA_Background, tags[n++].ti_Data = MUII_GroupBack;
	for (i = 0; i < NSETTINGS; i++)
	{
		Object *label, *gad;
		if (settings[i].group != group)
			continue;
		label = settings[i].kind == K_CYCLE ? Label1(settings[i].label) : Label(settings[i].label);
		gad = make_gadget(i);
		if (gad && settings[i].kind == K_CHECK)
			gad = HGroup, Child, gad, Child, HSpace(0), End;
		if (!label || !gad)
			return NULL;
		tags[n].ti_Tag = Child, tags[n++].ti_Data = (ULONG)label;
		tags[n].ti_Tag = Child, tags[n++].ti_Data = (ULONG)gad;
	}
	tags[n].ti_Tag = TAG_DONE;
	return MUI_NewObjectA((CONST_STRPTR)MUIC_Group, tags);
}

static void show_values(void)
{
	int i;
	for (i = 0; i < NSETTINGS; i++)
		nnset(gadget[i], settings[i].kind == K_CYCLE ? MUIA_Cycle_Active : MUIA_Selected, value[i]);
	set(winuaegrp, MUIA_Disabled, !winuae_extras());
}

static void take_values(void)
{
	ULONG v;
	int i;
	for (i = 0; i < NSETTINGS; i++)
	{
		v = 0;
		get(gadget[i], settings[i].kind == K_CYCLE ? MUIA_Cycle_Active : MUIA_Selected, &v);
		value[i] = settings[i].kind == K_CYCLE ? (int)v : v != 0;
	}
}

int main(int argc, char **argv)
{
	Object *graphics, *game, *start, *save, *cancel;
	BPTR olddir = 0, progdir = 0;
	ULONG sigs = 0, v;
	int running = 1, novk = 0;
	BPTR lock;

	IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 39);
	IconBase = OpenLibrary((STRPTR)"icon.library", 39);
	if (!IntuitionBase || !IconBase)
		goto out;

	progdir = GetProgramDir();
	if (progdir)
		olddir = CurrentDir(progdir);

	if (argc > 1 && strnieq(argv[1], "MAKEICON", 9))
	{
		make_icon();
		goto out;
	}

	if (!(MUIMasterBase = OpenLibrary((STRPTR)MUIMASTER_NAME, 19)))
	{
		PutStr((STRPTR)"JALauncher needs MUI (muimaster.library 19 or newer)\n");
		goto out;
	}

	load_cfg();
	gametext = load_file("base/openjk_sp.cfg", &gamelen);
	read_settings();
	/* a package without jasp_vk (release 0.2 has only jasp): MiniGL, and
	   the Version cycle is disabled */
	if ((lock = Lock((STRPTR)gamenames[1], ACCESS_READ)))
		UnLock(lock);
	else
		tagvalue[T_VERSION] = 0, novk = 1;

	graphics = make_group(G_GRAPHICS, "Graphics");
	winuaegrp = make_group(G_WINUAE, "For WinUAE (Vulkan)");
	game = make_group(G_GAME, "Game");
	profcyc = MUI_MakeObject(MUIO_Cycle, (ULONG)"Profile", (ULONG)profilelabels);
	vercyc = MUI_MakeObject(MUIO_Cycle, (ULONG)"Version", (ULONG)versionlabels);
	start = MUI_MakeObject(MUIO_Button, (ULONG)"_Start");
	save = MUI_MakeObject(MUIO_Button, (ULONG)"S_ave");
	cancel = MUI_MakeObject(MUIO_Button, (ULONG)"_Cancel");
	if (!graphics || !winuaegrp || !game || !profcyc || !vercyc || !start || !save || !cancel)
	{
		PutStr((STRPTR)"JALauncher: could not make the gadgets\n");
		goto out;
	}

	app = ApplicationObject,
		MUIA_Application_Title, (ULONG)"JALauncher",
		MUIA_Application_Version, (ULONG)version,
		MUIA_Application_Copyright, (ULONG)"OpenJK, GPL 2",
		MUIA_Application_Description, (ULONG)"Settings for Jedi Academy",
		MUIA_Application_Base, (ULONG)"JALAUNCHER",
		SubWindow, win = WindowObject,
			MUIA_Window_Title, (ULONG)"Jedi Academy 0.2",
			MUIA_Window_ID, MAKE_ID('J', 'A', 'L', 'N'),
			WindowContents, VGroup,
				Child, ColGroup(2), GroupFrameT("Start"),
					Child, Label1("Version"), Child, vercyc,
					Child, Label1("Profile"), Child, profcyc,
				End,
				Child, graphics,
				Child, winuaegrp,
				Child, game,
				Child, HGroup, MUIA_Group_SameSize, TRUE,
					Child, start, Child, save, Child, cancel,
				End,
			End,
		End,
	End;
	if (!app)
	{
		PutStr((STRPTR)"JALauncher: could not make the window\n");
		goto out;
	}

	nnset(vercyc, MUIA_Cycle_Active, tagvalue[T_VERSION]);
	set(vercyc, MUIA_Disabled, novk);
	nnset(profcyc, MUIA_Cycle_Active, tagvalue[T_PROFILE]);
	show_values();

	DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE,
	         (ULONG)app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
	DoMethod(cancel, MUIM_Notify, MUIA_Pressed, FALSE,
	         (ULONG)app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
	DoMethod(start, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)app, 2, MUIM_Application_ReturnID, ID_START);
	DoMethod(save, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)app, 2, MUIM_Application_ReturnID, ID_SAVE);
	DoMethod(profcyc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime,
	         (ULONG)app, 2, MUIM_Application_ReturnID, ID_PROFILE);
	DoMethod(vercyc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime,
	         (ULONG)app, 2, MUIM_Application_ReturnID, ID_VERSION);

	set(win, MUIA_Window_Open, TRUE);
	v = 0;
	get(win, MUIA_Window_Open, &v);
	if (!v)
	{
		PutStr((STRPTR)"JALauncher: could not open the window\n");
		goto out;
	}

	while (running)
	{
		switch (DoMethod(app, MUIM_Application_NewInput, (ULONG)&sigs))
		{
		case MUIV_Application_ReturnID_Quit:
			running = 0;
			break;
		case ID_PROFILE:
			/* the profile's values into the graphics gadgets */
			take_values();
			get(profcyc, MUIA_Cycle_Active, &v);
			tagvalue[T_PROFILE] = v;
			apply_profile(v);
			show_values();
			break;
		case ID_VERSION:
			get(vercyc, MUIA_Cycle_Active, &v);
			tagvalue[T_VERSION] = v;
			set(winuaegrp, MUIA_Disabled, !winuae_extras());
			break;
		case ID_START:
			take_values();
			if (save_cfg() && run_game())
				running = 0;
			else
				DisplayBeep(NULL);
			break;
		case ID_SAVE:
			take_values();
			if (!save_cfg())
				DisplayBeep(NULL);
			break;
		}
		if (running && sigs)
		{
			sigs = Wait(sigs | SIGBREAKF_CTRL_C);
			if (sigs & SIGBREAKF_CTRL_C)
				running = 0;
		}
	}

out:
	if (app)
		MUI_DisposeObject(app);
	if (cfgtext)
		FreeVec(cfgtext);
	if (gametext)
		FreeVec(gametext);
	if (progdir)
		CurrentDir(olddir);
	if (MUIMasterBase) CloseLibrary(MUIMasterBase);
	if (IconBase) CloseLibrary(IconBase);
	if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
	return 0;
}
