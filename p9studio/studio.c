/*
 * p9studio: look at a layout file as a live window, drag its widgets
 * about (the file is rewritten), and turn it into a C program.
 *
 *	studio file.layout		interactive
 *	studio -g file.layout		write file.c (+ file_handlers.c stubs)
 *	studio -s out.bit [-S widget] file.layout	render once to an image file
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "ui.h"

enum
{
	Strip = 22,
	Grid = 4
};

static char *path;	/* the layout file */
static char *dir;
static char *base;	/* file name without directory or .layout */
static UI *ui;
static int editing = 1;
static char *selname;
static char status[512];
static char err[512];
static char *ltext, *ttext;
static Image *guide, *selcol, *stripbg, *errbg, *white;
static Mousectl *mc;
static Keyboardctl *kc;

static char*
themepath(UI *u)
{
	if(u == nil || u->themefile == nil)
		return nil;
	return smprint("%s/%s", dir, u->themefile);
}

static UI*
load(void)
{
	UI *u;
	char *t, *tp;

	t = uireadfile(path);
	if(t == nil)
		return nil;
	u = uiparse(t, dir);
	free(t);
	if(u == nil)
		return nil;
	tp = themepath(u);
	if(tp != nil){
		t = uireadfile(tp);
		if(t == nil){
			werrstr("theme %s: %r", tp);
			free(tp);
			uifree(u);
			return nil;
		}
		free(tp);
		if(uitheme(u, t) < 0){
			free(t);
			uifree(u);
			return nil;
		}
		free(t);
	}
	return u;
}

/*
 * what the files held when last looked at. contents, not mtimes:
 * two saves in the same second must both be seen.
 */
static void
stampall(void)
{
	char *tp;

	free(ltext);
	free(ttext);
	ltext = uireadfile(path);
	tp = themepath(ui);
	ttext = tp ? uireadfile(tp) : nil;
	free(tp);
}

static int
differs(char *a, char *b)
{
	if(a == nil || b == nil)
		return a != b;
	return strcmp(a, b) != 0;
}

static int
changed(void)
{
	char *l, *t, *tp;
	int c;

	l = uireadfile(path);
	tp = themepath(ui);
	t = tp ? uireadfile(tp) : nil;
	free(tp);
	c = differs(l, ltext) || differs(t, ttext);
	free(l);
	free(t);
	return c;
}

static void
reload(void)
{
	UI *nu;

	nu = load();
	stampall();
	if(nu == nil){
		snprint(err, sizeof err, "%r");
		return;
	}
	err[0] = 0;
	if(display != nil)
		uiattach(nu, display);
	uifree(ui);
	ui = nu;
	stampall();
}

static Widget*
selected(void)
{
	if(selname == nil || ui == nil)
		return nil;
	return uiget(ui, selname);
}

static void
pick(Widget *w)
{
	free(selname);
	selname = w ? strdup(w->name) : nil;
}

static Rectangle
handle(Widget *w)
{
	return Rect(w->r.max.x-5, w->r.max.y-5, w->r.max.x+4, w->r.max.y+4);
}

/* draw the layout into r of dst; with chrome, add guides and the status strip */
static void
paint(Image *dst, Rectangle r, int chrome)
{
	Rectangle ur, sr;
	Widget *w;
	char buf[512];
	int i;

	ur = r;
	if(chrome)
		ur.max.y -= Strip;
	uilayout(ui, ur);
	uidraw(ui, dst);
	if(!chrome)
		return;
	if(editing){
		for(i=0; i<ui->nw; i++)
			if(Dx(ui->w[i].r) > 0 && Dy(ui->w[i].r) > 0)
				border(dst, ui->w[i].r, 1, guide, ZP);
		w = selected();
		if(w != nil){
			border(dst, insetrect(w->r, -1), 2, selcol, ZP);
			draw(dst, handle(w), selcol, nil, ZP);
		}
	}
	sr = Rect(r.min.x, ur.max.y, r.max.x, r.max.y);
	draw(dst, sr, err[0] ? errbg : stripbg, nil, ZP);
	w = selected();
	if(err[0])
		snprint(buf, sizeof buf, "%s", err);
	else if(status[0])
		snprint(buf, sizeof buf, "%s", status);
	else if(!editing)
		snprint(buf, sizeof buf, "try  |  button 3: menu");
	else if(w != nil)
		snprint(buf, sizeof buf, "edit  |  %s %s  %d %d %d %d  |  drag: move   corner: size   arrows: nudge",
			uikinds[w->kind], w->name, w->x, w->y, w->w, w->h);
	else
		snprint(buf, sizeof buf, "edit  |  click a widget  |  button 3: menu");
	string(dst, Pt(sr.min.x+8, sr.min.y + (Strip - ui->font->height)/2), white, ZP, ui->font, buf);
}

static void
redraw(void)
{
	paint(screen, screen->r, 1);
	flushimage(display, 1);
}

/*
 * write one widget's line back to the layout file
 */
static void
writeback(Widget *w)
{
	char *t, *p, *e, *nl;
	Fmt f;
	int line, fd;

	t = uireadfile(path);
	if(t == nil){
		snprint(err, sizeof err, "%r");
		return;
	}
	fmtstrinit(&f);
	line = 0;
	for(p=t; *p; p=e){
		line++;
		e = strchr(p, '\n');
		if(e == nil)
			e = p + strlen(p);
		if(line == w->line){
			nl = uifmtline(w, 0);
			fmtprint(&f, "%s", nl);
			free(nl);
		}else
			fmtprint(&f, "%.*s", (int)(e-p), p);
		if(*e == '\n'){
			fmtprint(&f, "\n");
			e++;
		}
	}
	free(t);
	t = fmtstrflush(&f);
	fd = create(path, OWRITE, 0644);
	if(fd < 0 || write(fd, t, strlen(t)) != strlen(t))
		snprint(err, sizeof err, "write %s: %r", path);
	if(fd >= 0)
		close(fd);
	free(t);
}

static int
snap(int v)
{
	return ((v + Grid/2 + 4096*Grid) / Grid) * Grid - 4096*Grid;
}

/* stay on the same side of the edge convention as the value started on */
static int
keeppos(int orig, int v)
{
	if(orig >= 0)
		return v < 0 ? 0 : v;
	return v > -1 ? -1 : v;
}

static int
keepsize(int orig, int v)
{
	if(orig > 0)
		return v < Grid ? Grid : v;
	return v > 0 ? 0 : v;
}

static void
editmouse(Mouse m)
{
	static int ob, mode, moved;
	static Point p0;
	static int ox, oy, ow, oh;
	Widget *w, *s;
	Point d;
	int x, y;

	if((m.buttons & 1) && !(ob & 1)){
		status[0] = 0;
		s = selected();
		if(s != nil && ptinrect(m.xy, handle(s))){
			w = s;
			mode = 2;
		}else{
			w = uihit(ui, m.xy, 1);
			mode = w != nil;
		}
		pick(w);
		if(w != nil){
			p0 = m.xy;
			ox = w->x;
			oy = w->y;
			ow = w->w;
			oh = w->h;
		}
		moved = 0;
		redraw();
	}else if((m.buttons & 1) && mode && (w = selected()) != nil){
		d = subpt(m.xy, p0);
		if(mode == 1){
			x = keeppos(ox, snap(ox + d.x));
			y = keeppos(oy, snap(oy + d.y));
			if(x != w->x || y != w->y){
				w->x = x;
				w->y = y;
				moved = 1;
				redraw();
			}
		}else{
			x = keepsize(ow, snap(ow + d.x));
			y = keepsize(oh, snap(oh + d.y));
			if(x != w->w || y != w->h){
				w->w = x;
				w->h = y;
				moved = 1;
				redraw();
			}
		}
	}else if(!(m.buttons & 1) && (ob & 1)){
		if(mode && moved && (w = selected()) != nil)
			writeback(w);
		mode = 0;
	}
	ob = m.buttons;
}

static void
editkey(Rune r)
{
	Widget *w;

	w = selected();
	if(w == nil)
		return;
	switch(r){
	case Kleft:	w->x = keeppos(w->x, w->x-1); break;
	case Kright:	w->x = keeppos(w->x, w->x+1); break;
	case Kup:	w->y = keeppos(w->y, w->y-1); break;
	case Kdown:	w->y = keeppos(w->y, w->y+1); break;
	case Kesc:	pick(nil); redraw(); return;
	default:	return;
	}
	writeback(w);
	redraw();
}

/*
 * C generation
 */

static void
cstring(Fmt *f, char *s)
{
	Rune r;

	fmtprint(f, "\t\"");
	for(; *s; s++)
		switch(*s){
		case '\n':
			fmtprint(f, "\\n\"\n");
			if(s[1])
				fmtprint(f, "\t\"");
			break;
		case '\t':
			fmtprint(f, "\\t");
			break;
		case '"':
		case '\\':
			fmtprint(f, "\\%c", *s);
			break;
		default:
			s += chartorune(&r, s) - 1;
			fmtprint(f, "%C", r);
		}
	if(s[-1] != '\n')
		fmtprint(f, "\"\n");
}

static int
wantshandler(Widget *w)
{
	return w->kind == Wbutton || w->kind == Wfield || w->kind == Wlist || w->kind == Wcheck;
}

static int
writefile(char *p, char *s)
{
	int fd;

	fd = create(p, OWRITE, 0644);
	if(fd < 0)
		return -1;
	if(write(fd, s, strlen(s)) != strlen(s)){
		close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

static int
gen(void)
{
	Fmt f;
	Widget *w;
	char *s, *t, *tp, *cpath, *hpath, *old, *sym;
	int i, nnew, fresh;

	/* name.c: the layout, the theme and the wiring. regenerated every time. */
	fmtstrinit(&f);
	fmtprint(&f, "/* generated by p9studio from %s.layout -- edit that and regenerate */\n", base);
	fmtprint(&f, "#include <u.h>\n#include <libc.h>\n#include <draw.h>\n#include <thread.h>\n");
	fmtprint(&f, "#include <mouse.h>\n#include <keyboard.h>\n#include \"ui.h\"\n\n");

	fmtprint(&f, "static char layout[] =\n");
	t = smprint("window %q %d %d\n", ui->title, ui->ww, ui->wh);
	cstring(&f, t);
	free(t);
	for(i=0; i<ui->nw; i++){
		s = uifmtline(&ui->w[i], 1);
		t = smprint("%s\n", s);
		cstring(&f, t);
		free(s);
		free(t);
	}
	fmtprint(&f, ";\n\n");

	fmtprint(&f, "static char theme[] =\n");
	tp = themepath(ui);
	t = tp ? uireadfile(tp) : nil;
	free(tp);
	if(t != nil && *t){
		cstring(&f, t);
	}else
		fmtprint(&f, "\t\"\"\n");
	free(t);
	fmtprint(&f, ";\n\n");

	fmtprint(&f, "void appinit(UI*);\n");
	for(i=0; i<ui->nw; i++)
		if(wantshandler(&ui->w[i]))
			fmtprint(&f, "void on_%s(UI*, Widget*);\n", ui->w[i].name);
	fmtprint(&f, "\nstatic Handler handlers[] = {\n");
	for(i=0; i<ui->nw; i++)
		if(wantshandler(&ui->w[i]))
			fmtprint(&f, "\t{\"%s\", on_%s},\n", ui->w[i].name, ui->w[i].name);
	fmtprint(&f, "\t{nil, nil}\n};\n\n");
	fmtprint(&f, "void\nthreadmain(int argc, char **argv)\n{\n\tUI *ui;\n\n\tUSED(argc);\n\tUSED(argv);\n");
	fmtprint(&f, "\tui = uinew(layout, theme);\n\tif(ui == nil)\n\t\tsysfatal(\"%s: %%r\");\n", base);
	fmtprint(&f, "\tuirun(ui, handlers, appinit);\n}\n");
	s = fmtstrflush(&f);
	cpath = smprint("%s/%s.c", dir, base);
	if(writefile(cpath, s) < 0){
		werrstr("write %s: %r", cpath);
		return -1;
	}
	free(s);

	/* name_handlers.c: yours. only missing stubs are ever appended. */
	hpath = smprint("%s/%s_handlers.c", dir, base);
	old = uireadfile(hpath);
	fresh = old == nil;
	fmtstrinit(&f);
	if(fresh){
		fmtprint(&f, "/* handlers for %s.layout -- yours to edit; p9studio only appends missing stubs */\n", base);
		fmtprint(&f, "#include <u.h>\n#include <libc.h>\n#include <draw.h>\n#include <thread.h>\n");
		fmtprint(&f, "#include <mouse.h>\n#include <keyboard.h>\n#include \"ui.h\"\n");
		old = strdup("");
	}else
		fmtprint(&f, "%s", old);
	nnew = 0;
	if(strstr(old, "appinit(") == nil){
		fmtprint(&f, "\n/* called once, after the window is up and before the first draw */\nvoid\nappinit(UI *ui)\n{\n\tUSED(ui);\n}\n");
		nnew++;
	}
	for(i=0; i<ui->nw; i++){
		w = &ui->w[i];
		if(!wantshandler(w))
			continue;
		sym = smprint("on_%s(", w->name);
		if(strstr(old, sym) == nil){
			fmtprint(&f, "\nvoid\non_%s(UI *ui, Widget *w)\n{\n\tUSED(ui);\n\tUSED(w);\n\tfprint(2, \"%s: %s\\n\"%s);\n}\n",
				w->name, w->name,
				w->kind == Wcheck ? "%d" : w->kind == Wlist ? "row %d" : w->kind == Wfield ? "%s" : "pressed",
				w->kind == Wcheck ? ", w->on" : w->kind == Wlist ? ", w->sel" : w->kind == Wfield ? ", w->text" : "");
			nnew++;
		}
		free(sym);
	}
	free(old);
	s = fmtstrflush(&f);
	if(nnew > 0 && writefile(hpath, s) < 0){
		werrstr("write %s: %r", hpath);
		return -1;
	}
	free(s);
	snprint(status, sizeof status, "wrote %s.c%s", base,
		nnew == 0 ? "" : fresh ? " and new handlers file" : " and appended handler stubs");
	free(cpath);
	free(hpath);
	return 0;
}

/*
 * pictures
 */
static int
snapshot(char *file, int chrome)
{
	Image *im;
	Rectangle r;
	int fd, rv;

	r = Rect(0, 0, ui->ww, ui->wh + (chrome ? Strip : 0));
	im = allocimage(display, r, RGB24, 0, DWhite);
	if(im == nil)
		return -1;
	paint(im, r, chrome);
	fd = create(file, OWRITE, 0644);
	if(fd < 0){
		freeimage(im);
		return -1;
	}
	rv = writeimage(fd, im, 0);
	close(fd);
	freeimage(im);
	return rv;
}

static void
timerproc(void *v)
{
	Channel *c;

	c = v;
	for(;;){
		sleep(300);
		sendul(c, 0);
	}
}

static void
usage(void)
{
	fprint(2, "usage: studio [-g] [-s out.bit [-S widget]] file.layout\n");
	threadexitsall("usage");
}

void
threadmain(int argc, char **argv)
{
	int gflag, rz;
	char *shot, *p, *bit;
	Mouse m;
	Rune r;
	ulong tick;
	Channel *tc;
	Alt a[5];
	char *items[5];
	Menu menu;

	gflag = 0;
	shot = nil;
	ARGBEGIN{
	case 'g':
		gflag = 1;
		break;
	case 's':
		shot = EARGF(usage());
		break;
	case 'S':
		selname = strdup(EARGF(usage()));
		break;
	default:
		usage();
	}ARGEND
	if(argc != 1)
		usage();

	path = argv[0];
	dir = strdup(path);
	p = strrchr(dir, '/');
	if(p != nil){
		*p = 0;
		base = strdup(p+1);
	}else{
		base = strdup(dir);
		free(dir);
		dir = strdup(".");
	}
	p = strrchr(base, '.');
	if(p != nil && p != base)
		*p = 0;

	ui = load();
	if(ui == nil)
		sysfatal("%s: %r", path);
	stampall();

	if(gflag){
		if(gen() < 0)
			sysfatal("%r");
		print("%s\n", status);
		threadexitsall(nil);
	}

	winsize = smprint("%dx%d", ui->ww, ui->wh + Strip);
	if(initdraw(nil, nil, smprint("p9studio: %s", base)) < 0)
		sysfatal("initdraw: %r");
	uiattach(ui, display);
	guide = allocimage(display, Rect(0,0,1,1), RGBA32, 1, setalpha(0x4C8DF6FF, 0x60));
	selcol = allocimage(display, Rect(0,0,1,1), RGB24, 1, 0xFF5A4FFF);
	stripbg = allocimage(display, Rect(0,0,1,1), RGB24, 1, 0x15161AFF);
	errbg = allocimage(display, Rect(0,0,1,1), RGB24, 1, 0x9C2B2BFF);
	white = allocimage(display, Rect(0,0,1,1), RGB24, 1, 0xE6E6E6FF);

	if(shot != nil){
		if(selname != nil && selected() == nil)
			sysfatal("no widget named %s", selname);
		editing = selname != nil;
		if(snapshot(shot, editing) < 0)
			sysfatal("snapshot %s: %r", shot);
		threadexitsall(nil);
	}

	mc = initmouse(nil, screen);
	kc = initkeyboard(nil);
	if(mc == nil || kc == nil)
		sysfatal("mouse/keyboard: %r");
	tc = chancreate(sizeof(ulong), 0);
	proccreate(timerproc, tc, 64*1024);

	a[0].c = mc->c;		a[0].v = &m;	a[0].op = CHANRCV;
	a[1].c = mc->resizec;	a[1].v = &rz;	a[1].op = CHANRCV;
	a[2].c = kc->c;		a[2].v = &r;	a[2].op = CHANRCV;
	a[3].c = tc;		a[3].v = &tick;	a[3].op = CHANRCV;
	a[4].c = nil;		a[4].v = nil;	a[4].op = CHANEND;

	redraw();
	for(;;)
		switch(alt(a)){
		case 0:
			if(m.buttons & 4){
				items[0] = editing ? "Try it" : "Edit";
				items[1] = "Generate C";
				items[2] = "Save picture";
				items[3] = "Quit";
				items[4] = nil;
				menu.item = items;
				menu.gen = nil;
				menu.lasthit = 0;
				switch(menuhit(3, mc, &menu, nil)){
				case 0:
					editing = !editing;
					status[0] = 0;
					ui->focus = ui->hot = ui->down = nil;
					break;
				case 1:
					if(gen() < 0)
						snprint(status, sizeof status, "generate: %r");
					break;
				case 2:
					bit = smprint("%s/%s.bit", dir, base);
					if(snapshot(bit, 0) < 0)
						snprint(status, sizeof status, "picture: %r");
					else
						snprint(status, sizeof status, "wrote %s.bit  (topng <%s.bit >%s.png)", base, base, base);
					free(bit);
					break;
				case 3:
					threadexitsall(nil);
				}
				redraw();
			}else if(editing)
				editmouse(m);
			else if(uimouse(ui, m))
				redraw();
			break;
		case 1:
			if(getwindow(display, Refnone) < 0)
				sysfatal("getwindow: %r");
			redraw();
			break;
		case 2:
			if(r == Kdel)
				threadexitsall(nil);
			if(editing)
				editkey(r);
			else if(uikey(ui, r))
				redraw();
			break;
		case 3:
			if(changed()){
				reload();
				redraw();
			}
			break;
		}
}
