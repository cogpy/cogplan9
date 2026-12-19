/*
 * p9studio runtime: a layout file becomes a window of widgets.
 * Shared by the studio (preview/edit) and by generated apps.
 */

typedef struct Widget Widget;
typedef struct UI UI;
typedef struct Handler Handler;

enum
{
	Wlabel,
	Wbutton,
	Wfield,
	Wlist,
	Wcheck,
	Wpanel,
	Nkind
};

enum
{
	Cbg,
	Ctext,
	Cdim,
	Cpanel,
	Cborder,
	Cfield,
	Caccent,
	Cacctext,
	Csel,
	Chover,
	Ncol
};

struct Widget
{
	int	kind;
	char	*name;
	int	x, y, w, h;	/* as written in the layout */
	int	line;		/* line number in the layout file */
	char	**ak, **av;	/* attributes as written */
	int	na;

	Rectangle r;		/* where it landed after uilayout */

	/* live state */
	char	*text;
	int	on;
	char	**items;
	int	nitems;
	int	sel;
	int	top;

	void	(*fn)(UI*, Widget*);
};

struct UI
{
	char	*title;
	int	ww, wh;
	char	*themefile;
	char	*dir;

	Widget	*w;
	int	nw;

	u32int	col[Ncol];
	char	*fontname;
	char	*boldname;
	int	radius;

	Display	*d;
	Image	*img[Ncol];
	Font	*font;
	Font	*bold;

	Rectangle r;
	Widget	*focus;
	Widget	*hot;
	Widget	*down;
	int	obut;
	void	*aux;
};

struct Handler
{
	char	*name;
	void	(*fn)(UI*, Widget*);
};

extern char *uikinds[Nkind];

/* building */
char*	uireadfile(char *path);
UI*	uiparse(char *layout, char *dir);	/* nil + errstr on failure */
int	uitheme(UI*, char *theme);		/* -1 + errstr on failure */
UI*	uinew(char *layout, char *theme);
void	uiattach(UI*, Display*);
void	uifree(UI*);
char*	uifmtline(Widget*, int inlineitems);

/* geometry, drawing, input */
void	uilayout(UI*, Rectangle);
void	uidraw(UI*, Image*);
Widget*	uihit(UI*, Point, int all);
int	uimouse(UI*, Mouse);	/* 1 if a redraw is wanted */
int	uikey(UI*, Rune);
void	uirun(UI*, Handler*, void (*init)(UI*));

/* for handlers */
Widget*	uiget(UI*, char *name);
char*	uiattr(Widget*, char *key);
void	uisettext(Widget*, char*);
void	uiclear(Widget*);
void	uiadditem(Widget*, char*);
