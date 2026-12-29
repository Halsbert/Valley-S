#!/usr/bin/env bash
# ORIGIN con los sanitizadores, en Linux:
#   rtsan  avisa si, tocando, el hilo de audio pide o suelta memoria, espera un cerrojo o abre un archivo (Clang 20 o más)
#   asan   accesos fuera de sitio, memoria ya liberada y cuentas indefinidas (AddressSanitizer y UBSan)
#
#   Tests/Origin/sanitizar.sh <carpeta de compilación, con Ninja> <rtsan|asan> <carpeta de salida> [grupos de medir.py]
#
# Recompila aparte los archivos de ORIGIN y enlaza otro programa: la compilación normal no se toca. Sale con 1 si hay avisos.
set -euo pipefail
build=$(realpath "$1"); kind=$2; mkdir -p "$3"; out=$(realpath "$3"); shift 3
here=$(cd "$(dirname "$0")" && pwd)
groups=("$@"); [ ${#groups[@]} -gt 0 ] || groups=(presets clics azar continua)
cd "$build"
ninja -t commands ValleyS > "$out/ordenes.txt"

compile() {   # archivo, objeto, opciones de más
    eval "$(grep -- "-c [^ ]*/$1\$" "$out/ordenes.txt" | sed -E "s#-o [^ ]+\.o #-o $2 #; s#-MF [^ ]+#-MF $2.d#; s#-MT [^ ]+#-MT $2#") $3"
}

link=$(tail -1 "$out/ordenes.txt")
if [ "$kind" = rtsan ]; then
    # Primero, que el vigilante avise cuando debe: un programa que pide memoria en tiempo real
    printf '%s\n' '#include <cstdlib>' 'extern "C" void __rtsan_realtime_enter(); extern "C" void __rtsan_realtime_exit();' \
        'int main() { __rtsan_realtime_enter(); void* volatile p = std::malloc (64); __rtsan_realtime_exit(); std::free (p); }' > "$out/vigilante.cpp"
    "${CLANG:-clang++-20}" -fsanitize=realtime "$out/vigilante.cpp" -o "$out/vigilante"
    { "$out/vigilante" 2>&1 || true; } | grep -q RealtimeSanitizer || { echo "RealtimeSanitizer no avisa: no sirve de nada seguir"; exit 2; }
    compile DeviceRack.cpp "$out/rack.o" "-DVALLEY_RTSAN"
    link=$(sed -E "s#[^ ]*/DeviceRack\.cpp\.o#$out/rack.o#; s#^: && [^ ]+#: \&\& ${CLANG:-clang++-20} -fsanitize=realtime#" <<< "$link")
else
    for file in Effects Origin2 OriginEngine OriginFilter OriginFx OriginOscillator OriginTables OriginTextures OriginVariation GraniteEngine; do
        compile $file.cpp "$out/$file.o" "-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=null"
        link=$(sed -E "s#[^ ]*/$file\.cpp\.o#$out/$file.o#" <<< "$link")
    done
    link=$(sed -E "s#^: && ([^ ]+)#: \&\& \1 -fsanitize=address,undefined#" <<< "$link")
fi
eval "$(sed -E "s#-o \"?[^\"]*Valley S\"?#-o \"$out/ValleyS\"#" <<< "$link")"

export RTSAN_OPTIONS=halt_on_error=false ASAN_OPTIONS=detect_leaks=0:alloc_dealloc_mismatch=0:halt_on_error=0 UBSAN_OPTIONS=print_stacktrace=1
python3 -B "$here/medir.py" "$out/ValleyS" "$out/medidas" inventario "${groups[@]}" 2>&1 | grep -E "^\[|Error|ERROR|runtime error" || true
# ORIGIN 2, con los mismos trabajos que el motor suelto
python3 -B "$here/medir_motor.py" "$out/ValleyS" "$out/medidas2" nivel rutas saturacion clics azar fuentes deriva tope dibujos matriz transporte lfos secuencia efectos colas graves variaciones 2>&1 | grep -E "^\[|Error|ERROR|runtime error|casos" || true
bad=$({ grep -hE "RealtimeSanitizer|AddressSanitizer|runtime error" "$out"/medidas/avisos_*.txt "$out"/medidas2/avisos_*.txt 2>/dev/null || true; } | wc -l)
echo "== $kind: $bad avisos =="
[ "$bad" = 0 ]
