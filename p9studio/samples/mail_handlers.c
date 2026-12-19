/* handlers for mail.layout -- yours to edit; p9studio only appends missing stubs */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "ui.h"

static char **all;	/* every message, as the layout supplied them */
static int nall;

/* rebuild the visible list from the search text and the unread box */
static void
refilter(UI *ui)
{
	Widget *l, *s, *u;
	char buf[128];
	int i;

	l = uiget(ui, "inbox");
	s = uiget(ui, "search");
	u = uiget(ui, "unread");
	uiclear(l);
	for(i=0; i<nall; i++){
		if(u->on && all[i][0] == '\t')	/* unread rows start with a bullet */
			continue;
		if(s->text[0] && cistrstr(all[i], s->text) == nil)
			continue;
		uiadditem(l, all[i]);
	}
	snprint(buf, sizeof buf, "%d of %d messages", l->nitems, nall);
	uisettext(uiget(ui, "status"), buf);
}

void
appinit(UI *ui)
{
	Widget *l;
	int i;

	l = uiget(ui, "inbox");
	nall = l->nitems;
	all = malloc(nall * sizeof(char*));
	for(i=0; i<nall; i++)
		all[i] = strdup(l->items[i]);
	refilter(ui);
}

static void
say(UI *ui, char *verb)
{
	Widget *l;
	char buf[256], *subj, *e;

	l = uiget(ui, "inbox");
	if(l->sel < 0){
		snprint(buf, sizeof buf, "%s: select a message first", verb);
	}else{
		subj = strchr(l->items[l->sel], '\t');
		subj = subj ? strchr(subj+1, '\t') : nil;
		subj = subj ? subj+1 : l->items[l->sel];
		e = strchr(subj, '\t');
		snprint(buf, sizeof buf, "%s: %.*s", verb, e ? (int)(e-subj) : (int)strlen(subj), subj);
	}
	uisettext(uiget(ui, "status"), buf);
}

void
on_compose(UI *ui, Widget *w)
{
	USED(w);
	uisettext(uiget(ui, "status"), "Compose: new message");
}

void
on_reply(UI *ui, Widget *w)
{
	USED(w);
	say(ui, "Reply");
}

void
on_delete(UI *ui, Widget *w)
{
	USED(w);
	say(ui, "Delete");
}

void
on_search(UI *ui, Widget *w)
{
	USED(w);
	refilter(ui);
}

void
on_unread(UI *ui, Widget *w)
{
	USED(w);
	refilter(ui);
}

void
on_inbox(UI *ui, Widget *w)
{
	USED(w);
	say(ui, "Selected");
}
