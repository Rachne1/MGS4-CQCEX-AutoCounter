#!/bin/sh
# Builds both plugins with free LLVM tools (clang, lld-link, llvm-rc, llvm-dlltool). Works on Linux, macOS or Windows (Git Bash).
set -e
CFLAGS="--target=x86_64-pc-windows-msvc -O1 -fno-builtin -fno-stack-protector -mno-stack-arg-probe"
llvm-dlltool -m i386:x86-64 -d kernel32.def -l kernel32.lib
llvm-rc /fo ver.res ver.rc
llvm-rc /fo ver_ko.res ver_ko.rc
clang $CFLAGS -c cqcex_autocounter.c -o cqcex_autocounter.obj
clang $CFLAGS -c cqcex_knockout.c    -o cqcex_knockout.obj
lld-link /Brepro /dll /entry:DllMain /nodefaultlib cqcex_autocounter.obj ver.res    kernel32.lib /out:CQCEX_AutoCounter_Alt.asi
lld-link /Brepro /dll /entry:DllMain /nodefaultlib cqcex_knockout.obj    ver_ko.res kernel32.lib /out:CQCEX_Knockout.asi
echo "Built CQCEX_AutoCounter_Alt.asi and CQCEX_Knockout.asi"
