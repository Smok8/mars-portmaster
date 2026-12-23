# 🚀 M.A.R.S. — a ridiculous shooter para PortMaster

![Portada de M.A.R.S.](screenshots/cover.png)

Shooter espacial 2D con gravedad de verdad: tu nave gira sobre su eje y acelera hacia donde apunta el morro, con inercia, planetas que te atraen y aterrizajes que hay que clavar. Equipos con bots, coop local y cinco modos: **SpaceBall** (protege tu planeta de la esfera de la muerte y mándala contra el planeta enemigo), **DeathMatch**, **Team-DeathMatch**, **CannonKeep** (hazte con el mando del cañón gigante) y **Grave-Itation Pit** (el arma INSTA-GRAVE mata de un impacto, pero la gravedad curva los proyectiles). Armas con nombres de broma, habilidades especiales que crecen con tus estrellas, power-ups y una música que engancha.

Port **v1.3** para consolas con PortMaster (Knulli / ROCKNIX): juego completo 0.7.5 **en español**, listo para jugar, sin BYOF ni archivos extra.

## 🖼️ Portada y captura

| Portada | Menú en español |
| :---: | :---: |
| <a href="screenshots/cover.png"><img src="screenshots/cover.png" width="300" alt="Portada de M.A.R.S."></a> | <a href="screenshots/screenshot-1.png"><img src="screenshots/screenshot-1.png" width="300" alt="Menú principal de M.A.R.S. en español"></a> |

La captura es el menú principal en español del port (640×480); la portada está compuesta con assets del propio juego.

## ✨ Qué trae

- 🇪🇸 **Español** del propio juego, por defecto
- 🎮 **Mando directo**, sin teclado duplicado: el original es de teclado y aquí va mapeado a la RG
- 🪐 Cinco modos con bots y coop local: SpaceBall, DeathMatch, Team-DeathMatch, CannonKeep y Grave-Itation Pit
- 📺 Arena 4:3 (1080×810) y layout lógico 800×600: llena el panel 640×480 sin bandas 16:9, fondo espacial negro con starfield y la nave más grande
- ✅ Confirmado en **RG40XX H/Knulli** el 2026-12-22: ya se pueden seleccionar los modos con LB/RB
- 🔧 Técnica: shim SFML propio sobre SDL2 + gl4es para el OpenGL fijo sobre GLES2/Mali fbdev, shaders desactivados y partículas/estrellas reducidas para 1 GB

## 📥 Instalación

> ⚠️ **Dónde está el zip:** el paquete jugable `mars-v1.3.zip` (76.157.793 bytes) está publicado en el canal de Telegram, en [@smok008/459](https://t.me/smok008/459) (texto del post en [/458](https://t.me/smok008/458)). La [release v1.3](https://github.com/Smok8/mars-portmaster/releases/tag/v1.3) de este repo **no lleva el zip adjunto**: al crear el repo el archivo solo estaba en Telegram (76 MB) y no se pudo recuperar en local, así que no se ha inventado ni resubido otro zip distinto. Descárgalo del canal y verifica el SHA-256 de abajo.

1. Descarga `mars-v1.3.zip` de [@smok008/459](https://t.me/smok008/459).
2. Cópialo a `ports/autoinstall` de la SD, abre PortMaster y se instala solo.
3. La configuración vive en `mars/conf/mars.cfg` y se conserva al reinstalar.

SHA-256 de `mars-v1.3.zip`: `783588d4ddda1a8e3a940be4a963ef2db9496aa8aa1659160419004d4ad1b438`

Vídeo: https://youtu.be/o73TDDfZtjE

## 🎮 Controles

El original es de teclado (arriba/izquierda/derecha + Ctrl/Shift); en la RG va mapeado directo a mando, sin teclado duplicado. La nave se pilota estilo Asteroids: gira y acelera hacia donde apunta, no apuntando con el stick.

**En partida**

- **Girar:** stick izquierdo o derecho (izquierda/derecha) o cruceta
- **Acelerar/empuje:** stick arriba, cruceta arriba o **A**
- **Disparar:** **RT** o **X**
- **Especial:** **RB** o **Y**

**Menús**

- **A** confirmar, **B** volver, cruceta navegar
- **LB/RB cambiar de pestaña**: en Nueva partida cambian el modo de juego, y también valen en Opciones y Acerca de, estés donde estés dentro de la pestaña. En menús sin pestañas, LB/RB suben/bajan el foco
- Stick derecho cursor, **R3** clic
- **Start** pausa
- **Select+Start** salir

En partida LB/RB no cambian nada de lo anterior: **RB** sigue siendo el especial.

## 📚 Cómo se ha hecho

- [COMO-SE-HIZO.md](COMO-SE-HIZO.md) — shim SFML sobre SDL2, gl4es, arena 4:3, fondo negro, controles directos y pestañas LB/RB, con fallos y arreglos v1→v1.3
- [BUILD.md](BUILD.md) — resumen reproducible de compilación y empaquetado
- [ESTADO.md](ESTADO.md) — estado, hashes, canal y qué queda sin probar
- [README-port.md](README-port.md) — readme del paquete
- [docs/post-telegram.md](docs/post-telegram.md) — post publicado en el canal @smok008/458
- `parches-codigo/` — parche del juego sobre upstream, shim SFML y script de compilación aarch64
- `package/` — lanzador y metadatos (`port.json` versión 4, esquema PortMaster), sin binarios ni datos del juego

## ⚠️ Limitaciones honestas

- ROCKNIX sin probar todavía; confirmado solo en RG40XX H/Knulli.
- Shaders desactivados y partículas/estrellas reducidas para que quepa en 1 GB.
- El zip jugable no está adjunto en la release de GitHub (ver Instalación): descarga en el canal @smok008/459.
- Si falla, pasa `mars/log.txt` completo, con consola y firmware.

## 📄 Licencias

Código GPL-3.0+; media CC (ver `package/mars/licenses/`). Proyecto original: https://github.com/thelaui/M.A.R.S. Port no oficial, sin afiliación con el equipo de M.A.R.S.

Canal: https://t.me/smok008/458
