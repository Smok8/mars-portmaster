# Post publicado — M.A.R.S. v1.3 para PortMaster

Publicado en el canal @smok008: foto /457, texto /458
(https://t.me/smok008/458), zip `mars-v1.3.zip` /459 y vídeo
https://youtu.be/o73TDDfZtjE en /461 como captura del juego con
solo el enlace debajo (el /460 de enlace pelado se borró porque
la preview no salía). Sin parche v1.2→v1.3: no se
subió al canal (la v1.2 tampoco estaba publicada allí).

---

🚀 **M.A.R.S. v1.3 para PortMaster — a ridiculous shooter**

Shooter espacial 2D con gravedad de verdad: tu nave gira sobre su eje y acelera hacia donde apunta el morro, con inercia, planetas que te atraen y aterrizajes que hay que clavar. Equipos con bots, coop local y cinco modos: **SpaceBall** (protege tu planeta de la esfera de la muerte y mándala contra el planeta enemigo), **DeathMatch**, **Team-DeathMatch**, **CannonKeep** (hazte con el mando del cañón gigante) y **Grave-Itation Pit** (el arma INSTA-GRAVE mata de un impacto, pero la gravedad curva los proyectiles).

Armas con nombres de broma, habilidades especiales que crecen con tus estrellas, power-ups y una música que engancha. Juego completo 0.7.5 **en español**, listo para jugar, sin archivos extra.

🎮 **Controles** (el original es de teclado; aquí va directo a mando):

**En partida:** girar con stick izquierdo o derecho o cruceta, acelerar con arriba o **A**, disparar **RT/X**, especial **RB/Y**.

**Menús:** **A** confirmar, **B** volver, cruceta para navegar y **LB/RB para cambiar de pestaña** —en Nueva partida cambian el modo de juego, y también valen en Opciones y Acerca de—; **Start** pausa, **Select+Start** salir.

Pantalla completa 4:3 sin bandas y fondo espacial negro, como debe ser.

📦 **Instalación:** copia `mars-v1.3.zip` en `ports/autoinstall` de la SD, abre PortMaster y se instala solo.
SHA-256: `783588d4ddda1a8e3a940be4a963ef2db9496aa8aa1659160419004d4ad1b438`

🔧 Técnica: shim SFML propio sobre SDL2 + gl4es para el OpenGL fijo sobre GLES2/Mali fbdev, arena 4:3 adaptada al panel 640×480. Probada en RG40XX H/Knulli: v1.3 confirmada el 2026-12-22, ya se pueden seleccionar los modos con LB/RB; ROCKNIX sin probar.

Código GPL-3.0+, media CC. Proyecto original: https://github.com/thelaui/M.A.R.S.
