# M.A.R.S. — a ridiculous shooter (PortMaster v1.3)

Shooter espacial 2D con gravedad, equipos con bots y coop local
(SpaceBall, DeathMatch, Team-DeathMatch, CannonKeep, Grave-Itation Pit).
Juego completo 0.7.5 **en español**, listo para jugar, sin BYOF.

## Instalación
Copia `mars-v1.3.zip` a la carpeta **autoinstall** de PortMaster.
Descarga: canal @smok008/459 (https://t.me/smok008/459);
la release de GitHub no lleva el zip adjunto (ver README del repo).
`conf/` se conserva al reinstalar.

## Controles
El original es de teclado (arriba/izquierda/derecha + Ctrl/Shift);
en la RG va mapeado directo a mando, sin teclado duplicado:
- **Girar**: stick izquierdo o derecho (izquierda/derecha) o cruceta.
- **Acelerar/empuje**: stick arriba, cruceta arriba o **A**.
  La nave se pilota girando y acelerando hacia donde apunta
  (estilo Asteroids), no apuntando con el stick.
- **Disparar**: **RT** o **X**. **Especial**: **RB** o **Y**.
- Menús: **A** confirmar, **B** volver, cruceta navegar,
  **LB/RB cambiar de pestaña** (modos de juego en Nueva partida,
  también Opciones y Acerca de), stick derecho cursor, **R3** clic,
  **Start** pausa. En menús sin pestañas, LB/RB suben/bajan el foco.
- **Select+Start** salir.

## Notas
- v1.3: solo el detalle de las pestañas — LB/RB cambian de modo
  de juego (y de pestaña en Opciones/Acerca de) estés donde estés
  dentro de la pestaña; antes izquierda/derecha solo cambiaban de
  pestaña con el foco en la cabecera y dentro se iban a los
  controles. En partida no cambia nada (RB sigue siendo especial).
- v1.2: arena 4:3 (1080×810) y layout lógico 800×600: llena el
  panel 640×480 sin bandas 16:9 y la nave se ve más grande.
  Fondo espacial negro con starfield (en v1.1 salía blanco en RG).
  Controles directos de mando (gptokeyb ya no inyecta teclado).
- Shaders desactivados, partículas y estrellas reducidas para 1 GB.
- Config en `mars/conf/mars.cfg` (se conserva al reinstalar).
- v1.3 confirmada en RG40XX H/Knulli el 2026-12-22: Smok
  confirmó que ya se puede seleccionar modo con LB/RB. Si falla,
  pasa `mars/log.txt` completo con consola y firmware.
  ROCKNIX sin probar.
- Licencia: código GPL-3.0+; media CC (ver `mars/licenses/`).
  Fuente: https://github.com/thelaui/M.A.R.S.
