// Toolbelt in the emulator, part 4: the full-screen menu (ui = auto).
//   When the port opens Toolbelt asks the terminal what it is (CPR, DA2,
//   DA1); answered as a modern terminal would, the screen comes up; Down chooses the next app and
//   stops the countdown; `i` alone shows the information page, any key
//   leaves it; Enter starts the chosen app with the terminal put back.
// TB_SCREEN=file: the bytes the terminal got, before the app starts (for a
// look: cat it in an 80x24 terminal).
import fs from 'fs';
import { Board, loadUF2, TB } from './tb-emu.js';

let fails = 0;
function check(ok: boolean, what: string) { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fails++; }

const b = new Board();
b.flash.set(fs.readFileSync(process.env.TB_IMAGE!));     // timeout 3, default dirtyJtag, ui = auto
loadUF2(TB.installer, b.flash);
b.start();
b.run(3000, () => b.boots >= 2);

b.run(4000, () => b.connected && b.out.includes('\x1b[c'));
check(b.out.includes('\x1b[6n\xe2\x94\x80\x1b[6n\x1b[>c\x1b[c') && !b.out.includes('Apps ('), 'ui = auto: it asks the terminal first');
b.type('\x1b[1;1R\x1b[1;2R\x1b[>41;390;0c\x1b[?64;1;2;6;22c');      // xterm's answers, UTF-8
b.run(4000, () => b.out.includes('Starting dirtyJtag in'));
check(b.out.includes('\x1b[2J') && b.out.includes(' TOOLBELT ') && b.out.includes('Apps (2)'),
      `${TB.board}, ${TB.mb} MB: the full-screen menu`);
check(b.out.includes('\x1b[0;40;37m\x1b[48;5;16;38;5;250m\x1b[25m') && b.out.includes('\xe2\x94\x8c'),
      'midnight, in 256 colours over 16, with Unicode lines');
check(b.out.includes('Starting dirtyJtag in'), 'the countdown');

let screen = b.out;
b.out = '';
b.type('\x1b[B');                     // Down
b.run(300);
check(b.out.includes('apps/musli.uf2') && b.out.includes('Countdown stopped'), 'Down: Müsli chosen, the countdown stopped');

b.out = '';
b.type('r');                          // r alone: apps/ read again, the same screen
b.run(1500, () => b.out.includes('Read apps/ again'));
check(b.out.includes('Read apps/ again: 2 apps') && b.out.includes('Apps (2)') && !b.out.includes('starting dirtyJtag in'),
      'r alone: apps/ read again, still the full screen');

b.out = '';
b.type('i');
b.run(1500, () => b.out.includes('ui auto'));
check(b.out.includes('Information') && b.out.includes('ui auto'), 'i alone: the information page');
b.out = '';
b.type('x');
b.run(1000, () => b.out.includes('bootloader'));     // the footer: drawn last
check(b.out.includes('Apps (2)') && b.out.includes('apps/musli.uf2'), 'any key: back to the list, Müsli still chosen');
screen += b.out;
if (process.env.TB_SCREEN) fs.writeFileSync(process.env.TB_SCREEN, screen, 'latin1');

b.run(3000);
check(b.boots === 2, 'nothing started on its own');
b.out = '';
b.type('\r');
b.run(8000, () => b.boots >= 3);
check(b.out.includes('Starting dev_musli'), 'Enter: starting Müsli');
check(b.out.includes('\x1b[0m\x1b(B\x1b[2J\x1b[H\x1b[?25h') && b.out.includes('Toolbelt: starting dev_musli'),
      'the terminal put back for the app');
check(b.boots === 3, 'restarted into it');
console.log(fails ? `${fails} FAILED` : 'emulator scenario 4: all passed');
process.exit(fails ? 1 : 0);
