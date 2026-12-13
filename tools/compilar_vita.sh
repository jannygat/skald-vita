#!/bin/bash
# Compila el .vpk de la Vita. Ejecutar dentro de WSL/Linux con VitaSDK instalado:
#   bash tools/compilar_vita.sh            (desde la raíz del proyecto) → build-vita/skald.vpk
#   bash tools/compilar_vita.sh --publico  → build-vita/skald-publico.vpk, sin el arte del juego en la LiveArea
#                                            (el que se puede compartir)
# Desde PowerShell en Windows:
#   wsl -d Ubuntu --cd /mnt/c/Users/<usuario>/Documents/skald-vita -- bash tools/compilar_vita.sh
#
# La compilación se hace en el sistema de archivos de Linux (~/skald-vita-build): en las carpetas de
# Windows (/mnt/c) Linux no puede ajustar permisos y algunos pasos de VitaSDK fallan (y además es más lento).
# El .vpk final se copia a build-vita/ dentro del proyecto.
set -e
export VITASDK="${VITASDK:-$HOME/vitasdk}"
export PATH="$VITASDK/bin:$PATH"
cd "$(dirname "$0")/.."
BUILD_DIR="${SKALD_VITA_BUILD:-$HOME/skald-vita-build}"

LIVEAREA_JUEGO=ON
SALIDA=build-vita/skald.vpk
if [ "$1" = "--publico" ]; then
  LIVEAREA_JUEGO=OFF
  SALIDA=build-vita/skald-publico.vpk
fi

cmake -S . -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
      -DSKALD_LIVEAREA_JUEGO=$LIVEAREA_JUEGO
cmake --build "$BUILD_DIR" --parallel

mkdir -p build-vita
cp "$BUILD_DIR/skald.vpk" "$SALIDA"
echo "Generado: $SALIDA ($(du -h "$SALIDA" | cut -f1))"
