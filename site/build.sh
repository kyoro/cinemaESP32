#!/bin/sh
# Builds cinema.js and cinema.wasm for the editor. Needs emscripten (emcc).
set -e
cd "$(dirname "$0")/.."
mkdir -p site/obj
F="-std=c++20 -O3 -ffast-math -msimd128 -fwasm-exceptions -w -Icomponents/cinema/include -Ibake"
for f in components/cinema/src/*.cpp bake/*.cpp site/wasm/api.cpp; do
  em++ $F -c "$f" -o "site/obj/$(basename "$f").o" &
  P="$P $!"
done
for p in $P; do wait "$p"; done
em++ $F site/obj/*.o -o site/cinema.js -sMODULARIZE -sEXPORT_NAME=Cinema -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=64MB -sSTACK_SIZE=1MB -sFORCE_FILESYSTEM \
  -sENVIRONMENT=web,worker,node -sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,HEAPF32,HEAPF64,stringToNewUTF8,UTF8ToString -sEXPORTED_FUNCTIONS=_free
cp tools/cost_model.json site/
ls -l site/cinema.js site/cinema.wasm
