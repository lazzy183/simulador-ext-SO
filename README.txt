Proyecto de Sistemas Operativos 2026-2027 - Simulador de sistema de ficheros ext simplificado

Alumno: Jordi Machon Plaschy (trabajo realizado en solitario)

Ficheros:
  simul_ext.c    -> codigo fuente del simulador
  cabeceras.h    -> estructuras del sistema de ficheros (proporcionado)
  particion.bin  -> particion de pruebas (proporcionada)
  video.txt      -> enlace al video explicativo

Compilar y ejecutar (en la carpeta donde esta particion.bin):
  gcc -Wall -o simul_ext simul_ext.c
  ./simul_ext

Comandos: info, bytemaps, dir, rename <origen> <destino>, imprimir <fichero>,
          remove <fichero>, copy <origen> <destino>, salir
