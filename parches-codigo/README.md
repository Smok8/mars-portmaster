# Parches de código — M.A.R.S. PortMaster v1.3

- `0001-mars-portmaster-controles-fondo-arena.patch` — sobre
  upstream https://github.com/thelaui/M.A.R.S. en `84664cd`,
  10 archivos: controles directos de mando (girar stick/cruceta,
  empuje arriba/A, fuego RT/X, especial RB/Y), fondo negro con
  starfield PNG y fallback, arena 4:3 1080×810 y layout 800×600,
  español por defecto, partículas reducidas y LB/RB para cambiar de pestaña/modo en menús con pestañas (v1.3). Aplicar con
  `git apply` en la raíz del repo del juego. Verificado con
  `git apply --check --reverse` contra el árbol que compiló la v1.3.
- `shim.cpp` + `compat-symbols.c` — shim SFML propio sobre SDL2
  (ventana, mando, texto, imagen, audio) heredado del de Witch
  Blast y ampliado para M.A.R.S.
- `build-aarch64.sh` — compilación aarch64 completa (clang+lld,
  sysroot jammy). Ver BUILD.md y COMO-SE-HIZO.md.
