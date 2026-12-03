# pro5_syx

Put Prophet-5 / Prophet-10 (Rev 4) program dumps here (`*.syx`: one program or a whole bank). The build
(`tools/gen_pro5_bank.py`) reads them in name order and PRO5 lists them after its own nine sounds.

- At most 40 sounds are kept (one bank). `PRO5_MAX=80 ./build.sh` keeps more (240 at most); each takes about
  190 bytes of the image.
- Names come from the dump: upper case, 12 letters at most; a repeat gets a number.
- Only dumps with Sequential's wire format (ID 0x31 / 0x32, command 2 or 3) are read; others are skipped and listed
  in the build log.
- These are somebody's sounds: keep Sequential's factory files out of a public repository.

(日本語)ここにProphet-5/10のプログラムダンプ(.syx)を入れると、ビルド時にPRO5の音色として埋め込まれます。
Sequential社のファイルは、公開リポジトリに置かないでください。
