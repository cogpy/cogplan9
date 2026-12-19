# p9studio

A window is a text file. `p9studio` shows that file as a live Plan 9 window,
lets you drag the widgets about (it rewrites the file), and turns the file
into a C program. Runs on plan9port (libdraw, libthread).

![the sample in the studio, one widget selected](shots/edit.png)

## Use

```
p9studio edit  samples/mail.layout          # live studio; save the file in any editor and it reloads
p9studio gen   samples/mail.layout          # write mail.c and mail_handlers.c
p9studio build samples/mail.layout          # gen + compile -> samples/mail
p9studio run   samples/mail.layout
p9studio shot  samples/mail.layout out.png [widget]
```

Needs `$PLAN9` (default `/usr/local/plan9`) and an X display. The script
compiles the studio into `bin/` on first use.

In the studio: button 1 selects and drags, the corner square resizes (4-pixel
grid), arrow keys nudge by one pixel, button 3 has Try it / Edit, Generate C,
Save picture, Quit. A broken layout or theme keeps the last good window up
and shows the error in a red strip.

## Layout file

```
window Mail 660 420 theme=dark.theme
button compose      8    8   88   24 text=Compose style=primary
field  search     252    8 -132   24 hint='Search mail'
list   inbox        8   48   -8  -32 items=@mail.items cols=22,170,0,84
```

One widget per line: `kind name x y w h [key=value ...]`.

- Negative `x`/`y` count from the right/bottom edge.
- `w`/`h` of zero or less stretch to that distance from the right/bottom edge.
- Values with spaces take Plan 9 quotes: `text='Unread only'`.
- Later lines draw on top of earlier ones.

| kind | attributes |
|---|---|
| `label` | `text`, `align=left\|center\|right`, `font=bold`, `colour=dim\|accent` |
| `button` | `text`, `style=primary` |
| `field` | `text`, `hint` |
| `list` | `items=a\|b\|c` or `items=@file` (one row per line, tab-separated columns), `cols=` widths, `0` = the stretchy one |
| `check` | `text`, `on=1` |
| `panel` | `border=top,bottom,left,right\|all` |

## Theme file

`key value` lines: the colours `bg text dim panel border field accent
accenttext select hover` as `#RRGGBB`, plus `font`, `bold` (font paths;
`/mnt/font/Name/10a/font` goes through fontsrv) and `radius`. With no theme
the built-in look is dark; `samples/acme.theme` is the pastel one.

## Generated program

`name.c` holds the layout and theme as strings plus the wiring, and is
rewritten on every `gen`. `name_handlers.c` is yours: `gen` only appends
stubs for handlers it cannot find. Each button, field (Enter), list (row
click) and check gets `void on_<name>(UI*, Widget*)`; `appinit(UI*)` runs
once before the first draw. From a handler use `uiget`, `uisettext`,
`uiclear`, `uiadditem` and the `Widget` fields `text`, `on`, `sel`, `items`
(see `ui.h`). The built program needs no files at run time.

## Not there yet

Field cursor is always at the end; no keyboard focus traversal; list
scrolls by wheel only; item text cannot contain `'` or `|` when inlined.
