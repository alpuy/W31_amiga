# w16 para Amiga 1200

Port nativo a 68020 y AmigaOS 3.1 de [w16](https://github.com/segin/w16), una
reimplementación libre (CC0) de Windows 3.1. No contiene código de Microsoft
Windows ni la ROM del Amiga.

Sustituye al Workbench: el Amiga arranca directamente en Program Manager y
desde ahí se abren los programas y juegos de Amiga.

**Descarga**

- [`release/Windows31-Amiga.lha`](release/Windows31-Amiga.lha) (o el
  [ZIP](release/Windows31-Amiga.zip)): copia el cajón `Windows31` al disco duro
  y abre `Arranque` para que el Amiga arranque en Windows.
- [`release/Windows31-boot.hdf.zip`](release/Windows31-boot.hdf.zip): un disco
  de 60 MB que ya arranca en Windows, para emuladores o tarjetas CF.

Instrucciones, teclas y límites: [LEEME.txt](LEEME.txt). Lo que falta:
[PENDIENTE.md](PENDIENTE.md).

- Requiere un A1200 (AGA) con Kickstart 3.0 o 3.1; se recomiendan 8 MB de Fast.
- 16 programas recompilados para 68020: Program Manager, File Manager, Notepad,
  Write, Paintbrush, Calculator, Clock, Calendar, Cardfile...
- Dibuja con el blitter (`display/ablit.c`): rellenos, tramas, copias, scroll,
  mapas de bits y texto, mientras la CPU sigue trabajando.
- Busca los programas y juegos de Amiga del disco, los pone en grupos con su
  icono y los lanza como el Workbench. Sus ventanas salen dentro de Windows,
  con su mismo marco; los que abren pantalla propia, a pantalla completa.
- Los discos tienen su icono en el escritorio, y se pueden dejar fuera archivos,
  programas y cajones (el Leave Out del Workbench). Esos iconos se arrastran a
  discos, cajones, programas, File Manager y la papelera, que también está ahí.
- Crea cajones con su icono, cambia el dibujo de los iconos y pone los bits de
  protección del Amiga.
- File Manager tiene vista de iconos, con los `.info` del Amiga. Los AppIcon,
  AppMenu y AppWindow de los programas funcionan.
- File Manager muestra los nombres largos de Amiga, y los documentos se abren
  arrastrandolos sobre un programa (tambien en Program Manager).
- Los cuadros Abrir y Guardar usan los mismos nombres. Las copias conservan la
  fecha, el comentario y la proteccion.
- File Manager ve los disquetes de Amiga y los de PC (720 KB, `kernel/fat.c` y
  `kernel/mfm.c`; se prueban con `tools/fattest.py`), los formatea, copia y renombra, y
  edita los iconos (tooltypes, pila, herramienta). Hay Panel de control. Abre imágenes ADF, ADZ y DMS como disquetes (`native/adfdisk.c`) y las crea vacías. La ayuda de los programas sale de `help/*.txt` con `tools/help.sh` (necesita `whc`, de OpenWatcom).
- Imprime a PDF (`src/pdfdrv`) o en la impresora del Workbench (`src/amiprn`), y
  tiene un visor de PDF con motor propio (`src/pdfview`; sus fuentes salen de
  `tools/mkpdffont.py`, que necesita fontTools, Liberation y DejaVu).
- No ejecuta los `.EXE` x86 de Windows.
- Probado en FS-UAE con Kickstart 3.1 y con AmigaOS 3.2, no en una máquina real.

## Compilar

Hacen falta:

- un `m68k-elf-gcc` 13 en `/opt/m68k`, con su libgcc compilada con
  `-mshort -msoft-float` (el 68EC020 del A1200 no tiene FPU);
- el repositorio de w16, commit `b1b2752`, compilado según su `BUILDING.md`, en
  `../w16` o donde diga la variable `W16` (de ahí salen recursos y fuentes);
- Python 3 y, para empaquetar, `zip` y `lha`.

```
tools/build.sh   # núcleo y bibliotecas: out/Win
tools/all.sh     # los programas: hd/WINDOWS/*.EXE
tools/hd.sh      # recursos, fuentes y grupos
tools/ttw.sh     # anchos de las fuentes TrueType (tras build.sh y hd.sh)
tools/native.sh  # Arranque, Amiga Shell, Restart
tools/pack.sh    # out/Windows31-Amiga.lha y .zip
tools/hdf.sh     # out/Windows31-boot.hdf (necesita amitools)
ROM=kick31.rom tools/uae.sh "" 30   # prueba en FS-UAE
```

| Carpeta | Contenido |
|---|---|
| `kernel/` | KERNEL y la capa de AmigaOS (`amiga.c`) |
| `display/` | controlador de pantalla por planos |
| `src/` | GDI, USER, SHELL, COMMDLG y los programas, de w16, adaptados |
| `native/` | utilidades nativas: `Arranque`, Amiga Shell, Restart |
| `crt/`, `host/` | arranque de los programas; versión de prueba para qemu-m68k |
| `hd/` | la unidad C: |

Licencia: CC0, con las excepciones indicadas en [`LICENSES/`](LICENSES).

`test/disks.act` recorre disquetes, iconos y Panel de control en FS-UAE.

## Pruebas del dibujo

- `tools/drawtest.sh 40 3000`: el mismo dibujo aleatorio con blitter y sin él
  debe dejar la misma pantalla (con `qemu-m68k` y un blitter emulado).
- `tools/clobber.py ELF`: busca un error de GCC 13 (usa un registro que una
  llamada ha borrado); `tools/build.sh` lo pasa solo.
- `tools/stress.sh SEMILLAS`: regiones y memoria local al azar.
- `tools/bench.sh NOMBRE MODO`: tiempos en FS-UAE con precisión de ciclos.
  MODO es `Blitter=` de SYSTEM.INI: 0 sin blitter, 1 cuando compensa, 2 siempre.
