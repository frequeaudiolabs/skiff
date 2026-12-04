# jun6_syx: JUNO-106 patch dumps for JUN6

Put `.syx` files of JUNO-106 patches here and the build (tools/gen_jun6_bank.py, in CI) turns them into JUN6's sounds,
after JUN6's own seven. A file can hold one patch or a whole bank. The sounds are the instrument's own 18 values:
the engine reads them the way the instrument does (see the top of firmware/src/eng_jun6.c).

* Format read: `F0 41 30 <channel> <patch> <18 values> F7` (24 bytes). Single-parameter messages (`F0 41 32 ...`) and
  other frames are skipped, and the build log counts them.
* `groups.txt`: `max: N` is how many are kept (32 at first; the flash left decides how many more fit).
  A patch that repeats another byte for byte is left out.
* Names: `J6 A11` .. `J6 B88` (bank, group, number) from the patch byte of the dump; the instrument has no names.
* The chorus I or II of the patch sets the track's CHORUS send when the sound loads; JUN6's own chorus is that send.

**Roland's factory patches are Roland's:** a public repository with them in it shows them to everyone. Keep this
folder out of a public repository (a private fork is safer), or put in only patches you made yourself.
