# ajuno_syx/ — AJ6's own sounds

AJ6 has **32 places**. Until a file takes one, a place is **INIT** (named `AJ 01` .. `AJ 32`).

## Putting a sound in

1. In the emulator, make the sound on an AJ6 track, then use the sound's menu to write a `.syx` (one sound a file).
2. Put the file in this folder (`ajuno_syx/`). The name of the file is the name of the sound on the unit
   (capitals, 10 characters: `ACIDBASS.syx` → `ACIDBASS`).
3. Build as usual. The sounds fill the places in the order of the file names; the rest stay INIT.

To keep an order, name the files `01_ACIDBASS.syx`, `02_PAD.syx`: the digits at the start of a name only order the files,
they are not in the sound's name.

A file may hold many sounds (frames back to back); they are named by the first seven characters of the file name and their
number in it (`MYBANK 02`).

## The frame

46 bytes: `F0 7D 41 4A 36 <chorus> <39 values> F7`.

- `7D` is the educational ID, `41 4A 36` is "AJ6".
- `<chorus>`: 0 off, 1 or 2 (the class of the track's CHORUS send: 45 or 70).
- `<39 values>`: 0..127 each, the track's slots in the order of `AJ_X` in `firmware/src/eng_ajuno.c`
  (SAW, PULSE, PW, PWM, SUB WV, SUB LVL, NOISE, RANGE, HPF, CUTOFF, RES, ENV AMT, KEY FLW, ENV POL, VCF LFO, VCF DYN,
  LFO RATE, LFO DLY, VIBRATO, (unused), F T1..T4, F L1..L3, F KF, A T1..T4, A L1..L3, A KF, VCA, VCA LVL, VCA DYN).

The enumerated slots: SAW 0 OFF, 1..5 = S1..S5; PULSE 0 OFF, 1..3 = P1..P3; SUB WV 0..5 = 1 SQ, 1 PW, 1 G2, 1 G4, 2 SQ, 2 PW;
RANGE 0..3 = 32', 16', 8', 4'; HPF 0 BOOST, 1 FLAT (INIT), 2 = 124 Hz, 3 = 220 Hz; ENV POL 0 +, 1 -; VCA 0 ENV, 1 GATE.
(A frame written before the HPF steps were changed has HPF 0 meaning OFF: it is BOOST now; set it to 1.)

A frame that is not that (another length, a value above 127) is skipped and counted in the build log.

## groups.txt

`max: 32` is the number of places. More places cost about 90 bytes each (120 at most). The environment variable `AJ_MAX`
overrides it.

## Factory sounds

Do not put the factory sounds of any instrument in this folder if the repository is public: they are the makers'.
