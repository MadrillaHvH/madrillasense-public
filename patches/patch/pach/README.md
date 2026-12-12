# CELT voice patch

## Install

- **Windows:** copy `patched/vaudio_celt.dll` to
  `...\Counter-Strike Global Offensive\bin\`
- **Linux:** copy `patched/vaudio_celt_client.so` to
  `.../csgo/bin/linux64/`
- **macOS:** copy `patched/vaudio_celt.dylib` to
  `.../csgo/bin/osx64/`

Back up the old file first.

## Patch yourself

```
python patch_celt.py <original file>
```

Creates `<name>.patched.<ext>`.

## macOS

```
codesign --force --sign - vaudio_celt.dylib
```

## Proof

`diff.txt` one differing byte per file.

This is a community patch.

Credits: ivg, kinija, mad, wizardballs. (alphabetical order)