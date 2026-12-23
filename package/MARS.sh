#!/bin/bash
# M.A.R.S. - a ridiculous shooter v1.3 (0.7.5) para PortMaster (aarch64).
# Twin-stick espacial con gravedad, bots y coop local, en español.
# Técnica: shim SFML propio sobre SDL2 (ventana/mando/audio/texto) +
# gl4es para el OpenGL fijo del juego sobre GLES2/Mali fbdev.
# Controles: giro stick izq./der. o cruceta, empuje arriba o A,
# disparar RT o X, especial RB o Y,
# A confirmar, B volver, cruceta navegar, LB/RB pestañas en menús,
# stick der. cursor, R3 clic, Start pausa, Select+Start salir.
# Licencia: código GPL-3.0+; media CC (ver mars/licenses/).

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi
source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR=/$directory/ports/mars
CONFDIR="$GAMEDIR/conf"
mkdir -p "$CONFDIR"
cd "$GAMEDIR" || exit 1
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1
echo "=== M.A.R.S. v1.3 (0.7.5) ==="
echo "CFW_NAME=$CFW_NAME directory=$directory DISPLAY=${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}"

# gl4es fuera de LD_LIBRARY_PATH (recursión EGL, lección Frogatto);
# el binario lo encuentra por RUNPATH $ORIGIN/gl4es.aarch64.
export LD_LIBRARY_PATH="$GAMEDIR/libs.aarch64:$LD_LIBRARY_PATH"
export HOME="$CONFDIR"
export LANG="es_ES.UTF-8" LC_ALL="es_ES.UTF-8" LANGUAGE="es"
SDL_GAMECONTROLLERCONFIG="${SDL_GAMECONTROLLERCONFIG:-$sdl_controllerconfig}"
export SDL_GAMECONTROLLERCONFIG
echo "SDL_GAMECONTROLLERCONFIG=$SDL_GAMECONTROLLERCONFIG"

if [ -f "${controlfolder}/libgl_${CFW_NAME}.txt" ]; then
  source "${controlfolder}/libgl_${CFW_NAME}.txt"
elif [ -f "${controlfolder}/libgl_default.txt" ]; then
  source "${controlfolder}/libgl_default.txt"
fi
LD_LIBRARY_PATH="$(echo "$LD_LIBRARY_PATH" | tr ':' '\n' | grep -v "gl4es" | paste -sd: -)"
export LD_LIBRARY_PATH="$GAMEDIR/libs.aarch64:$LD_LIBRARY_PATH"
if [ "$CFW_NAME" = "knulli" ]; then
  export LIBGL_ES=2 LIBGL_FB=2 SDL_VIDEODRIVER=mali
  echo "Knulli: forzado LIBGL_FB=2 SDL_VIDEODRIVER=mali"
fi
export SDL_VIDEO_GL_DRIVER="$GAMEDIR/gl4es.aarch64/libGL.so.1"
export SDL_VIDEO_EGL_DRIVER="$GAMEDIR/gl4es.aarch64/libEGL.so.1"
export LIBGL_NOBANNER=1 LIBGL_LOG=0
[ -f "$CONFDIR/debug-on" ] && export LIBGL_LOG=1 LIBGL_DEBUG=1
find_sys_lib() {
  for d in /usr/lib64 /usr/lib /lib64 /lib /usr/lib/aarch64-linux-gnu /usr/local/lib; do
    [ -e "$d/$1" ] && { echo "$d/$1"; return 0; }
  done; return 1
}
SYS_EGL="$(find_sys_lib libEGL.so.1 || find_sys_lib libmali.so || true)"
SYS_GLES="$(find_sys_lib libGLESv2.so.2 || find_sys_lib libGLESv2.so || find_sys_lib libmali.so || true)"
[ -n "$SYS_EGL" ] && export LIBGL_EGL="$SYS_EGL"
[ -n "$SYS_GLES" ] && export LIBGL_GLES="$SYS_GLES"
echo "SDL_VIDEODRIVER=$SDL_VIDEODRIVER LIBGL_FB=$LIBGL_FB LIBGL_EGL=$LIBGL_EGL LIBGL_GLES=$LIBGL_GLES"
echo "LD_LIBRARY_PATH=$LD_LIBRARY_PATH"

# Config: español, layout lógico 800x600 (4:3, llena el panel), sin shaders,
# partículas/estrellas reducidas para 1 GB. Solo se siembra si falta.
[ -f "$CONFDIR/mars.cfg" ] && cp -f "$CONFDIR/mars.cfg" "$GAMEDIR/mars.cfg"
if [ ! -f "$GAMEDIR/mars.cfg" ]; then
  cat > "$GAMEDIR/mars.cfg" <<'EOF'
[languageID] 4
[resolutionX] 800
[resolutionY] 600
[fullScreen] true
[shaders] false
[showSelectLanguage] false
[globalParticleCount] 50
[highStarResolution] false
[starField] 250
EOF
fi

# v1.2: migra cfg de v1/v1.1 (960x540 16:9 con bandas) a 800x600 4:3
# y quita teclas guardadas del jugador 1 (mapeo directo nuevo).
if [ ! -f "$CONFDIR/v12-migrated" ]; then
  if [ -f "$GAMEDIR/mars.cfg" ]; then
    sed -i 's/^\[resolutionX\].*/[resolutionX] 800/; s/^\[resolutionY\].*/[resolutionY] 600/; /^\[playerIKeys\]/d' "$GAMEDIR/mars.cfg"
    grep -q '^\[resolutionX\]' "$GAMEDIR/mars.cfg" || echo '[resolutionX] 800' >> "$GAMEDIR/mars.cfg"
    grep -q '^\[resolutionY\]' "$GAMEDIR/mars.cfg" || echo '[resolutionY] 600' >> "$GAMEDIR/mars.cfg"
  fi
  touch "$CONFDIR/v12-migrated"
  echo "v1.2: cfg migrada a 800x600"
fi

chmod +x "$GAMEDIR/marsshooter.aarch64" "$GAMEDIR"/libs.aarch64/*.so* "$GAMEDIR"/gl4es.aarch64/*.so* 2>/dev/null
if [ ! -x "$GAMEDIR/marsshooter.aarch64" ]; then echo "ERROR: binario no ejecutable"; exit 1; fi

$GPTOKEYB "marsshooter.aarch64" -c "$GAMEDIR/mars.gptk" &
pm_platform_helper "$GAMEDIR/marsshooter.aarch64" 2>/dev/null
./marsshooter.aarch64
EXIT=$?
echo "M.A.R.S. exit code: $EXIT"
[ -f "$GAMEDIR/mars.cfg" ] && cp -f "$GAMEDIR/mars.cfg" "$CONFDIR/mars.cfg"
kill -9 $(pidof gptokeyb) 2>/dev/null
pm_finish 2>/dev/null
exit $EXIT
