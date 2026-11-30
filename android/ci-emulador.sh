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
# A foto da tela tambem no log (base64), para ver sem baixar os artefatos.
echo "===== TELA PNG BASE64 INICIO ====="
base64 -w 0 "$OUT/tela.png" || true
echo
echo "===== TELA PNG BASE64 FIM ====="
adb logcat -d -v threadtime > "$OUT/logcat.txt"
adb shell dumpsys activity exit-info com.vertex.editor > "$OUT/exit-info.txt" 2>&1 || true

# Segunda parte: abre o editor direto num projeto novo (pasta vazia vira projeto).
adb shell am force-stop com.vertex.editor
adb shell run-as com.vertex.editor mkdir -p files/ProjetoCI
adb logcat -c
adb shell am start -W -n com.vertex.editor/.VertexActivity --es vertex_args "/data/user/0/com.vertex.editor/files/ProjetoCI"
sleep 45
adb exec-out screencap -p > "$OUT/editor.png" || true
adb logcat -d -v threadtime > "$OUT/logcat-editor.txt"
echo "===== EDITOR PNG BASE64 INICIO ====="
base64 -w 0 "$OUT/editor.png" || true
echo
echo "===== EDITOR PNG BASE64 FIM ====="
echo "===== Vertex (editor) ====="
grep -E " (Vertex|AndroidRuntime|DEBUG)\b|FATAL|signal [0-9]+" "$OUT/logcat-editor.txt" | tail -n 80
cat "$OUT/logcat-editor.txt" >> "$OUT/logcat.txt"

echo "===== Vertex / SDL / falhas ====="
grep -E " (Vertex|SDL|SDL/APP|SDL/ERROR|AndroidRuntime|DEBUG|libc|linker|System.err)\b|FATAL|UnsatisfiedLinkError|signal [0-9]+" "$OUT/logcat.txt" | tail -n 250
echo "===== exit-info ====="
head -n 60 "$OUT/exit-info.txt"

# O processo Java pode continuar vivo depois do C++ terminar: o que vale e o
# "Finished main function" do SDL (o editor saiu) ou uma queda.
if grep -qE "Finished main function|FATAL|signal (6|11) " "$OUT/logcat.txt"; then
    echo "RESULTADO: o editor FECHOU"
    exit 1
fi
if grep -q "### iniciado" "$OUT/logcat.txt"; then
    echo "RESULTADO: o editor ABRIU e continua rodando"
    exit 0
fi
echo "RESULTADO: o editor nao terminou de abrir em 90 s"
exit 1
