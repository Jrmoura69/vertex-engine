#!/usr/bin/env bash
# Teste do APK num emulador Android (GitHub Actions): instala, abre, espera,
# e guarda o logcat, a tela e o motivo se o app fechar.
set -u
APK="$1"
OUT="${2:-emulador}"
mkdir -p "$OUT"

adb wait-for-device
adb shell getprop ro.build.version.release
adb shell getprop ro.product.cpu.abi
adb logcat -c
adb install -r -g "$APK" || { echo "FALHOU: adb install"; exit 1; }

adb shell am start -W -n com.vertex.editor/.VertexActivity
for i in $(seq 1 18); do
    sleep 5
    PID=$(adb shell pidof com.vertex.editor | tr -d '\r')
    echo "t=$((i*5))s pid=${PID:-nenhum}"
done

adb exec-out screencap -p > "$OUT/tela.png" || true
adb logcat -d -v threadtime > "$OUT/logcat.txt"
adb shell dumpsys activity exit-info com.vertex.editor > "$OUT/exit-info.txt" 2>&1 || true

echo "===== Vertex / SDL / falhas ====="
grep -E " (Vertex|SDL|SDL/APP|SDL/ERROR|AndroidRuntime|DEBUG|libc|linker|System.err)\b|FATAL|UnsatisfiedLinkError|signal [0-9]+" "$OUT/logcat.txt" | tail -n 250
echo "===== exit-info ====="
head -n 60 "$OUT/exit-info.txt"

PID=$(adb shell pidof com.vertex.editor | tr -d '\r')
if [ -z "$PID" ]; then
    echo "RESULTADO: o app FECHOU"
else
    echo "RESULTADO: o app esta ABERTO (pid $PID)"
fi
exit 0
