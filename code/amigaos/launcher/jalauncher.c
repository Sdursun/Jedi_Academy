/*
 * JALauncher: the settings window in front of Jedi Academy (jasp).
 *
 * A GadTools window on the Workbench screen with the graphics and language
 * settings that are worth changing on an Amiga. They live in
 * base/amiga.cfg, which autoexec_sp.cfg runs at every start of the game,
 * after openjk_sp.cfg, so they win over what the game's menus saved. The
 * launcher changes only its own "seta" lines there and leaves the rest of
 * the file (the fixed settings, key bindings, sound) as it is.
 *
 * The profile at the top fills in the graphics settings for the machine:
 * PiStorm (the A1200 with Emu68 and the PiStorm3D MiniGL) or WinUAE (QuarkTex
 * NG, the host's OpenGL). The chosen profile is kept in amiga.cfg as a
 * comment line.
 *
 * Start saves and runs jasp from the launcher's own directory, Save only
 * saves, Cancel quits without saving. No keyboard shortcuts.
 *
 *   JALauncher            the window (CLI or Workbench)
 *   JALauncher MAKEICON   writes JALauncher.info, the default tool icon
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <graphics/text.h>
#include <graphics/gfxbase.h>
#include <intuition/intuitionbase.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#include <proto/icon.h>

#include <string.h>
#include <stdio.h>

static const char version[] = "$VER: JALauncher 1.0 (02.12.2026)";

#define CFGNAME   "base/amiga.cfg"
#define GAMENAME  "jasp"
#define PROFTAG   "// launcher profile: "

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *GadToolsBase, *IconBase;

/* ------------------------------------------------------------------ */
/* the settings                                                        */

enum { P_PISTORM, P_WINUAE, NPROFILES };

static STRPTR profilelabels[] = { (STRPTR)"PiStorm (A1200)", (STRPTR)"WinUAE", NULL };
static const char *profilekeys[] = { "pistorm", "winuae" };

/* r_mode numbers of the game (tr_init.cpp vidModes) */
static STRPTR modelabels[] = { (STRPTR)"640 x 480", (STRPTR)"800 x 600", (STRPTR)"1024 x 768",
                               (STRPTR)"1280 x 1024", NULL };
static const char *modevalues[] = { "3", "4", "6", "8" };

static STRPTR shadowlabels[] = { (STRPTR)"Off", (STRPTR)"Blob", NULL };
static const char *shadowvalues[] = { "0", "1" };   /* MiniGL has no stencil: no volumes */

static STRPTR filterlabels[] = { (STRPTR)"Bilinear", (STRPTR)"Trilinear", NULL };
static const char *filtervalues[] = { "GL_LINEAR_MIPMAP_NEAREST", "GL_LINEAR_MIPMAP_LINEAR" };

static STRPTR langlabels[] = { (STRPTR)"English", (STRPTR)"Turkish", NULL };
static const char *langvalues[] = { "english", "turkish" };

static STRPTR sublabels[] = { (STRPTR)"Off", (STRPTR)"All dialogue", (STRPTR)"Cutscenes only", NULL };
static const char *subvalues[] = { "0", "1", "2" };

enum { S_MODE, S_SHADOWS, S_FILTER, S_DETAIL, S_SKY, S_GRASS, S_DLIGHT, S_LANG, S_SUBS, NSETTINGS };

struct setting {
	const char *cvar;
	const char *label;
	int kind;                 /* CYCLE_KIND or CHECKBOX_KIND */
	STRPTR *labels;           /* cycle: the choices */
	const char **values;      /* cycle: their cvar values */
	int invert;               /* checkbox: ticked means "0" (r_fastsky) */
	int profile[NPROFILES];   /* graphics: the profile's choice; -1 not a graphics setting */
	int deflt;                /* not a graphics setting: when amiga.cfg has no line */
};

static struct setting settings[NSETTINGS] = {
	/* PiStorm: the settings the game has been played with on the A1200 (2026-12-02).
	   WinUAE: everything on, at a bigger resolution. */
	{ "r_mode",           "Resolution",      CYCLE_KIND,    modelabels,   modevalues,   0, { 0, 2 }, 0 },
	{ "cg_shadows",       "Shadows",         CYCLE_KIND,    shadowlabels, shadowvalues, 0, { 1, 1 }, 1 },
	{ "r_textureMode",    "Texture filter",  CYCLE_KIND,    filterlabels, filtervalues, 0, { 1, 1 }, 1 },
	{ "r_detailtextures", "Detail textures", CHECKBOX_KIND, NULL,         NULL,         0, { 1, 1 }, 1 },
	{ "r_fastsky",        "Clouds in the sky", CHECKBOX_KIND, NULL,       NULL,         1, { 1, 1 }, 1 },
	{ "r_surfaceSprites", "Grass",           CHECKBOX_KIND, NULL,         NULL,         0, { 1, 1 }, 1 },
	{ "r_dynamiclight",   "Dynamic lights",  CHECKBOX_KIND, NULL,         NULL,         0, { 1, 1 }, 1 },
	{ "se_language",      "Language",        CYCLE_KIND,    langlabels,   langvalues,   0, { -1, -1 }, 0 },
	{ "g_subtitles",      "Subtitles",       CYCLE_KIND,    sublabels,    subvalues,    0, { -1, -1 }, 0 },
};

static int value[NSETTINGS];   /* cycle index, or 0/1 for a checkbox */
static int profile = P_PISTORM;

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

static void load_cfg(void)
{
	cfgtext = load_file(CFGNAME, &cfglen);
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

/* The value on a setting's line, without the quotes, into buf. */
static int read_value(const char *text, long len, const char *cvar, char *buf, int size)
{
	long s, e;
	const char *p, *q, *cfgtext = text;
	int n;

	if (!find_line_in(text, len, cvar, &s, &e))
		return 0;
	p = cfgtext + s;
	while (p < cfgtext + e && *p != ' ' && *p != '\t') p++;        /* seta */
	while (p < cfgtext + e && (*p == ' ' || *p == '\t')) p++;
	while (p < cfgtext + e && *p != ' ' && *p != '\t') p++;        /* the name */
	while (p < cfgtext + e && (*p == ' ' || *p == '\t')) p++;
	if (p < cfgtext + e && *p == '"')
	{
		p++;
		for (q = p; q < cfgtext + e && *q != '"'; q++)
			;
	}
	else
		for (q = p; q < cfgtext + e && *q != ' ' && *q != '\t'; q++)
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
	int i, j;

	/* the saved profile, else PiStorm; its values stand in for missing lines */
	profile = P_PISTORM;
	if (cfgtext)
	{
		char *p = strstr(cfgtext, PROFTAG);
		if (p)
			for (j = 0; j < NPROFILES; j++)
				if (strnieq(p + strlen(PROFTAG), profilekeys[j], strlen(profilekeys[j])))
					profile = j;
	}
	for (i = 0; i < NSETTINGS; i++)
		value[i] = settings[i].profile[profile] >= 0 ? settings[i].profile[profile] : settings[i].deflt;

	for (i = 0; i < NSETTINGS; i++)
	{
		/* amiga.cfg, else what the game saved last (openjk_sp.cfg) */
		if (!read_value(cfgtext, cfglen, settings[i].cvar, buf, sizeof(buf))
		    && !read_value(gametext, gamelen, settings[i].cvar, buf, sizeof(buf)))
			continue;
		if (settings[i].kind == CYCLE_KIND)
		{
			for (j = 0; settings[i].labels[j]; j++)
				if (strnieq(buf, settings[i].values[j], 64))
					value[i] = j;
		}
		else
		{
			int on = buf[0] != '0';
			value[i] = settings[i].invert ? !on : on;
		}
	}
}

static const char *cvar_value(int i)
{
	if (settings[i].kind == CYCLE_KIND)
		return settings[i].values[value[i]];
	return (settings[i].invert ? !value[i] : value[i]) ? "1" : "0";
}

/* Writes amiga.cfg: each setting's line replaced where it is, the missing
   ones and the profile line added at the end. */
static int save_cfg(void)
{
	const char *eol = "\n";
	char line[128];
	long pos;
	int i, added = 0;
	BPTR fh;
	long s[NSETTINGS], e[NSETTINGS];
	int have[NSETTINGS];
	long ps = -1, pe = -1;

	if (cfgtext && strstr(cfgtext, "\r\n"))
		eol = "\r\n";

	for (i = 0; i < NSETTINGS; i++)
		have[i] = find_line(settings[i].cvar, &s[i], &e[i]);
	if (cfgtext)
	{
		char *p = strstr(cfgtext, PROFTAG);
		if (p)
		{
			ps = p - cfgtext;
			for (pe = ps; pe < cfglen && cfgtext[pe] != '\n' && cfgtext[pe] != '\r'; pe++)
				;
		}
	}

	fh = Open((STRPTR)CFGNAME, MODE_NEWFILE);
	if (!fh)
		return 0;

	/* the old text, with the known lines swapped as they come */
	pos = 0;
	while (cfgtext && pos < cfglen)
	{
		long next = cfglen;
		int which = -1;

		for (i = 0; i < NSETTINGS; i++)
			if (have[i] && s[i] >= pos && s[i] < next)
				next = s[i], which = i;
		if (ps >= pos && ps < next)
			next = ps, which = NSETTINGS;
		Write(fh, cfgtext + pos, next - pos);
		if (which < 0)
			break;
		if (which == NSETTINGS)
		{
			sprintf(line, "%s%s", PROFTAG, profilekeys[profile]);
			pos = pe;
		}
		else
		{
			sprintf(line, "seta %s \"%s\"", settings[which].cvar, cvar_value(which));
			pos = e[which];
		}
		Write(fh, line, strlen(line));
	}

	/* the ones the file did not have */
	if (cfglen && cfgtext[cfglen - 1] != '\n')
		Write(fh, (APTR)eol, strlen(eol));
	for (i = 0; i <= NSETTINGS; i++)
	{
		if (i < NSETTINGS ? have[i] : ps >= 0)
			continue;
		if (!added++)
		{
			sprintf(line, "%s// set by JALauncher%s", eol, eol);
			Write(fh, line, strlen(line));
		}
		if (i == NSETTINGS)
			sprintf(line, "%s%s%s", PROFTAG, profilekeys[profile], eol);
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

enum { G_PROFILE = 100, G_START, G_SAVE, G_CANCEL };

static struct Gadget *gadget[NSETTINGS], *profgad;

static void run_game(void)
{
	/* Asynchronous, input and output NIL: as with "Run >NIL: jasp" (with
	   no output handle the game quit during start-up); the launcher's
	   directory is the current one (CurrentDir in main). */
	BPTR in = Open((STRPTR)"NIL:", MODE_OLDFILE);
	BPTR out = Open((STRPTR)"NIL:", MODE_NEWFILE);

	if (!in || !out || SystemTags((STRPTR)GAMENAME,
	                              SYS_Input, (ULONG)in,
	                              SYS_Output, (ULONG)out,
	                              SYS_Asynch, TRUE,
	                              NP_StackSize, 65536,
	                              TAG_END) == -1)
	{
		if (in) Close(in);
		if (out) Close(out);
		DisplayBeep(NULL);
	}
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

int main(int argc, char **argv)
{
	struct Screen *scr = NULL;
	APTR vi = NULL;
	struct Gadget *glist = NULL, *g;
	struct Window *win = NULL;
	struct NewGadget ng;
	struct RastPort rp;
	BPTR olddir = 0, progdir = 0;
	int i, done = 0, labelw = 0, gadw, fonth, row, y, x0;
	int bw, winw;
	static const char *buttons[] = { "Start", "Save", "Cancel" };

	IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 39);
	GadToolsBase = OpenLibrary((STRPTR)"gadtools.library", 39);
	GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 39);
	IconBase = OpenLibrary((STRPTR)"icon.library", 39);
	if (!IntuitionBase || !GadToolsBase || !GfxBase || !IconBase)
		goto out;

	progdir = GetProgramDir();
	if (progdir)
		olddir = CurrentDir(progdir);

	if (argc > 1 && strnieq(argv[1], "MAKEICON", 9))
	{
		make_icon();
		goto out;
	}

	load_cfg();
	gametext = load_file("base/openjk_sp.cfg", &gamelen);
	read_settings();

	if (!(scr = LockPubScreen(NULL)) || !(vi = GetVisualInfo(scr, TAG_END)))
		goto out;

	InitRastPort(&rp);
	{
		struct TextFont *tf = OpenFont(scr->Font);
		if (tf)
			SetFont(&rp, tf);
		fonth = scr->Font->ta_YSize;
		for (i = 0; i < NSETTINGS; i++)
		{
			int w = TextLength(&rp, (STRPTR)settings[i].label, strlen(settings[i].label));
			if (w > labelw)
				labelw = w;
		}
		if (TextLength(&rp, (STRPTR)"Profile", 7) > labelw)
			labelw = TextLength(&rp, (STRPTR)"Profile", 7);
		gadw = 0;
		for (i = 0; i < NSETTINGS; i++)
		{
			int j;
			for (j = 0; settings[i].kind == CYCLE_KIND && settings[i].labels[j]; j++)
			{
				int w = TextLength(&rp, settings[i].labels[j], strlen((char *)settings[i].labels[j]));
				if (w > gadw)
					gadw = w;
			}
		}
		gadw += 40;     /* the cycle glyph */
		if (gadw < 160)
			gadw = 160;
		if (tf)
			CloseFont(tf);
	}

	row = fonth + 6;
	x0 = scr->WBorLeft + 12 + labelw + 8;
	winw = x0 + gadw + 12 + scr->WBorRight;
	y = scr->WBorTop + fonth + 1 + 8;

	g = CreateContext(&glist);
	memset(&ng, 0, sizeof(ng));
	ng.ng_VisualInfo = vi;
	ng.ng_TextAttr = scr->Font;
	ng.ng_Flags = PLACETEXT_LEFT;

	ng.ng_LeftEdge = x0;
	ng.ng_TopEdge = y;
	ng.ng_Width = gadw;
	ng.ng_Height = row;
	ng.ng_GadgetText = (STRPTR)"Profile";
	ng.ng_GadgetID = G_PROFILE;
	g = profgad = CreateGadget(CYCLE_KIND, g, &ng, GTCY_Labels, (ULONG)profilelabels, GTCY_Active, profile, TAG_END);
	y += row + 10;

	for (i = 0; i < NSETTINGS; i++)
	{
		if (i == S_LANG)
			y += 8;     /* a gap between the graphics and the language */
		ng.ng_TopEdge = y;
		ng.ng_GadgetText = (STRPTR)settings[i].label;
		ng.ng_GadgetID = i;
		if (settings[i].kind == CYCLE_KIND)
		{
			ng.ng_Width = gadw;
			ng.ng_Height = row;
			g = gadget[i] = CreateGadget(CYCLE_KIND, g, &ng, GTCY_Labels, (ULONG)settings[i].labels,
			                             GTCY_Active, value[i], TAG_END);
		}
		else
		{
			ng.ng_Width = row * CHECKBOX_WIDTH / CHECKBOX_HEIGHT;
			ng.ng_Height = row;
			g = gadget[i] = CreateGadget(CHECKBOX_KIND, g, &ng, GTCB_Checked, value[i], GTCB_Scaled, TRUE, TAG_END);
		}
		y += row + 2;
	}
	y += 10;

	bw = (winw - scr->WBorLeft - scr->WBorRight - 24 - 2 * 8) / 3;
	ng.ng_Flags = PLACETEXT_IN;
	ng.ng_Width = bw;
	ng.ng_Height = row + 2;
	ng.ng_TopEdge = y;
	for (i = 0; i < 3; i++)
	{
		ng.ng_LeftEdge = scr->WBorLeft + 12 + i * (bw + 8);
		ng.ng_GadgetText = (STRPTR)buttons[i];
		ng.ng_GadgetID = G_START + i;
		g = CreateGadget(BUTTON_KIND, g, &ng, TAG_END);
	}
	y += row + 2 + 8;

	if (!g)
		goto out;

	win = OpenWindowTags(NULL,
	                     WA_Title, (ULONG)"Jedi Academy",
	                     WA_PubScreen, (ULONG)scr,
	                     WA_Left, (scr->Width - winw) / 2,
	                     WA_Top, (scr->Height - (y + scr->WBorBottom)) / 3,
	                     WA_Width, winw,
	                     WA_Height, y + scr->WBorBottom,
	                     WA_Gadgets, (ULONG)glist,
	                     WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_REFRESHWINDOW | CYCLEIDCMP | CHECKBOXIDCMP | BUTTONIDCMP,
	                     WA_DragBar, TRUE,
	                     WA_DepthGadget, TRUE,
	                     WA_CloseGadget, TRUE,
	                     WA_Activate, TRUE,
	                     WA_SimpleRefresh, TRUE,
	                     TAG_END);
	UnlockPubScreen(NULL, scr);
	scr = NULL;
	if (!win)
		goto out;
	GT_RefreshWindow(win, NULL);

	while (!done)
	{
		struct IntuiMessage *msg;

		WaitPort(win->UserPort);
		while ((msg = GT_GetIMsg(win->UserPort)) != NULL)
		{
			ULONG cls = msg->Class;
			UWORD code = msg->Code;
			struct Gadget *gad = (struct Gadget *)msg->IAddress;
			GT_ReplyIMsg(msg);

			switch (cls)
			{
			case IDCMP_CLOSEWINDOW:
				done = 1;
				break;
			case IDCMP_REFRESHWINDOW:
				GT_BeginRefresh(win);
				GT_EndRefresh(win, TRUE);
				break;
			case IDCMP_GADGETUP:
				if (gad->GadgetID == G_PROFILE)
				{
					/* the profile's values into the graphics gadgets */
					profile = code;
					apply_profile(profile);
					for (i = 0; i < NSETTINGS; i++)
					{
						if (settings[i].profile[profile] < 0)
							continue;
						if (settings[i].kind == CYCLE_KIND)
							GT_SetGadgetAttrs(gadget[i], win, NULL, GTCY_Active, value[i], TAG_END);
						else
							GT_SetGadgetAttrs(gadget[i], win, NULL, GTCB_Checked, value[i], TAG_END);
					}
				}
				else if (gad->GadgetID < NSETTINGS)
				{
					i = gad->GadgetID;
					if (settings[i].kind == CYCLE_KIND)
						value[i] = code;
					else
					{
						ULONG on = 0;
						GT_GetGadgetAttrs(gad, win, NULL, GTCB_Checked, (ULONG)&on, TAG_END);
						value[i] = on != 0;
					}
				}
				else if (gad->GadgetID == G_START)
				{
					if (save_cfg())
					{
						run_game();
						done = 1;
					}
					else
						DisplayBeep(win->WScreen);
				}
				else if (gad->GadgetID == G_SAVE)
				{
					if (!save_cfg())
						DisplayBeep(win->WScreen);
				}
				else if (gad->GadgetID == G_CANCEL)
					done = 1;
				break;
			}
		}
	}

out:
	if (win)
		CloseWindow(win);
	if (glist)
		FreeGadgets(glist);
	if (vi)
		FreeVisualInfo(vi);
	if (scr)
		UnlockPubScreen(NULL, scr);
	if (cfgtext)
		FreeVec(cfgtext);
	if (gametext)
		FreeVec(gametext);
	if (progdir)
		CurrentDir(olddir);
	if (IconBase) CloseLibrary(IconBase);
	if (GfxBase) CloseLibrary((struct Library *)GfxBase);
	if (GadToolsBase) CloseLibrary(GadToolsBase);
	if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
	(void)version;
	return 0;
}
