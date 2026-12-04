# CQC EX for METAL GEAR SOLID 4 (Master Collection) - plugin source

Source code for the two ASI plugins shipped with the CQC EX mod:

| File | Builds | What it does |
|---|---|---|
| `cqcex_autocounter.c` | `CQCEX_AutoCounter_Alt.asi` | When a soldier (hit type 95) or a Frog (hit type 98) melees Snake while he faces them, the hit is cancelled and Snake performs his CQC counter throw. Frogs can't counter this counter. No controller input is read or faked. |
| `cqcex_knockout.c` | `CQCEX_Knockout.asi` | Delays the knockout, hit reaction and voice of a CQC-thrown enemy until the slam frame of the animation, so the stars and grunt line up. |

Both plugins:
- use only `kernel32.dll` (no C runtime, no other libraries),
- write no files and make no network or registry access,
- check every game location they patch first, and change nothing if the game version doesn't match.

## Building

Requires the free LLVM toolchain (clang, lld-link, llvm-rc, llvm-dlltool), on Linux, macOS, or Windows (Git Bash / MSYS2):

```sh
sh build.sh
```

This produces `CQCEX_AutoCounter_Alt.asi` and `CQCEX_Knockout.asi`. The build is reproducible (`/Brepro`), so the output should match the files in the Nexus download byte for byte with the same LLVM version (built with LLVM 18).

## Files
- `kernel32.def` - list of the Windows functions used (turned into an import library by `llvm-dlltool`)
- `ver.rc`, `ver_ko.rc` - version information embedded in each plugin
- `build.sh` - the build commands
