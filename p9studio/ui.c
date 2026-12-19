#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "ui.h"

char *uikinds[Nkind] = {"label", "button", "field", "list", "check", "panel"};

static char *colnames[Ncol] = {
	"bg", "text", "dim", "panel", "border", "field",
	"accent", "accenttext", "select", "hover"
};

/* dark by default; a theme file overrides any of these */
static u32int defcol[Ncol] = {
	0x1E1F22FF, 0xE6E6E6FF, 0x8A8D93FF, 0x2B2D31FF, 0x45484FFF, 0x26282CFF,
	0x4C8DF6FF, 0xFFFFFFFF, 0x34507AFF, 0x34373DFF
};

/*
 * files and small things
 */

char*
uireadfile(char *path)
{
	int fd;
	long n, m, sz;
	char *s;

	fd = open(path, OREAD);
	if(fd < 0)
		return nil;
	sz = 8192;
	s = malloc(sz+1);
	n = 0;
	while((m = read(fd, s+n, sz-n)) > 0){
		n += m;
		if(n == sz){
			sz *= 2;
			s = realloc(s, sz+1);
		}
	}
	close(fd);
	s[n] = 0;
	return s;
}

char*
uiattr(Widget *w, char *key)
{
	int i;

	for(i=0; i<w->na; i++)
		if(strcmp(w->ak[i], key) == 0)
			return w->av[i];
	return nil;
}

static int
hasword(char *list, char *word)
{
	char *p;
	int n;

	if(list == nil)
		return 0;
	n = strlen(word);
	for(p=list; (p = strstr(p, word)) != nil; p += n)
		if((p == list || p[-1] == ',') && (p[n] == 0 || p[n] == ','))
			return 1;
	return 0;
}

Widget*
uiget(UI *ui, char *name)
{
	int i;

	for(i=0; i<ui->nw; i++)
		if(strcmp(ui->w[i].name, name) == 0)
			return &ui->w[i];
	return nil;
}

void
uisettext(Widget *w, char *s)
{
	free(w->text);
	w->text = strdup(s);
}

void
uiclear(Widget *w)
{
	int i;

	for(i=0; i<w->nitems; i++)
		free(w->items[i]);
	free(w->items);
	w->items = nil;
	w->nitems = 0;
	w->sel = -1;
	w->top = 0;
}

void
uiadditem(Widget *w, char *s)
{
	w->items = realloc(w->items, (w->nitems+1)*sizeof(char*));
	w->items[w->nitems++] = strdup(s);
}

static void
splititems(Widget *w, char *s, int sep)
{
	char *p, *e, *t;

	t = strdup(s);
	for(p=t; p != nil && *p; p=e){
		e = strchr(p, sep);
		if(e != nil)
			*e++ = 0;
		if(sep == '\n' && *p == 0)
			continue;
		uiadditem(w, p);
	}
	free(t);
}

/*
 * layout text -> UI
 */

static int
isident(char *s)
{
	if(*s == 0 || (*s >= '0' && *s <= '9'))
		return 0;
	for(; *s; s++)
		if(!(*s == '_' || (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9')))
			return 0;
	return 1;
}

static int
num(char *s, int *v)
{
	char *e;

	*v = strtol(s, &e, 10);
	return *s != 0 && *e == 0;
}

static void
addattr(Widget *w, char *k, char *v)
{
	w->ak = realloc(w->ak, (w->na+1)*sizeof(char*));
	w->av = realloc(w->av, (w->na+1)*sizeof(char*));
	w->ak[w->na] = strdup(k);
	w->av[w->na] = strdup(v);
	w->na++;
}

UI*
uiparse(char *layout, char *dir)
{
	UI *ui;
	Widget *w;
	char *s, *p, *next, *f[48], *v, *path, *t;
	int i, k, n, line;

	quotefmtinstall();
	ui = mallocz(sizeof *ui, 1);
	ui->title = strdup("p9studio");
	ui->ww = 480;
	ui->wh = 320;
	ui->radius = 3;
	ui->dir = strdup(dir ? dir : ".");
	memmove(ui->col, defcol, sizeof defcol);

	s = strdup(layout);
	line = 0;
	for(p=s; p != nil && *p; p=next){
		line++;
		next = strchr(p, '\n');
		if(next != nil)
			*next++ = 0;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == 0 || *p == '#')
			continue;
		n = tokenize(p, f, nelem(f));
		if(n == 0)
			continue;

		if(strcmp(f[0], "window") == 0){
			if(n < 4 || !num(f[2], &ui->ww) || !num(f[3], &ui->wh) || ui->ww < 16 || ui->wh < 16){
				werrstr("line %d: want: window title width height", line);
				goto Bad;
			}
			free(ui->title);
			ui->title = strdup(f[1]);
			for(i=4; i<n; i++)
				if(strncmp(f[i], "theme=", 6) == 0){
					free(ui->themefile);
					ui->themefile = strdup(f[i]+6);
				}
			continue;
		}

		for(k=0; k<Nkind; k++)
			if(strcmp(f[0], uikinds[k]) == 0)
				break;
		if(k == Nkind){
			werrstr("line %d: unknown widget kind '%s'", line, f[0]);
			goto Bad;
		}
		if(n < 6){
			werrstr("line %d: want: %s name x y w h [key=value ...]", line, f[0]);
			goto Bad;
		}
		if(!isident(f[1])){
			werrstr("line %d: name '%s' must be a C identifier", line, f[1]);
			goto Bad;
		}
		if(uiget(ui, f[1]) != nil){
			werrstr("line %d: name '%s' used twice", line, f[1]);
			goto Bad;
		}
		ui->w = realloc(ui->w, (ui->nw+1)*sizeof(Widget));
		w = &ui->w[ui->nw++];
		memset(w, 0, sizeof *w);
		w->kind = k;
		w->name = strdup(f[1]);
		w->line = line;
		w->sel = -1;
		if(!num(f[2], &w->x) || !num(f[3], &w->y) || !num(f[4], &w->w) || !num(f[5], &w->h)){
			werrstr("line %d: x y w h must be numbers", line);
			goto Bad;
		}
		for(i=6; i<n; i++){
			v = strchr(f[i], '=');
			if(v == nil || v == f[i]){
				werrstr("line %d: '%s' is not key=value", line, f[i]);
				goto Bad;
			}
			*v++ = 0;
			addattr(w, f[i], v);
		}

		v = uiattr(w, "text");
		if(v == nil && (k == Wbutton || k == Wcheck))
			v = w->name;
		w->text = strdup(v ? v : "");
		v = uiattr(w, "on");
		w->on = v != nil && atoi(v) != 0;
		v = uiattr(w, "items");
		if(v != nil){
			if(v[0] == '@'){
				path = smprint("%s/%s", ui->dir, v+1);
				t = uireadfile(path);
				if(t == nil){
					werrstr("line %d: items file %s: %r", line, path);
					free(path);
					goto Bad;
				}
				free(path);
				splititems(w, t, '\n');
				free(t);
			}else
				splititems(w, v, '|');
		}
	}
	free(s);
	return ui;

Bad:
	free(s);
	uifree(ui);
	return nil;
}

int
uitheme(UI *ui, char *theme)
{
	char *s, *p, *next, *f[4], *e;
	int i, n, line;
	ulong c;

	s = strdup(theme);
	line = 0;
	for(p=s; p != nil && *p; p=next){
		line++;
		next = strchr(p, '\n');
		if(next != nil)
			*next++ = 0;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == 0 || *p == '#')
			continue;
		n = tokenize(p, f, nelem(f));
		if(n != 2){
			werrstr("theme line %d: want: key value", line);
			goto Bad;
		}
		if(strcmp(f[0], "font") == 0){
			free(ui->fontname);
			ui->fontname = strdup(f[1]);
			continue;
		}
		if(strcmp(f[0], "bold") == 0){
			free(ui->boldname);
			ui->boldname = strdup(f[1]);
			continue;
		}
		if(strcmp(f[0], "radius") == 0){
			ui->radius = atoi(f[1]);
			continue;
		}
		for(i=0; i<Ncol; i++)
			if(strcmp(f[0], colnames[i]) == 0)
				break;
		if(i == Ncol){
			werrstr("theme line %d: unknown key '%s'", line, f[0]);
			goto Bad;
		}
		p = f[1];
		if(*p == '#')
			p++;
		c = strtoul(p, &e, 16);
		if(strlen(p) != 6 || *e != 0){
			werrstr("theme line %d: colour '%s' is not #RRGGBB", line, f[1]);
			goto Bad;
		}
		ui->col[i] = (c<<8) | 0xFF;
	}
	free(s);
	return 0;

Bad:
	free(s);
	return -1;
}

UI*
uinew(char *layout, char *theme)
{
	UI *ui;

	ui = uiparse(layout, nil);
	if(ui == nil)
		return nil;
	if(theme != nil && uitheme(ui, theme) < 0){
		uifree(ui);
		return nil;
	}
	return ui;
}

static void
detach(UI *ui)
{
	int i;

	if(ui->d == nil)
		return;
	for(i=0; i<Ncol; i++){
		freeimage(ui->img[i]);
		ui->img[i] = nil;
	}
	if(ui->font != ui->d->defaultfont)
		freefont(ui->font);
	if(ui->bold != ui->d->defaultfont && ui->bold != ui->font)
		freefont(ui->bold);
	ui->font = ui->bold = nil;
	ui->d = nil;
}

void
uiattach(UI *ui, Display *d)
{
	int i;

	detach(ui);
	ui->d = d;
	for(i=0; i<Ncol; i++){
		ui->img[i] = allocimage(d, Rect(0,0,1,1), RGB24, 1, ui->col[i]);
		if(ui->img[i] == nil)
			sysfatal("allocimage: %r");
	}
	ui->font = nil;
	if(ui->fontname != nil)
		ui->font = openfont(d, ui->fontname);
	if(ui->font == nil)
		ui->font = d->defaultfont;
	ui->bold = nil;
	if(ui->boldname != nil)
		ui->bold = openfont(d, ui->boldname);
	if(ui->bold == nil)
		ui->bold = ui->font;
}

void
uifree(UI *ui)
{
	Widget *w;
	int i, j;

	if(ui == nil)
		return;
	detach(ui);
	for(i=0; i<ui->nw; i++){
		w = &ui->w[i];
		uiclear(w);
		for(j=0; j<w->na; j++){
			free(w->ak[j]);
			free(w->av[j]);
		}
		free(w->ak);
		free(w->av);
		free(w->name);
		free(w->text);
	}
	free(ui->w);
	free(ui->title);
	free(ui->themefile);
	free(ui->dir);
	free(ui->fontname);
	free(ui->boldname);
	free(ui);
}

char*
uifmtline(Widget *w, int inlineitems)
{
	Fmt f;
	int i, j;

	fmtstrinit(&f);
	fmtprint(&f, "%-6s %-9s %4d %4d %4d %4d", uikinds[w->kind], w->name, w->x, w->y, w->w, w->h);
	for(i=0; i<w->na; i++){
		if(inlineitems && strcmp(w->ak[i], "items") == 0 && w->av[i][0] == '@'){
			fmtprint(&f, " items='");
			for(j=0; j<w->nitems; j++)
				fmtprint(&f, "%s%s", j ? "|" : "", w->items[j]);	/* ' in items not supported */
			fmtprint(&f, "'");
		}else
			fmtprint(&f, " %s=%q", w->ak[i], w->av[i]);
	}
	return fmtstrflush(&f);
}

/*
 * geometry: negative x/y count from the right/bottom edge;
 * w/h <= 0 stretch to that distance from the right/bottom edge.
 */
void
uilayout(UI *ui, Rectangle r)
{
	Widget *w;
	int i, W, H, x0, y0, x1, y1;

	ui->r = r;
	W = Dx(r);
	H = Dy(r);
	for(i=0; i<ui->nw; i++){
		w = &ui->w[i];
		x0 = w->x >= 0 ? w->x : W + w->x;
		y0 = w->y >= 0 ? w->y : H + w->y;
		x1 = w->w > 0 ? x0 + w->w : W + w->w;
		y1 = w->h > 0 ? y0 + w->h : H + w->h;
		if(x1 < x0)
			x1 = x0;
		if(y1 < y0)
			y1 = y0;
		w->r = rectaddpt(Rect(x0, y0, x1, y1), r.min);
	}
}

/*
 * drawing
 */

static void
rrect(Image *dst, Rectangle r, int rad, Image *c)
{
	if(Dx(r) <= 0 || Dy(r) <= 0)
		return;
	if(rad > Dx(r)/2)
		rad = Dx(r)/2;
	if(rad > Dy(r)/2)
		rad = Dy(r)/2;
	if(rad <= 0){
		draw(dst, r, c, nil, ZP);
		return;
	}
	draw(dst, Rect(r.min.x+rad, r.min.y, r.max.x-rad, r.max.y), c, nil, ZP);
	draw(dst, Rect(r.min.x, r.min.y+rad, r.max.x, r.max.y-rad), c, nil, ZP);
	fillellipse(dst, Pt(r.min.x+rad, r.min.y+rad), rad, rad, c, ZP);
	fillellipse(dst, Pt(r.max.x-rad-1, r.min.y+rad), rad, rad, c, ZP);
	fillellipse(dst, Pt(r.min.x+rad, r.max.y-rad-1), rad, rad, c, ZP);
	fillellipse(dst, Pt(r.max.x-rad-1, r.max.y-rad-1), rad, rad, c, ZP);
}

static void
box(UI *ui, Image *dst, Rectangle r, Image *edge, Image *fill)
{
	rrect(dst, r, ui->radius, edge);
	rrect(dst, insetrect(r, 1), ui->radius-1, fill);
}

/* align: 0 left, 1 centre, 2 right */
static void
text(Image *dst, Rectangle r, Font *f, Image *c, char *s, int n, int align)
{
	Rectangle oc, cr;
	Point p;
	int w;

	oc = dst->clipr;
	cr = r;
	if(!rectclip(&cr, oc))
		return;
	replclipr(dst, 0, cr);
	n = utfnlen(s, n);	/* callers count bytes; the draw library counts runes */
	w = stringnwidth(f, s, n);
	p.y = r.min.y + (Dy(r) - f->height)/2;
	p.x = r.min.x;
	if(align == 1)
		p.x = r.min.x + (Dx(r) - w)/2;
	else if(align == 2)
		p.x = r.max.x - w;
	stringn(dst, p, c, ZP, f, s, n);
	replclipr(dst, 0, oc);
}

static int
rowh(UI *ui)
{
	return ui->font->height + 6;
}

static int
listrows(UI *ui, Widget *w)
{
	int n;

	n = (Dy(w->r) - 2) / rowh(ui);
	return n < 1 ? 1 : n;
}

static void
clamptop(UI *ui, Widget *w)
{
	int rows;

	rows = listrows(ui, w);
	if(w->top > w->nitems - rows)
		w->top = w->nitems - rows;
	if(w->top < 0)
		w->top = 0;
}

static void
drawlist(UI *ui, Image *dst, Widget *w)
{
	Rectangle in, row, cell, oc, cr;
	int i, j, rows, rh, cw[16], nc, fixed, flex, x, th, ty, n;
	char *c, *p, *e;

	draw(dst, w->r, ui->img[Cborder], nil, ZP);
	in = insetrect(w->r, 1);
	draw(dst, in, ui->img[Cfield], nil, ZP);
	if(Dx(in) <= 0 || Dy(in) <= 0)
		return;

	nc = 0;
	fixed = 0;
	flex = -1;
	c = uiattr(w, "cols");
	for(p=c; p != nil && *p && nc < nelem(cw); p=e){
		cw[nc] = strtol(p, &e, 10);
		if(e == p)
			break;
		if(cw[nc] <= 0 && flex < 0)
			flex = nc;
		else
			fixed += cw[nc];
		nc++;
		if(*e == ',')
			e++;
	}
	if(nc == 0){
		cw[nc++] = 0;
		flex = 0;
	}
	if(flex >= 0){
		cw[flex] = Dx(in) - 12 - fixed;
		if(cw[flex] < 0)
			cw[flex] = 0;
	}

	oc = dst->clipr;
	cr = in;
	if(!rectclip(&cr, oc))
		return;
	replclipr(dst, 0, cr);
	rh = rowh(ui);
	rows = listrows(ui, w);
	clamptop(ui, w);
	for(i=w->top; i<w->nitems && i<=w->top+rows; i++){
		row = Rect(in.min.x, in.min.y + (i-w->top)*rh, in.max.x, in.min.y + (i-w->top+1)*rh);
		if(i == w->sel)
			draw(dst, row, ui->img[Csel], nil, ZP);
		x = row.min.x + 6;
		p = w->items[i];
		for(j=0; j<nc && p != nil; j++){
			e = strchr(p, '\t');
			n = e ? e-p : (int)strlen(p);
			if(j == nc-1)
				n = strlen(p);
			cell = Rect(x, row.min.y, x+cw[j]-8, row.max.y);
			if(j == nc-1 && cell.max.x < row.max.x-8)
				cell.max.x = row.max.x-8;
			text(dst, cell, ui->font, ui->img[Ctext], p, n, 0);
			x += cw[j];
			p = e ? e+1 : nil;
		}
	}
	replclipr(dst, 0, oc);

	if(w->nitems > rows){
		th = Dy(in) * rows / w->nitems;
		if(th < 12)
			th = 12;
		ty = in.min.y + (Dy(in)-th) * w->top / (w->nitems - rows);
		draw(dst, Rect(in.max.x-5, ty+1, in.max.x-1, ty+th-1), ui->img[Cborder], nil, ZP);
	}
}

static void
drawwidget(UI *ui, Image *dst, Widget *w)
{
	Rectangle r, b;
	Image *fill, *ink, *edge;
	Font *f;
	char *v;
	int al;
	Point c;

	r = w->r;
	if(Dx(r) <= 0 || Dy(r) <= 0)
		return;
	switch(w->kind){
	case Wpanel:
		draw(dst, r, ui->img[Cpanel], nil, ZP);
		v = uiattr(w, "border");
		if(hasword(v, "all") || hasword(v, "top"))
			draw(dst, Rect(r.min.x, r.min.y, r.max.x, r.min.y+1), ui->img[Cborder], nil, ZP);
		if(hasword(v, "all") || hasword(v, "bottom"))
			draw(dst, Rect(r.min.x, r.max.y-1, r.max.x, r.max.y), ui->img[Cborder], nil, ZP);
		if(hasword(v, "all") || hasword(v, "left"))
			draw(dst, Rect(r.min.x, r.min.y, r.min.x+1, r.max.y), ui->img[Cborder], nil, ZP);
		if(hasword(v, "all") || hasword(v, "right"))
			draw(dst, Rect(r.max.x-1, r.min.y, r.max.x, r.max.y), ui->img[Cborder], nil, ZP);
		break;

	case Wlabel:
		v = uiattr(w, "align");
		al = 0;
		if(v != nil && strcmp(v, "center") == 0)
			al = 1;
		if(v != nil && strcmp(v, "right") == 0)
			al = 2;
		v = uiattr(w, "font");
		f = v != nil && strcmp(v, "bold") == 0 ? ui->bold : ui->font;
		v = uiattr(w, "colour");
		ink = ui->img[Ctext];
		if(v != nil && strcmp(v, "dim") == 0)
			ink = ui->img[Cdim];
		if(v != nil && strcmp(v, "accent") == 0)
			ink = ui->img[Caccent];
		text(dst, r, f, ink, w->text, strlen(w->text), al);
		break;

	case Wbutton:
		v = uiattr(w, "style");
		fill = ui->img[Cfield];
		ink = ui->img[Ctext];
		edge = ui->img[Cborder];
		f = ui->font;
		if(v != nil && strcmp(v, "primary") == 0){
			fill = edge = ui->img[Caccent];
			ink = ui->img[Cacctext];
			f = ui->bold;
			if(ui->down == w && ui->hot == w){
				fill = ui->img[Csel];
				ink = ui->img[Ctext];
			}
		}else if(ui->down == w && ui->hot == w)
			fill = ui->img[Csel];
		else if(ui->hot == w && ui->down == nil)
			fill = ui->img[Chover];
		box(ui, dst, r, edge, fill);
		text(dst, insetrect(r, 3), f, ink, w->text, strlen(w->text), 1);
		break;

	case Wfield:
		box(ui, dst, r, ui->img[ui->focus == w ? Caccent : Cborder], ui->img[Cfield]);
		b = insetrect(r, 2);
		b.min.x += 5;
		b.max.x -= 5;
		if(w->text[0] == 0 && ui->focus != w){
			v = uiattr(w, "hint");
			if(v != nil)
				text(dst, b, ui->font, ui->img[Cdim], v, strlen(v), 0);
			break;
		}
		al = stringwidth(ui->font, w->text);
		if(al > Dx(b)-2){	/* keep the end (and the caret) in view */
			text(dst, Rect(b.min.x, b.min.y, b.max.x-2, b.max.y), ui->font, ui->img[Ctext], w->text, strlen(w->text), 2);
			al = Dx(b)-2;
		}else
			text(dst, b, ui->font, ui->img[Ctext], w->text, strlen(w->text), 0);
		if(ui->focus == w){
			c.x = b.min.x + al + 1;
			c.y = b.min.y + (Dy(b) - ui->font->height)/2;
			draw(dst, Rect(c.x, c.y, c.x+1, c.y+ui->font->height), ui->img[Ctext], nil, ZP);
		}
		break;

	case Wlist:
		drawlist(ui, dst, w);
		break;

	case Wcheck:
		b.min.x = r.min.x;
		b.min.y = r.min.y + (Dy(r)-14)/2;
		b.max = addpt(b.min, Pt(14, 14));
		if(w->on){
			rrect(dst, b, ui->radius, ui->img[Caccent]);
			c = b.min;
			line(dst, Pt(c.x+3, c.y+7), Pt(c.x+6, c.y+10), Enddisc, Enddisc, 0, ui->img[Cacctext], ZP);
			line(dst, Pt(c.x+3, c.y+8), Pt(c.x+6, c.y+11), Enddisc, Enddisc, 0, ui->img[Cacctext], ZP);
			line(dst, Pt(c.x+6, c.y+10), Pt(c.x+11, c.y+4), Enddisc, Enddisc, 0, ui->img[Cacctext], ZP);
			line(dst, Pt(c.x+6, c.y+11), Pt(c.x+11, c.y+5), Enddisc, Enddisc, 0, ui->img[Cacctext], ZP);
		}else
			box(ui, dst, b, ui->img[Cborder], ui->img[Cfield]);
		text(dst, Rect(b.max.x+6, r.min.y, r.max.x, r.max.y), ui->font, ui->img[Ctext], w->text, strlen(w->text), 0);
		break;
	}
}

void
uidraw(UI *ui, Image *dst)
{
	Rectangle oc, cr;
	int i;

	oc = dst->clipr;
	cr = ui->r;
	if(!rectclip(&cr, oc))
		return;
	replclipr(dst, 0, cr);
	draw(dst, ui->r, ui->img[Cbg], nil, ZP);
	for(i=0; i<ui->nw; i++)
		drawwidget(ui, dst, &ui->w[i]);
	replclipr(dst, 0, oc);
}

/*
 * input
 */

Widget*
uihit(UI *ui, Point p, int all)
{
	Widget *w;
	int i;

	for(i=ui->nw-1; i>=0; i--){
		w = &ui->w[i];
		if(!all && (w->kind == Wpanel || w->kind == Wlabel))
			continue;
		if(ptinrect(p, w->r))
			return w;
	}
	return nil;
}

static void
fire(UI *ui, Widget *w)
{
	if(w->fn != nil)
		w->fn(ui, w);
}

int
uimouse(UI *ui, Mouse m)
{
	Widget *w, *hot, *d;
	int ch, b, ob, row;

	ch = 0;
	b = m.buttons;
	ob = ui->obut;
	ui->obut = b;
	w = uihit(ui, m.xy, 0);

	if(b & (8|16)){
		if(w == nil || w->kind != Wlist)
			return 0;
		w->top += (b & 8) ? -3 : 3;
		clamptop(ui, w);
		return 1;
	}

	hot = w != nil && w->kind == Wbutton ? w : nil;
	if(hot != ui->hot){
		ui->hot = hot;
		ch = 1;
	}

	if((b & 1) && !(ob & 1)){
		d = w != nil && w->kind == Wfield ? w : nil;
		if(d != ui->focus){
			ui->focus = d;
			ch = 1;
		}
		ui->down = w;
		if(w != nil)
			switch(w->kind){
			case Wbutton:
				ch = 1;
				break;
			case Wcheck:
				w->on = !w->on;
				fire(ui, w);
				ch = 1;
				break;
			case Wlist:
				row = w->top + (m.xy.y - w->r.min.y - 1) / rowh(ui);
				if(row >= 0 && row < w->nitems){
					w->sel = row;
					fire(ui, w);
					ch = 1;
				}
				break;
			}
	}
	if(!(b & 1) && (ob & 1)){
		d = ui->down;
		ui->down = nil;
		if(d != nil && d->kind == Wbutton){
			ch = 1;
			if(w == d)
				fire(ui, d);
		}
	}
	return ch;
}

int
uikey(UI *ui, Rune r)
{
	Widget *w;
	char buf[UTFmax+1];
	int n;

	w = ui->focus;
	if(w == nil)
		return 0;
	n = strlen(w->text);
	switch(r){
	case '\n':
		fire(ui, w);
		return 1;
	case Kesc:
		ui->focus = nil;
		return 1;
	case Kbs:
		while(n > 0 && (w->text[n-1] & 0xC0) == 0x80)
			n--;
		if(n > 0)
			n--;
		w->text[n] = 0;
		return 1;
	case 0x15:	/* ^U */
		w->text[0] = 0;
		return 1;
	}
	if(r < ' ' || r == Kdel || r == Kdown || (r >= KF && r < KF+0x900))
		return 0;
	buf[runetochar(buf, &r)] = 0;
	w->text = realloc(w->text, n + strlen(buf) + 1);
	strcpy(w->text+n, buf);
	return 1;
}

/*
 * the whole event loop, for generated apps
 */
void
uirun(UI *ui, Handler *h, void (*init)(UI*))
{
	Mousectl *mc;
	Keyboardctl *kc;
	Mouse m;
	Rune r;
	Widget *w;
	int rz, redraw;
	Alt a[4];

	for(; h != nil && h->name != nil; h++){
		w = uiget(ui, h->name);
		if(w != nil)
			w->fn = h->fn;
	}

	winsize = smprint("%dx%d", ui->ww, ui->wh);
	if(initdraw(nil, nil, ui->title) < 0)
		sysfatal("initdraw: %r");
	mc = initmouse(nil, screen);
	kc = initkeyboard(nil);
	if(mc == nil || kc == nil)
		sysfatal("mouse/keyboard: %r");
	uiattach(ui, display);
	uilayout(ui, screen->r);
	if(init != nil)
		init(ui);

	a[0].c = mc->c;		a[0].v = &m;	a[0].op = CHANRCV;
	a[1].c = mc->resizec;	a[1].v = &rz;	a[1].op = CHANRCV;
	a[2].c = kc->c;		a[2].v = &r;	a[2].op = CHANRCV;
	a[3].c = nil;		a[3].v = nil;	a[3].op = CHANEND;

	redraw = 1;
	for(;;){
		if(redraw){
			uilayout(ui, screen->r);
			uidraw(ui, screen);
			flushimage(display, 1);
		}
		redraw = 0;
		switch(alt(a)){
		case 0:
			redraw = uimouse(ui, m);
			break;
		case 1:
			if(getwindow(display, Refnone) < 0)
				sysfatal("getwindow: %r");
			redraw = 1;
			break;
		case 2:
			if(r == Kdel)
				threadexitsall(nil);
			redraw = uikey(ui, r);
			break;
		}
	}
}
