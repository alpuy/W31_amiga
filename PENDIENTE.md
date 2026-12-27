# Pendiente

Lo que le falta al port, por orden. `[x]` hecho y probado en el A1200 emulado.

## Hecho

- [x] Disquetes de Amiga desde el menú `Disk`: formatear (FFS, OFS, rápido,
      arrancable), copiar con una o dos unidades y cambiar el nombre
- [x] Detectar solo los discos que se meten y se sacan, con `DF1:` como `B:`;
      avisar si no hay disquete, no tiene formato o está protegido
- [x] Tamaño real de los discos en File Manager; textos de Amiga en Notepad
- [x] Información del icono (tooltypes, pila, herramienta, comentario) y Panel
      de control: Color, Mouse, Desktop, Keyboard, International, Date/Time
- [x] Nombres largos en File Manager (con espacios y acentos): verlos, abrir,
      crear carpetas, renombrar, copiar, mover, borrar y buscar
- [x] Arrastrar documentos sobre un programa, en File Manager y en Program
      Manager: se abren con el, como en el Workbench
- [x] El icono (`.info`) va con su archivo o cajon al renombrarlo, copiarlo,
      moverlo o borrarlo
- [x] Las copias de File Manager conservan la fecha, el comentario y los bits
      de proteccion; un archivo protegido no se borra
- [x] Los cuadros Abrir, Guardar y Browse, y los titulos de los programas, con
      los nombres largos; lo que se guarda lleva el nombre tal como se escribe
- [x] Papelera: lo borrado de un disco duro va a su cajón `Trashcan`, el mismo
      del Workbench, y se puede restaurar
- [x] Los iconos de Program Manager siguen a su programa si File Manager lo
      mueve o renombra; si se movió por otro lado, se busca al abrirlo
- [x] Sonido: `MMSYSTEM` (waveOut, sndPlaySound, mmio) por `audio.device`, los
      sonidos del sistema, Panel de control > Sound y Sound Recorder

- [x] Los programas de Amiga abren sus ventanas dentro de Windows, entre las
      suyas: se tapan, se mueven y se activan unas a otras, y salen en Task List
- [x] Esas ventanas llevan el marco de Windows: título, menú de sistema,
      minimizar, maximizar, mover y cambiar de tamaño
- [x] Iconos de los discos en el escritorio: se abren con doble clic, copian lo
      que se les suelta y recuerdan su sitio
- [x] Vista de iconos en File Manager (`View > Icons`): los dibujos y los sitios
      de los `.info`, también los de color del 3.5/3.2; moverlos, ordenarlos y
      guardar su sitio (el Snapshot y el Clean Up del Workbench)
- [x] AppIcon, AppMenu y AppWindow: iconos en el escritorio, menú `Tools` y
      ventanas de Amiga que aceptan archivos
- [x] Herramientas del Workbench 3.2 lanzadas desde Windows: Clock, MultiView,
      IconEdit, TextEdit, Calculator, Format (solo abrirlo) y Prefs

## Ventanas de Amiga dentro de Windows

- [ ] Las que abren pantalla propia (juegos, Prefs/Pointer) salen aparte
- [ ] Los botones que un programa añade a su barra de título quedan tapados por
      la de Windows; sin sitio para el título, la ventana conserva su marco
- [ ] Las barras de desplazamiento y el dibujo de dentro siguen siendo de Amiga
- [x] Alt+Tab, Alt+Esc, Alt+F4 y Ctrl+Esc llegan a Windows también con una
      ventana de Amiga activa
- [ ] Una ventana que crece mientras Windows dibuja puede quedar manchada
- [ ] Más de 16 a la vez

## Respecto al Workbench 3.1

- [x] Dejar archivos, programas y cajones fuera, en el escritorio (Leave Out)
- [x] Arrastrar esos iconos a un disco o un cajón (copia), a File Manager (copia
      o mueve), a un programa (lo abre) o a la papelera
- [x] La papelera, en el escritorio
- [x] Cajones nuevos con su icono; crear el icono de lo que no lo tiene y cambiar
      su dibujo por el de otro
- [x] Formatear discos duros y tarjetas; International y Directory Cache
- [ ] Panel propio para impresora, puerto serie, modo de pantalla, overscan,
      fuentes, puntero y teclado (los Prefs del Workbench se abren)
- [x] Todos los bits de protección (HSPARWED), también de varios archivos a la vez

## Respecto al Workbench 3.2.3

- [x] Iconos en 240p: los de Windows con todos sus puntos (64x32) y los de
      Amiga a su tamaño real, en Program Manager, File Manager, el Panel de
      control, el escritorio y las ventanas minimizadas
- [x] Lo mismo para los de Amiga en 640x480, y fondo blanco en View > Icons
- [ ] Iconos con más de 16 colores, de más de 32x32 o en PNG y NewIcons
- [x] Montar imágenes ADF (880 KB y 1,76 MB) como disquetes, también para
      escribir: `ADFDISK.EXE` es un dispositivo que imita a trackdisk
- [x] Un ADF que arranca solo: explica por qué no se puede abrir, lo graba en un
      disquete (con progreso y comprobando cada pista) y reinicia el Amiga
- [x] Arrancar un ADF así desde la memoria, sin disquete (los que manejan la
      unidad por su cuenta no pueden: se avisa cuando se nota en el arranque)
- [x] Grabar cualquier ADF en un disquete y guardar un disquete como ADF
- [x] Abrir imágenes ADZ (se descomprimen al lado, como .ADF) y crear un ADF vacío
- [x] Imágenes DMS, también en dos archivos (código de xDMS)
- [ ] Sacar ventanas fuera de la pantalla
- [ ] Textos en el idioma del sistema

## Discos y Panel de control

- [ ] Probar un volumen montado con Windows ya abierto (un disco duro o una
      tarjeta; con disquetes está probado)
- [x] Disquetes de PC de 720 KB, y de 1,44 MB si la unidad es de alta densidad:
      ver, abrir, guardar, borrar, renombrar, carpetas, nombres largos, formatear,
      copiar y poner nombre. Sin CrossDOS; si está activo, se usa el suyo
- [x] Copiar un disquete con una sola unidad, cambiando los discos
- [x] Disquetes de Amiga de alta densidad (1,76 MB): formatear, copiar, nombre,
      guardar como imagen
- [x] Los programas de Amiga ven los disquetes de PC como PC0: y PC1:, sin CrossDOS
- [x] Filtro contra el parpadeo en los modos entrelazados (AGA), en `Screen`
- [ ] Filtro: que siga puesto con ventanas de programas de Amiga abiertas
- [x] Modos sin entrelazado (`DisplayID` en SYSTEM.INI): 15 kHz con la pantalla
      desplazable, Multiscan y DblPAL
- [x] Escritorio que cabe entero en 240p (232 líneas en NTSC, 256 en PAL)
- [x] Repaso de los programas y sus cuadros en 240p (232 líneas): Klondike se
      salía de la pantalla; textos cortados en File Manager, Character Map y
      Paintbrush
- [x] Elegir el modo de pantalla desde el Panel de control (`Screen`), con
      prueba de 8 segundos, reinicio de Windows y rescate con el botón derecho
- [x] Panel de control: Fonts (`src/control/cplfonts.c`)
- [ ] Panel de control: Ports
- [x] Salvapantallas (cinco), fondos de escritorio y tramas, en Desktop
- [x] En Desktop y Font, Tab no pasaba por todos los campos (así viene de w16):
      desde una lista combinada volvía al primero

## Workbench

- [x] Nombres largos en Sysedit y en los argumentos de los programas de Windows,
      y rutas de hasta 258 letras
- [ ] Preferencias que no cubra el Panel de control (modelo de impresora, puerto serie...)
- [ ] Formatear de verdad con el `Format` del Workbench desde Windows

## Windows

- [x] Impresión: PDF Writer (`src/pdfdrv`) y Amiga Printer (`src/amiprn`, por
      printer.device; a los controladores PostScript les manda PostScript
      propio). Probado capturando la salida de los controladores HP LaserJet 4,
      Epson X y PostScript del 3.2, no en papel
- [x] PDF Viewer (`src/pdfview`), con motor propio
- [ ] PDF Viewer: buscar texto, contraseñas y AES-256, JPEG 2000 y JBIG2
- [ ] La ayuda no se imprime
- [ ] Sonido: escucharlo (solo se ha medido su duración y que Paula lee los
      datos), grabar, MIDI, MCI y Media Player
- [x] Ayuda: visor de archivos .HLP (de Windows 3.0 y 3.1) y textos propios de los
      programas (`help/*.txt`, `tools/help.sh`). No imprime ni llama a DLL
- [x] Fuentes TrueType: las Liberation, y las que se añadan. Los anchos de cada
      tamaño se guardan junto a la fuente (`.TTW`; los incluidos los hace
      `tools/ttw.sh`), y PDF Writer las mete en el archivo
- [ ] Usar los `.FON` originales de un PC
- [ ] TrueType: en 240p los anchos no llevan los ajustes de la fuente
- [ ] Textos en español
- [ ] Objetos OLE, red y ventana de MS-DOS
- [x] Reversi: letras del tablero cortadas y ventana fuera de la pantalla

## Velocidad y pruebas

- [x] Abrir programas más rápido. En un A1200 sin acelerar, desde Program
      Manager: Write 4,0 -> 3,1 s, Notepad 3,6 -> 2,7 s, File Manager 5,8 ->
      4,9 s; Program Manager al arrancar, 9,8 -> 7,7 s (los 8 s que se
      anotaron para Write no se han podido repetir)
- [ ] Umbrales del blitter con 68030 o superior
- [x] WHDLoad 20.1 de verdad, en 3.1 y 3.2: Transplant y Galaga '92 arrancan y
      vuelven con su tecla de salir; la ventana de opciones sale en Windows y
      lo que se marca llega al juego (probado con un slave propio)
- [ ] WHDLoad con juegos que piden la ROM Kickstart 1.3
- [ ] Un A1200 real
- [x] Pantalla gris al arrancar: la CPU está aún dentro de la ROM, antes de leer
      el disco (visto con el depurador del emulador); no es del port
- [ ] Bloqueo al arrancar (al buscar programas o pintar iconos): 5 veces en el emulador, sin
      causa conocida. Después, más de 60 arranques seguidos sin que se repita,
      buena parte moviendo el ratón y tecleando durante la búsqueda. Una
      tercera vez se quedó parado al pintar los iconos, con el sonido de inicio
      sonando; en otros 55 arranques seguidos no volvió a pasar. Una cuarta (3.2, 240p,
      equipo muy cargado), con el escritorio aún vacío; en 54 arranques
      seguidos con la misma carga tampoco se ha repetido. Una quinta (3.2,
      240p): parado justo tras crear el grupo "Amiga" vacío; en otros 18
      arranques seguidos no se repitió. Desde entonces un vigilante
      (kernel/watch.h) deja en HANG.TXT qué hacía cada tarea si Windows pasa
      30 s sin atender nada, o con Ctrl+Alt+Help; tools/hangmap.py lo lee.
      Con él se vio que el primer arranque pasaba 32 s sin atender nada al
      calcular los iconos (ahora 17-19 s): alguno de los "bloqueos" pudo ser eso
- [x] Primer arranque sin espera: la búsqueda de programas es una tarea del Amiga
      y los iconos se añaden de uno en uno, con progreso y botón Stop
- [x] Caché en disco de los iconos de Amiga calculados (WINDOWS/AMIICONS.DAT,
      src/shelldll/iconcach.c): van por el contenido del .info
