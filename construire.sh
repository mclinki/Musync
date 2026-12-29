#!/usr/bin/env bash
# Compile le prototype pour Linux, Windows et Android, dans sortie/
set -e; cd "$(dirname "$0")"; O="-std=c++17 -O2 -Wall -Wno-missing-braces -Wno-deprecated-declarations"; SR="$HOME/sysroot/usr"
NDK=$(ls -d "$HOME"/Android/ndk/* | tail -1)/toolchains/llvm/prebuilt/linux-x86_64/bin
ZIG="./.venv/bin/python -m ziglang c++ -target x86_64-windows-gnu"; CLANG="$NDK/aarch64-linux-android28-clang++"
att() { r=0; for j in $(jobs -p); do wait "$j" || r=1; done; [ $r = 0 ] || exit 1; }
# Le décodeur est long à compiler : seulement quand il change.
dec() { [ sortie/decode-$1.o -nt natif/decode.cpp ] || $2 $O -w -c natif/decode.cpp -o sortie/decode-$1.o; }
dec linux g++ & dec win "$ZIG" & dec arm "$CLANG" & att
COEUR="natif/moteur.cpp natif/calibrage.cpp"
g++ $O natif/principal.cpp $COEUR natif/sortie_alsa.cpp sortie/decode-linux.o -idirafter "$SR/include" -L/usr/lib/x86_64-linux-gnu -l:libasound.so.2 -pthread -o sortie/musync2 &
$ZIG $O natif/principal.cpp $COEUR natif/sortie_wasapi.cpp sortie/decode-win.o -lole32 -lws2_32 -liphlpapi -o sortie/musync2.exe &
"$CLANG" $O natif/principal.cpp $COEUR natif/sortie_aaudio.cpp sortie/decode-arm.o -laaudio -static-libstdc++ -o sortie/musync2-arm64 &
g++ $O natif/essais.cpp $COEUR natif/sortie_alsa.cpp sortie/decode-linux.o -idirafter "$SR/include" -L/usr/lib/x86_64-linux-gnu -l:libasound.so.2 -pthread -o sortie/essais &
$ZIG $O -shared natif/api.cpp $COEUR natif/sortie_wasapi.cpp sortie/decode-win.o -lole32 -lws2_32 -liphlpapi -o app/windows/musync.dll &
att; rm -f app/windows/musync.pdb app/windows/musync.lib; ls -la sortie | grep musync2
