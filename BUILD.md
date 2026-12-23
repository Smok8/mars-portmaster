# Build — M.A.R.S. PortMaster

Detalle completo en COMO-SE-HIZO.md. Resumen reproducible:

1. Clona https://github.com/thelaui/M.A.R.S. en `84664cd` y aplica
   `parches-codigo/0001-mars-portmaster-controles-fondo-arena.patch`
   (`git apply` en la raíz del repo del juego).
2. Compila aarch64 con `parches-codigo/build-aarch64.sh` (clang+lld,
   sysroot jammy, `-march=armv8-a -mcpu=cortex-a53`, libstdc++
   estática, `-z now`, GLIBC máx 2.34). El shim SFML propio
   (`parches-codigo/shim.cpp` + `compat-symbols.c`) sustituye SFML
   sobre SDL2; gl4es traduce el OpenGL fijo a GLES2/Mali fbdev.
   Ojo: nada de `--wrap=glScissor` (el juego no llama glScissor y
   `__real_glScissor` queda indefinido; ver COMO-SE-HIZO v1.1).
3. Empaqueta `package/` + binario `mars/marsshooter.aarch64` +
   datos del juego + libs SDL2_image/mixer/ttf y gl4es con
   licencias. Cover/screenshot PNG 640×480 en raíz y en `mars/`,
   `gameinfo.xml` a `./mars/cover.png`, cero symlinks, ejecutables
   dentro del zip, `unzip -t` y layout simulado `ports/`.
