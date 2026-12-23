# Cómo se hizo — M.A.R.S. PortMaster v1.3

## Fuente
- https://github.com/thelaui/M.A.R.S. HEAD `84664cda094efe6e49d9b1550e4f4f98c33eefa2`, versión 0.7.5.
- Código GPL-3.0+, media CC. Español incluido (`data/locales/Espanol.txt`, languageID 4).
- No estaba en el catálogo oficial PortMaster (verificado 2026-12-21).

## El problema
C++ + SFML 2 + OpenGL fijo (`glBegin/glEnd`, matrices) + TagLib + FriBidi.
SFML oficial usa X11/GLX; Knulli/H700 es fbdev Mali GLES2 sin X.

## Solución
- **Shim SFML propio** (heredado del de Witch Blast, ampliado): ventana,
  eventos, mando, ratón virtual, texto (SDL_ttf), imagen (SDL_image) y
  audio (SDL_mixer) sobre SDL2 con contexto GLES2. Ampliaciones para
  M.A.R.S.: `sf::String` completo (insert/erase/[]/operadores/UTF-32),
  `sf::Utf8`, `VideoMode::getFullscreenModes`, `Listener`, `Shader`/
  `RenderTexture` inertes (shaders desactivados), eventos
  `JoystickMoved` para navegar menús y cursor con stick derecho + R3.
- **gl4es** (el de Frogatto, `gl4es.aarch64/libGL.so.1` + wrapper EGL)
  traduce el OpenGL fijo del juego a GLES2. El shim restaura
  viewport/programa/textura tras dibujar texto para no romper el estado
  fijo del juego. gl4es fuera de `LD_LIBRARY_PATH` (recursión EGL);
  RUNPATH `$ORIGIN/gl4es.aarch64:$ORIGIN/libs.aarch64`.
- **Escalado**: la UI está diseñada para 960×540; a 640×480 se solapa.
  Se siembra resolución lógica 960×540, `getSize()` devuelve el tamaño
  lógico, el texto se mapea con letterbox al panel y
  `--wrap=glViewport/glScissor` escala el viewport GL crudo al panel.
- **TagLib/FriBidi**: stubs mínimos propios (sin metadatos de música;
  UTF-8 identidad LTR — el español va bien, RTL en orden lógico).
- Parches al juego: navegación de menús con botones RG (A confirma,
  B vuelve, cruceta/LB/RB), controles por defecto del jugador 1 con
  stick/cruceta + RT/RB, español por defecto, partículas 50 y
  estrellas reducidas, fracciones de viewport corregidas.

## Compilación
- Host x86_64 primero (193 fuentes): menú en español y layout
  verificados con Xvfb+Mesa (contexto desktop compat solo en host,
  `MARS_GL_DESKTOP=1`; captura `captura-mars.png`).
- aarch64: clang+lld, sysroot jammy, `-march=armv8-a -mcpu=cortex-a53`,
  libstdc++ estática, stubs SONAME con lld, `-z now`, GLIBC máx 2.34,
  sin PLT a cero, PAC/BTI nop-patched. Script `work/build-aarch64.sh`.
- Librerías empaquetadas: SDL2_image/mixer/ttf (de Witch Blast) y gl4es
  (de Frogatto), con licencias en `mars/licenses/`. SDL2 del firmware.

## Empaquetado y verificación
- `port.json` versión 4 (esquema), `exp:false`, cover/screenshot PNG
  640×480 en raíz y en `mars/`, `gameinfo.xml` a `./mars/cover.png`.
- Cero symlinks, ejecutables en el zip, `unzip -t`, `bash -n`, layout
  simulado `ports/`, SHA-256 en el post.
- **Sin probar en RG real ni ROCKNIX.** Riesgos: gl4es+shim
  interleaving en Mali fbdev, rendimiento con bots/partículas, audio.
  Si falla: `mars/log.txt` completo. `conf/debug-on` activa log gl4es.

## v1.1 (2026-12-22) — `__real_glScissor`
- Log RG40XX H/Knulli de Smok (`log-6cbfb874.txt`): mapping y
  `LIBGL_FB=2`/`SDL_VIDEODRIVER=mali` correctos, pero el binario murió
  al cargar, antes de abrir ventana:
  `symbol lookup error: undefined symbol: __real_glScissor`, exit 127.
  No era Mali, ni datos, ni gl4es en ejecución: ni siquiera llegó a
  `main` (con `-z now` el loader resuelve todo al arrancar).
- Causa: el shim usaba `--wrap=glViewport/glScissor` para escalar el
  viewport lógico 960×540 al panel. `--wrap` renombra las referencias
  planas a `__wrap_*` y las `__real_*` del shim a la función real,
  pero solo si existe referencia plana. El juego llama `glViewport`
  (por eso `__real_glViewport` sí se resolvió a `glViewport` de gl4es)
  y **nunca llama `glScissor`**: la única referencia era el
  `__real_glScissor` interno del shim, lld lo dejó tal cual y ninguna
  librería exporta ese nombre. Auditoría de indefinidos de la v1:
  era el único símbolo bogus; el resto SDL2 del firmware, libc/libm
  (GLIBC máx 2.34) y los 67 `gl*` presentes en gl4es.
- Arreglo mínimo, sin cambio de comportamiento: fuera
  `--wrap=glScissor` y `__wrap_glScissor`; el shim llama `glScissor`
  directo con coordenadas físicas del panel (ya las calculaba así).
  `--wrap=glViewport` se queda. Recompilado con el ok de Smok
  (`work/build-aarch64.sh`, clang+lld, sysroot jammy).
- Verificado: `__real_glScissor` ya no está en el binario; indefinidos
  `glScissor`+`glViewport` resueltos por gl4es, IMG/Mix/TTF por las
  libs empaquetadas, sin `__real_*`, GLIBC máx 2.34, BIND_NOW,
  RUNPATH `$ORIGIN/gl4es.aarch64:$ORIGIN/libs.aarch64`, `bash -n`,
  JSON válido, `unzip -t` en completa y parche, layout simulado
  `ports/` (completa y parche sobre v1 conservando `conf/`), bits
  ejecutables dentro de ambos zips, cero symlinks, sin
  COMO-SE-HIZO ni logs en el zip jugable, cover intacta
  (SHA-256 `bd8dd93e…c5c99` en raíz y en `mars/`).
- Completa v1.1 a autoinstall: `mars-v1.1.zip` SHA-256
  `5956b2967304cdc9be5be1d7d782734778acaf9a718274f1662b4a5fa12a157d`.
  Parche v1→v1.1 encima de `ports/` (solo `MARS.sh`,
  `mars/marsshooter.aarch64`, `mars/README.md`):
  `mars-v1-a-v1.1-parche.zip` SHA-256
  `ea99fb76400c6f5ffe0a5f4959acde4f84fa2d5f8fa0f7bc949a7a826c212c72`.
- **v1.1 sin confirmar en RG real** (sin QEMU aarch64 en el host para
  smoke test; la prueba es la RG de Smok). Riesgos que quedan:
  gl4es+shim en Mali fbdev real, rendimiento con bots, audio.
  Post NO PUBLICAR hasta confirmar.

## v1.2 (2026-12-22) — fondo blanco, controles, 16:9 pequeño
- RG de Smok con v1.1: **arranca**, pero fondo blanco en partida
  (en vídeos es negro), cruceta/stick mueven la nave en su eje pero
  no acelera, y se ve pequeño en 16:9 con bandas. Pidió investigar
  y mapear bien teniendo en cuenta que parece de teclado. Cierto:
  el original es teclado (arriba/izquierda/derecha, RControl fuego,
  RShift especial) y la nave es estilo Asteroids: gira y acelera
  hacia donde apunta, no twin-stick de apuntado.
- Causas probables: (1) gptokeyb sin `.gptk` inyectaba teclado por
  defecto encima del mando nativo del shim (doble entrada, como
  Escape Goat v1.2); el empuje dependía solo del eje Y guardado en
  cfg. (2) Starfield JPEG 1024 vía SDL_image/gl4es salía como
  textura incompleta blanca; sin clear negro garantizado.
  (3) Arena de diseño 1440×810 (16:9) + layout 960×540: en panel
  640×480 quedaba 640×360 con bandas, nave pequeña.
- Arreglos: `mars.gptk` vacío `exclusive=false` (gptokeyb solo
  Select+Start); polling directo de mando en `KeyController`
  jugador 1 con equivalencias: girar stick izq./der. X o cruceta,
  empuje stick arriba/cruceta arriba/**A**, fuego **RT/X**,
  especial **RB/Y** (teclado original también vale). Fondo:
  `glClear` negro en `stars::draw`, starfield medium convertido a
  PNG 512×512, fallback a textura negra si una carga falla y wrap
  REPEAT explícito. Tamaño: arena `SPACE_X 1440→1080` (1080×810,
  4:3) y ventana lógica 800×600; llena 640×480 sin bandas y la
  nave crece ~33%. Menús máx. 600×390 caben en 800×600. Launcher
  migra cfg v1/v1.1 a 800×600 y quita `playerIKeys` una vez
  (marcador `conf/v12-migrated`); `conf/` se conserva.
- Recompilado aarch64 con su ok (`work/build-aarch64.sh`).
  Verificado: `bash -n`, JSON válido, `unzip -t` en completa y
  parche, layout simulado parche sobre v1.1 conservando `conf/` y
  migración cfg 960×540→800×600, ejecutables en ambos zips, cero
  symlinks, sin `__real_*`, GLIBC máx 2.34, BIND_NOW, cover en
  raíz y en `mars/`, `port.json` versión 4/`exp:false`.
- Completa v1.2 a autoinstall: `mars-v1.2.zip` SHA-256
  `43f4c80b6a51c0b0fb2dc5414493a5ce9838efa97d0987b4b879270074fb37d5`.
  Parche v1.1→v1.2 encima de `ports/` (`MARS.sh`, binario, README,
  `mars.gptk`, starfield PNG): `mars-v1.1-a-v1.2-parche.zip`
  SHA-256 `350fe5887a91179d07999e51e6356dc387e89e906509d7e5b75dffcb2fd70273`.
- **v1.2 sin confirmar en RG**; post NO PUBLICAR. A confirmar:
  fondo negro, empuje con A/arriba, fuego RT/X, pantalla llena.

## Portada y pack git (2026-12-22)
- Smok: v1.2 «pinta bien, ahora lo pruebo más» en su RG y pidió
  MD, portada y pack git. Portada nueva `portada-mars.png` 640×480
  compuesta con assets del propio juego (logo neón original
  `data/tex/logos/logo1.png` entero, starfield y planetas del
  juego, texto «En español · mando · bots y coop local»); vista y
  comprobada, título completo. Va como `cover.png` en raíz del zip
  y en `mars/`; la screenshot sigue siendo la captura de menú en
  español. Misma v1.2 probada: solo cambian portada, README y
  metadatos. Completa reempaquetada SHA-256
  `ccdb4f4ecd0ecff398147aab6129004fe86680e9747b009affe56d5206e7a2f6`;
  parche v1.1→v1.2 con la portada incluida SHA-256
  `91c35778bd5ec2289c696c904d37677959f3159a179563ea7d3e03addfcdceef`.
- Post `post-telegram-mars.md` con mimo y SE PUEDE PUBLICAR a
  petición de Smok (descripción fiel al repo: SpaceBall es
  proteger tu planeta de la esfera de la muerte, no fútbol).
- Pack git preparado con COMO-SE-HIZO, BUILD, README, post, portada,
  captura, `package/` sin binarios ni datos y `parches-codigo/`
  (parche del juego sobre upstream `84664cd`, shim SFML y script
  de compilación).

## v1.3 (2026-12-22) — pestañas de modos con LB/RB
- Smok con v1.2: al empezar partida no se pueden seleccionar
  otros modos porque están en pestañas; pidió arreglar solo ese
  detalle, con parche, completa, MD y git actualizados. Autorizó
  expresamente editar/recompilar el código (2026-12-22).
- Causa, en el código: en `NewGameMenu.cpp` los cinco modos son
  pestañas de un `TabList` (SpaceBall, DeathMatch, Team-DeathMatch,
  CannonKeep, Grave-Itation Pit; igual Opciones y Acerca de).
  `TabList::keyEvent` solo cambiaba de pestaña con izquierda/
  derecha si el foco estaba en la cabecera (`focusedTab_` sin
  foco interior); dentro de la pestaña, izquierda/derecha se van
  a los controles (sliders/radios). Y en `System/Key.cpp` los
  botones virtuales LB/RB del shim eran `nUp`/`nDown` (foco), no
  pestañas. Con mando no había vía fiable de saltar entre modos.
- Arreglo mínimo, sin tocar partida: nuevos `Key::nTabPrevious`/
  `nTabNext`; LB=anterior, RB=siguiente en `Key.cpp` (cruceta
  arriba/abajo sigue siendo foco). `UiWindow::keyEvent` intercepta
  LB/RB y los manda al `TabList` de la ventana esté el foco donde
  esté (dentro de una pestaña o en un botón bajo ella); si la
  ventana no tiene pestañas, LB/RB caen a foco anterior/siguiente
  como antes. `TabList::keyEvent` cicla a la pestaña anterior/
  siguiente tabulable con `activate()` (marca `activated_` para la
  info del modo y suena el sonido de pestaña). Izquierda/derecha
  siguen ajustando el control enfocado. En partida RB sigue
  siendo especial (polling de `KeyController`, sin cambios) y la
  captura de teclas en Opciones sigue recibiendo LB/RB vía
  `keyboardFixTarget_` antes que la ventana.
- Recompilado aarch64 con su ok (`work/build-aarch64.sh`).
  Verificado: `bash -n`, JSON válido, `unzip -t` en completa y
  parche, layout simulado parche sobre v1.2 conservando
  `conf/mars.cfg`, ejecutables en ambos zips, cero symlinks, sin
  COMO-SE-HIZO ni logs en el zip jugable, cover en raíz y en
  `mars/`, `port.json` versión 4/`exp:false`, sin `__real_*`,
  GLIBC máx 2.34, BIND_NOW, RUNPATH correcto.
- Completa v1.3 a autoinstall: `mars-v1.3.zip` SHA-256
  `783588d4ddda1a8e3a940be4a963ef2db9496aa8aa1659160419004d4ad1b438`.
  Parche v1.2→v1.3 encima de `ports/` (solo `MARS.sh`, binario y
  `mars/README.md`): `mars-v1.2-a-v1.3-parche.zip` SHA-256
  `b9bc9e3c90f3bc51aab39b952753a0aa43bfc18a342841e1c24e15ae86f70f59`.
- **v1.3 confirmada en RG40XX H/Knulli el 2026-12-22**: Smok
  confirmó que ya se puede seleccionar modo con LB/RB («vale
  actualiza con las novedades, ya se puede selecionar. Que chuli
  el juego»). Post SE PUEDE PUBLICAR. ROCKNIX sin probar.

## Publicación (2026-12-23)
- Publicado en el canal @smok008: foto /457, texto /458, zip
  `mars-v1.3.zip` /459 (76.157.793 bytes, SHA-256 de arriba) y
  vídeo https://youtu.be/o73TDDfZtjE primero en /460 como enlace
  con preview; como la preview no salía, se rehízo en /461 como
  captura del juego adjunta con solo el enlace debajo y se borró
  el /460. Sin parche
  v1.2→v1.3 en el canal: no se subió y la v1.2 tampoco estaba allí.
- Repo https://github.com/Smok8/mars-portmaster creado desde el
  pack, saneado a Smok (porter de `port.json` incluido, versión 4
  fija). La release v1.3 no lleva el zip adjunto: el archivo
  jugable solo estaba en Telegram (76 MB) y no se pudo recuperar
  en local al crear el repo; la descarga queda enlazada al canal
  /459 con su SHA-256, sin inventar otro zip.
