# The menu

Toolbelt's menu is on the board's USB serial port. Open the port with any
terminal; the baud rate does not matter (it is USB).

| System | Terminal |
|---|---|
| Linux | `picocom /dev/ttyACM0`, `screen /dev/ttyACM0`, `minicom -D /dev/ttyACM0` |
| macOS | `screen /dev/tty.usbmodem*`, `picocom` from Homebrew |
| Windows | PuTTY (Serial, the COM port Device Manager shows), Tera Term |

When a terminal opens the port the menu is drawn, and a running countdown
starts again from the beginning, so a terminal that takes a moment to
connect still sees all of it.

## The screen

![The menu: the title bar, the list of apps with the chosen one
in blue, the chosen app's details, the countdown bar, the keys](menu.png)

From the top: the version, the board, the flash and the free space on the
drive; the apps in `apps/` (`*` marks the default; an app that
cannot run is greyed, with the reason); the chosen app's details: what it
says it is, if it does ("Saying what an app is" in [apps.md](apps.md); `A`
shows the rest), its program name and version, the board it was built for,
its size, its data area; the countdown; a line for messages; a line for
typed commands; the keys.

It needs a terminal of at least 80 columns and 24 rows. Ten apps show at
once; with more, the list scrolls and its border says how many are above
and below.

## Keys

| Key | |
|---|---|
| Up, Down | choose an app |
| PgUp, PgDn, Home, End | choose an app 10 up or down, the first, the last |
| Enter | start the chosen app |
| `1` to `9` | start that app at once |
| `d` | make the chosen app the default (`*`), kept until `CONFIG.TXT` changes |
| `r` | read `apps/` again, after copying files to the drive |
| `i` | information: the flash and its JEDEC ID, the drive, the app in the active area, the settings (also in `INFO.TXT`) |
| `a` | about the chosen app: its description, URL and feature lines, from its own `.uf2` |
| `b` | the RP2040's own bootloader: its RPI-RP2 drive comes up |
| `?`, `h` | help |
| `l`, Ctrl-L | draw the screen again (after resizing, or if something else wrote to the terminal) |
| Esc | clear the command line; leave a page |

Any key stops the countdown, and the key also does what it does: Down
stops it and chooses the next app, Enter starts the chosen app at once.

**Numbers.** With up to 9 apps a digit starts that app. With 10 or more, a
digit starts the app at once only if no other app's number begins with it:
with 12 apps, `5` starts app 5, `1` chooses app 1 and waits; then `2`
starts app 12, or Enter starts app 1.

**The BOOTSEL button** works as in every menu: a short press chooses the
next app and starts the countdown again; held for 2 s, it starts the chosen
app and makes it the default.

## Commands, for scripts

The menu also takes commands, ended by Enter, as Toolbelt 1.0 did:

| Command | |
|---|---|
| `start NAME`, `s NAME` | start an app |
| `NUMBER` | start that app |
| `default NAME`, `d NAME` | make it the default |
| `rescan`, `r` | read `apps/` again |
| `info`, `i` | the information page |
| `about NAME`, `a NAME` | an app's about page (no NAME: the chosen app) |
| `bootloader`, `b` | the RP2040 bootloader |
| `list`, `l` | draw the menu again |
| `help`, `h`, `?` | help |

A NAME is an app's file name (with or without `.uf2`, any case), its
program name, or its number. With no NAME, `start` and `default` mean the
chosen app.

So a letter can be a key or the start of a command. Toolbelt tells them
apart by time: a letter that arrives alone, with nothing after it for
0.12 s, is a key; letters that arrive together, as from a script or a
paste, are a command. A person typing a command can start it with `:`
(`:start musli`), which is never a key.

```
printf 'start musli\r' > /dev/ttyACM0
printf 'default dirtyJtag\r' > /dev/ttyACM0
```

## Which screen: the terminal decides

`ui` in `CONFIG.TXT` on the drive:

| | |
|---|---|
| `ui = auto` | (the default) Toolbelt asks the terminal when it opens the port, and draws what it can show: `full`, `basic` or `plain`. |
| `ui = full` | the screen above: 256 colours (each over a 16-colour fallback), Unicode lines. GNOME Terminal, Konsole, xterm, iTerm2, macOS Terminal, Windows Terminal, PuTTY, tmux. |
| `ui = basic` | the same screen in the 16 ANSI colours, with ASCII lines (`+`, `-`, `\|`): minicom, the Linux console, older terminals. |
| `ui = plain` | lines of text and nothing else, as in Toolbelt 1.0: logs, terminals without cursor movement, scripts that read the output. |

How `auto` asks: a quarter of a second after the port opens (once the
terminal program has set the port up), it asks where the cursor is (CPR),
writes one line character (`─`, in UTF-8), asks again, then asks for the
terminal's device attributes, the secondary (DA2) and then the primary
(DA1). The answers come back in a few milliseconds and are not shown;
without them it asks once more. The questions echoed back by a port not
yet set up are not taken for answers.

- an answer to DA2 (every modern terminal emulator gives one): `full`,
  with Unicode lines if the line character took one column, else the DEC
  line-drawing set (a terminal not set to UTF-8, such as PuTTY set to
  Latin-1);
- DA1 but not DA2 (minicom, the Linux console): `basic`. minicom loses
  both kinds of line character (DEC's set, and UTF-8 characters its reads
  cut in two) and reads 256-colour codes as blinking text;
- no answer to either (a script, `cat`, a log): `plain`, until an answer
  comes.

`ui full`, `ui basic`, `ui plain` or `ui auto`, typed in the menu (`:ui
...` on the full screen), changes the look until the port closes;
`ui = ...` in `CONFIG.TXT` changes it for good.

Colour itself cannot be asked for, so `full` sends each colour twice: the
16-colour code, then the 256-colour one, then "blink off". A terminal with
256 colours shows the second; one without them keeps the first and turns
off the blink that `5` in `38;5;N` gave it.

```
Toolbelt 1.2 on Raspberry Pi Pico    4 MB flash, 2203 KB free on the drive
   1  DirtyJTAG                    dirtyJtag.uf2           29 KB
*  2  MicroPython                  micropython.uf2        324 KB
   3  dev_musli                    musli.uf2               27 KB
starting MicroPython in 6 s  (any key stops; h: help)
```

(`ui = plain`: digits, then Enter, start an app; `h` lists the commands.)

minicom keeps the bottom row for its status line, which hides the menu's
keys: give it a window of 25 rows or more, or turn the status line off
(Ctrl-A O, "Screen and keyboard").

## The colours

Those of the Eurasian jay (*Garrulus glandarius*): its fawn-pink, the
black of its tail and moustache stripe, and the blues of its wing. Five
themes for `ui = full`, set with `theme` in `CONFIG.TXT`
(`test/screen full THEME` shows each):

| `theme =` | |
|---|---|
| `midnight` | (the default) black; blue lines and the blue bar on the chosen app; fawn title and key bars |
| `dusk` | near black with fawn text and brown lines; black title and key bars |
| `feather` | dark grey, brown lines; fawn title and key bars |
| `wing` | the wing's deep blue, with a fawn bar on the chosen app |
| `fawn` | light: the jay's fawn-pink, black bars (Toolbelt 1.1's first look) |

`midnight`, in xterm's 256 colours, and as `ui = basic` draws it in the 16
ANSI colours:

| | 256 colours | 16 colours |
|---|---|---|
| body | black 16, text 250 | black (40), white (37) |
| lines, the rule under the title | 33 (#0087ff) | blue (34) |
| greyed apps | 240 | bright black (90) |
| the chosen app | 33, white 231, bold | blue (44), bright white |
| title bar and keys | fawn 181 (#d7afaf), black text; keys in 26, bold; the tag 26 | white (47), black; keys blue |
| headings | fawn 181, bold | bright white, bold |
| the countdown bar | 39 on 236 | cyan on blue |
| errors | 203, bold | bright red, bold |

## When an app starts

The menu puts the terminal back as it found it (its own colours, the
cursor shown, the screen cleared) and prints `Toolbelt: starting NAME`
before the board restarts into the app, so the app's own output starts on
a clean screen. The restart takes the serial port away; open the app's own
port (if it has one) again.

## The source

`src/tb_menu.c` is the menu as a state machine: keys, time, the button and
the drive in; actions out (start, default, rescan, info, bootloader). It
has no hardware in it, so the host tests drive it directly.
`src/tb_menu_vt.c` draws the screen: it only redraws the parts that
changed (a countdown step is a few hundred bytes; the whole screen about
8 KB). `test/vt.h` is a small VT100 the tests draw on, and `make -C test
screen` builds `test/screen`, which prints a screen to look at, or with
`test/screen live` runs the menu in your terminal, as the board would
(`socat` can put it behind a pty for minicom: see `test/screen.c`).

The only sequences it sends: cursor position (`CSI row;col H`), erase the
screen (`CSI 2 J`) and the rest of a line (`CSI K`), colours and bold
(`CSI ... m`), lines (Unicode in UTF-8, the DEC line-drawing set `ESC ( 0`
... `ESC ( B`, or ASCII), the cursor shown or hidden (`CSI ? 25 h`, `l`),
and with `ui = auto`, its questions (`CSI 6 n`, `CSI > c`, `CSI c`). The keys it reads: the arrows,
Home and End in their CSI and SS3 forms (`ESC [ A`, `ESC O A`), PgUp and
PgDn (`ESC [ 5 ~`, `ESC [ 6 ~`), and the VT220 forms of Home and End
(`ESC [ 1 ~`, `ESC [ 4 ~`).
