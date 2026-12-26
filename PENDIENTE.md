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

## Discos y Panel de control

- [ ] Probar un volumen montado con Windows ya abierto (un disco duro o una
      tarjeta; con disquetes está probado)
- [ ] Copiar con una sola unidad: probar el cambio de discos de principio a fin
- [ ] Disquetes de alta densidad (1,76 MB) y de PC (CrossDOS)
- [ ] Propiedades en File Manager: solo "Read Only" tiene efecto (los otros
      atributos no existen en el Amiga)
- [ ] Panel de control: Fonts, Ports, Printers y Sound; salvapantallas y fondos

## Workbench

- [ ] Un icono de Program Manager deja de funcionar si se mueve o renombra su
      programa (hay que usar `File > Find Amiga Programs`)
- [ ] Sysedit y los argumentos de los programas de Windows siguen usando los
      nombres acortados, como `CARTA~F3.TXT`; tambien las rutas de mas de 125
      letras
- [ ] Papelera (hoy borrar es definitivo)
- [ ] Preferencias que no cubra el Panel de control (impresora, pantalla...)
- [ ] Probar `Format` y `Prefs` del Workbench lanzados desde Windows

## Windows

- [ ] Impresión
- [ ] Sonido
- [ ] Ayuda (WinHelp)
- [ ] Fuentes TrueType
- [ ] Textos en español
- [ ] Reversi: letras del tablero cortadas y ventana más alta que la pantalla

## Velocidad y pruebas

- [ ] Write tarda unos 8 s en abrirse en un A1200 sin acelerar
- [ ] Umbrales del blitter con 68030 o superior
- [ ] WHDLoad de verdad (solo probado con un programa que lo imita)
- [ ] Un A1200 real
- [ ] Pantalla gris al arrancar: 2 de unas 250 veces, solo vista en el emulador
