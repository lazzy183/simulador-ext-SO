/*
 * simul_ext.c
 * Simulador de un sistema de ficheros tipo ext muy simplificado.
 *
 * Autor: Jordi Machon Plaschy
 * Asignatura: Sistemas Operativos (U-TAD), curso 2026-2027
 *
 * Estructura de particion.bin (100 bloques de 512 bytes):
 *   bloque 0      -> superbloque
 *   bloque 1      -> bytemaps de bloques e inodos
 *   bloque 2      -> lista de inodos
 *   bloque 3      -> directorio (20 entradas)
 *   bloques 4..99 -> datos (los numeros de bloque de los inodos son absolutos)
 *
 * Todo el fichero se lee a memoria al arrancar. Tras cada comando que
 * modifica la particion (rename, remove, copy) los metadatos se vuelven a
 * escribir en particion.bin; los datos se escriben cuando cambian (copy)
 * y siempre al salir.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "cabeceras.h"

#define LONGITUD_COMANDO 100

/* ---------- Prototipos ---------- */
void Printbytemaps(EXT_BYTE_MAPS *ext_bytemaps);
int  ComprobarComando(char *strcomando, char *orden, char *argumento1, char *argumento2);
void LeeSuperBloque(EXT_SIMPLE_SUPERBLOCK *psup);
int  BuscaFich(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos, char *nombre);
void Directorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos);
int  Renombrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
               char *nombreantiguo, char *nombrenuevo);
int  Imprimir(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
              EXT_DATOS *memdatos, char *nombre);
int  Borrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
            EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
            char *nombre, FILE *fich);
int  Copiar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
            EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
            EXT_DATOS *memdatos, char *nombreorigen, char *nombredestino, FILE *fich);
void Grabarinodosydirectorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos, FILE *fich);
void GrabarByteMaps(EXT_BYTE_MAPS *ext_bytemaps, FILE *fich);
void GrabarSuperBloque(EXT_SIMPLE_SUPERBLOCK *ext_superblock, FILE *fich);
void GrabarDatos(EXT_DATOS *memdatos, FILE *fich);

/* ======================================================================
 * main: carga la particion en memoria y ejecuta el bucle de comandos
 * ====================================================================== */
int main(void)
{
    char comando[LONGITUD_COMANDO];
    char orden[LONGITUD_COMANDO];
    char argumento1[LONGITUD_COMANDO];
    char argumento2[LONGITUD_COMANDO];

    EXT_SIMPLE_SUPERBLOCK ext_superblock;
    EXT_BYTE_MAPS ext_bytemaps;
    EXT_BLQ_INODOS ext_blq_inodos;
    EXT_ENTRADA_DIR directorio[MAX_FICHEROS];
    EXT_DATOS memdatos[MAX_BLOQUES_DATOS];
    EXT_DATOS datosfich[MAX_BLOQUES_PARTICION];
    int grabardatos = 0;   /* 1 si el comando ha modificado los bloques de datos */
    int modificado;        /* 1 si el comando ha modificado metadatos */
    FILE *fent;

    /* Lectura del fichero completo de una sola vez, con control de errores */
    fent = fopen("particion.bin", "r+b");
    if (fent == NULL) {
        printf("ERROR: no se puede abrir particion.bin\n");
        return 1;
    }
    if (fread(&datosfich, SIZE_BLOQUE, MAX_BLOQUES_PARTICION, fent) != MAX_BLOQUES_PARTICION) {
        printf("ERROR: particion.bin no tiene %d bloques de %d bytes\n",
               MAX_BLOQUES_PARTICION, SIZE_BLOQUE);
        fclose(fent);
        return 1;
    }

    /* Reparto de los bloques leidos en las estructuras de memoria */
    memcpy(&ext_superblock, &datosfich[0], SIZE_BLOQUE);
    memcpy(&ext_bytemaps,   &datosfich[1], SIZE_BLOQUE);
    memcpy(&ext_blq_inodos, &datosfich[2], SIZE_BLOQUE);
    memcpy(&directorio,     &datosfich[3], MAX_FICHEROS * sizeof(EXT_ENTRADA_DIR));
    memcpy(&memdatos,       &datosfich[PRIM_BLOQUE_DATOS], MAX_BLOQUES_DATOS * SIZE_BLOQUE);

    /* Bucle de tratamiento de comandos */
    for (;;) {
        do {
            printf(">> ");
            fflush(stdout);
            if (fgets(comando, LONGITUD_COMANDO, stdin) == NULL) {
                /* Fin de la entrada (Ctrl+D): se sale guardando como con "salir" */
                strcpy(comando, "salir");
            }
        } while (ComprobarComando(comando, orden, argumento1, argumento2) != 0);

        modificado = 0;

        if (strcmp(orden, "info") == 0) {
            LeeSuperBloque(&ext_superblock);
        }
        else if (strcmp(orden, "bytemaps") == 0) {
            Printbytemaps(&ext_bytemaps);
        }
        else if (strcmp(orden, "dir") == 0) {
            Directorio(directorio, &ext_blq_inodos);
        }
        else if (strcmp(orden, "rename") == 0) {
            if (Renombrar(directorio, &ext_blq_inodos, argumento1, argumento2) == 0)
                modificado = 1;
        }
        else if (strcmp(orden, "imprimir") == 0) {
            Imprimir(directorio, &ext_blq_inodos, memdatos, argumento1);
        }
        else if (strcmp(orden, "remove") == 0) {
            if (Borrar(directorio, &ext_blq_inodos, &ext_bytemaps, &ext_superblock,
                       argumento1, fent) == 0)
                modificado = 1;
        }
        else if (strcmp(orden, "copy") == 0) {
            if (Copiar(directorio, &ext_blq_inodos, &ext_bytemaps, &ext_superblock,
                       memdatos, argumento1, argumento2, fent) == 0) {
                modificado = 1;
                grabardatos = 1;
            }
        }
        else if (strcmp(orden, "salir") == 0) {
            /* Se guarda todo y se termina */
            Grabarinodosydirectorio(directorio, &ext_blq_inodos, fent);
            GrabarByteMaps(&ext_bytemaps, fent);
            GrabarSuperBloque(&ext_superblock, fent);
            GrabarDatos(memdatos, fent);
            fclose(fent);
            return 0;
        }

        /* Escritura de metadatos tras rename, remove y copy */
        if (modificado) {
            Grabarinodosydirectorio(directorio, &ext_blq_inodos, fent);
            GrabarByteMaps(&ext_bytemaps, fent);
            GrabarSuperBloque(&ext_superblock, fent);
            if (grabardatos)
                GrabarDatos(memdatos, fent);
            grabardatos = 0;
        }
    }
}

/* ======================================================================
 * ComprobarComando: separa la linea en orden y hasta dos argumentos y
 * comprueba que la orden existe y lleva los argumentos necesarios.
 * Devuelve 0 si el comando es valido y 1 si no.
 * ====================================================================== */
int ComprobarComando(char *strcomando, char *orden, char *argumento1, char *argumento2)
{
    char extra[LONGITUD_COMANDO];
    int n;

    orden[0] = argumento1[0] = argumento2[0] = '\0';
    n = sscanf(strcomando, "%99s %99s %99s %99s", orden, argumento1, argumento2, extra);

    if (n <= 0)              /* linea vacia: se vuelve a mostrar el prompt */
        return 1;

    /* Las ordenes no distinguen mayusculas (el enunciado usa "Copy") */
    for (int i = 0; orden[i]; i++)
        orden[i] = tolower((unsigned char)orden[i]);

    if (strcmp(orden, "info") == 0 || strcmp(orden, "bytemaps") == 0 ||
        strcmp(orden, "dir") == 0  || strcmp(orden, "salir") == 0) {
        if (n == 1) return 0;
        printf("ERROR: %s no lleva argumentos\n", orden);
        return 1;
    }
    if (strcmp(orden, "imprimir") == 0 || strcmp(orden, "remove") == 0) {
        if (n == 2) return 0;
        printf("ERROR: uso: %s <fichero>\n", orden);
        return 1;
    }
    if (strcmp(orden, "rename") == 0 || strcmp(orden, "copy") == 0) {
        if (n == 3) return 0;
        printf("ERROR: uso: %s <origen> <destino>\n", orden);
        return 1;
    }

    printf("ERROR: Comando ilegal [bytemaps,copy,dir,info,imprimir,rename,remove,salir]\n");
    return 1;
}

/* ======================================================================
 * info: muestra los campos del superbloque
 * ====================================================================== */
void LeeSuperBloque(EXT_SIMPLE_SUPERBLOCK *psup)
{
    printf("Bloque %u Bytes\n", psup->s_block_size);
    printf("inodos particion = %u\n", psup->s_inodes_count);
    printf("inodos libres = %u\n", psup->s_free_inodes_count);
    printf("Bloques particion = %u\n", psup->s_blocks_count);
    printf("Bloques libres = %u\n", psup->s_free_blocks_count);
    printf("Primer bloque de datos = %u\n", psup->s_first_data_block);
}

/* ======================================================================
 * bytemaps: bytemap de inodos completo y 25 primeros de bloques
 * ====================================================================== */
void Printbytemaps(EXT_BYTE_MAPS *ext_bytemaps)
{
    int i;
    printf("Inodos :");
    for (i = 0; i < MAX_INODOS; i++)
        printf("%d ", ext_bytemaps->bmap_inodos[i]);
    printf("\nBloques [0-25] :");
    for (i = 0; i < 25; i++)
        printf("%d ", ext_bytemaps->bmap_bloques[i]);
    printf("\n");
}

/* ======================================================================
 * BuscaFich: devuelve la posicion en el directorio del fichero con ese
 * nombre (distingue mayusculas) o -1 si no existe. Se salta la entrada
 * 0, que es el propio directorio ".".
 * ====================================================================== */
int BuscaFich(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos, char *nombre)
{
    (void)inodos;
    for (int i = 1; i < MAX_FICHEROS; i++) {
        if (directorio[i].dir_inodo != NULL_INODO &&
            strcmp(directorio[i].dir_nfich, nombre) == 0)
            return i;
    }
    return -1;
}

/* ======================================================================
 * dir: lista nombre, tamano, inodo y bloques de cada fichero
 * ====================================================================== */
void Directorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos)
{
    for (int i = 1; i < MAX_FICHEROS; i++) {
        unsigned short ino = directorio[i].dir_inodo;
        if (ino == NULL_INODO || ino >= MAX_INODOS)
            continue;
        EXT_SIMPLE_INODE *pino = &inodos->blq_inodos[ino];
        printf("%-16s tamaño:%-8u inodo:%u bloques:", directorio[i].dir_nfich,
               pino->size_fichero, ino);
        for (int j = 0; j < MAX_NUMS_BLOQUE_INODO; j++)
            if (pino->i_nbloque[j] != NULL_BLOQUE)
                printf(" %u", pino->i_nbloque[j]);
        printf("\n");
    }
}

/* ======================================================================
 * rename: cambia el nombre en la entrada del directorio.
 * Devuelve 0 si se ha hecho y -1 si hay error.
 * ====================================================================== */
int Renombrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
              char *nombreantiguo, char *nombrenuevo)
{
    int pos = BuscaFich(directorio, inodos, nombreantiguo);
    if (pos < 0) {
        printf("ERROR: Fichero %s no encontrado\n", nombreantiguo);
        return -1;
    }
    if (BuscaFich(directorio, inodos, nombrenuevo) >= 0) {
        printf("ERROR: El fichero %s ya existe\n", nombrenuevo);
        return -1;
    }
    if (strlen(nombrenuevo) >= LEN_NFICH) {
        printf("ERROR: El nombre %s es demasiado largo (max %d caracteres)\n",
               nombrenuevo, LEN_NFICH - 1);
        return -1;
    }
    memset(directorio[pos].dir_nfich, 0, LEN_NFICH);
    strcpy(directorio[pos].dir_nfich, nombrenuevo);
    return 0;
}

/* ======================================================================
 * imprimir: concatena los bloques del fichero en el orden del inodo y
 * los muestra como texto. Funciona para ficheros de varios bloques.
 * ====================================================================== */
int Imprimir(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
             EXT_DATOS *memdatos, char *nombre)
{
    unsigned char texto[MAX_NUMS_BLOQUE_INODO * SIZE_BLOQUE + 1];
    int pos = BuscaFich(directorio, inodos, nombre);
    if (pos < 0) {
        printf("ERROR: Fichero %s no encontrado\n", nombre);
        return -1;
    }

    EXT_SIMPLE_INODE *pino = &inodos->blq_inodos[directorio[pos].dir_inodo];
    int nbloques = 0;
    for (int j = 0; j < MAX_NUMS_BLOQUE_INODO; j++) {
        unsigned short b = pino->i_nbloque[j];
        if (b == NULL_BLOQUE)
            continue;
        /* memdatos[0] corresponde al bloque absoluto PRIM_BLOQUE_DATOS */
        memcpy(&texto[nbloques * SIZE_BLOQUE], memdatos[b - PRIM_BLOQUE_DATOS].dato, SIZE_BLOQUE);
        nbloques++;
    }

    /* Solo se muestran los bytes utiles: se corta en size_fichero */
    unsigned int tam = pino->size_fichero;
    if (tam > (unsigned int)(nbloques * SIZE_BLOQUE))
        tam = nbloques * SIZE_BLOQUE;
    texto[tam] = '\0';
    puts((char *)texto);
    return 0;
}

/* ======================================================================
 * remove: libera directorio, inodo y bloques (bytemaps y superbloque).
 * El contenido fisico de los bloques no se borra.
 * ====================================================================== */
int Borrar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
           EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
           char *nombre, FILE *fich)
{
    (void)fich;
    int pos = BuscaFich(directorio, inodos, nombre);
    if (pos < 0) {
        printf("ERROR: Fichero %s no encontrado\n", nombre);
        return -1;
    }

    unsigned short ino = directorio[pos].dir_inodo;
    EXT_SIMPLE_INODE *pino = &inodos->blq_inodos[ino];

    /* 1. Liberar todos los bloques del fichero */
    for (int j = 0; j < MAX_NUMS_BLOQUE_INODO; j++) {
        unsigned short b = pino->i_nbloque[j];
        if (b != NULL_BLOQUE && b < MAX_BLOQUES_PARTICION) {
            ext_bytemaps->bmap_bloques[b] = 0;
            ext_superblock->s_free_blocks_count++;
        }
        pino->i_nbloque[j] = NULL_BLOQUE;
    }

    /* 2. Liberar el inodo */
    pino->size_fichero = 0;
    ext_bytemaps->bmap_inodos[ino] = 0;
    ext_superblock->s_free_inodes_count++;

    /* 3. Vaciar la entrada del directorio */
    memset(directorio[pos].dir_nfich, 0, LEN_NFICH);
    directorio[pos].dir_inodo = NULL_INODO;
    return 0;
}

/* ======================================================================
 * copy: crea un fichero nuevo con el mismo contenido que el origen.
 * Busca el primer inodo libre y, por cada bloque del origen, el primer
 * bloque libre, copiando su contenido con memcpy. Funciona multibloque.
 * ====================================================================== */
int Copiar(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos,
           EXT_BYTE_MAPS *ext_bytemaps, EXT_SIMPLE_SUPERBLOCK *ext_superblock,
           EXT_DATOS *memdatos, char *nombreorigen, char *nombredestino, FILE *fich)
{
    (void)fich;
    int posorig = BuscaFich(directorio, inodos, nombreorigen);
    if (posorig < 0) {
        printf("ERROR: Fichero %s no encontrado\n", nombreorigen);
        return -1;
    }
    if (BuscaFich(directorio, inodos, nombredestino) >= 0) {
        printf("ERROR: El fichero %s ya existe\n", nombredestino);
        return -1;
    }
    if (strlen(nombredestino) >= LEN_NFICH) {
        printf("ERROR: El nombre %s es demasiado largo (max %d caracteres)\n",
               nombredestino, LEN_NFICH - 1);
        return -1;
    }

    EXT_SIMPLE_INODE *porig = &inodos->blq_inodos[directorio[posorig].dir_inodo];

    /* Primera entrada libre del directorio */
    int posdest = -1;
    for (int i = 1; i < MAX_FICHEROS; i++)
        if (directorio[i].dir_inodo == NULL_INODO) { posdest = i; break; }

    /* Primer inodo libre (0 y 1 reservados, 2 es el directorio) */
    int inodest = -1;
    for (int i = 3; i < MAX_INODOS; i++)
        if (ext_bytemaps->bmap_inodos[i] == 0) { inodest = i; break; }

    /* Bloques que necesita el origen */
    int necesarios = 0;
    for (int j = 0; j < MAX_NUMS_BLOQUE_INODO; j++)
        if (porig->i_nbloque[j] != NULL_BLOQUE) necesarios++;

    if (posdest < 0 || inodest < 0 ||
        (unsigned int)necesarios > ext_superblock->s_free_blocks_count) {
        printf("ERROR: No hay espacio libre para copiar %s\n", nombreorigen);
        return -1;
    }

    /* Ocupar el inodo destino y copiar el tamano */
    EXT_SIMPLE_INODE *pdest = &inodos->blq_inodos[inodest];
    ext_bytemaps->bmap_inodos[inodest] = 1;
    ext_superblock->s_free_inodes_count--;
    pdest->size_fichero = porig->size_fichero;
    for (int j = 0; j < MAX_NUMS_BLOQUE_INODO; j++)
        pdest->i_nbloque[j] = NULL_BLOQUE;

    /* Copiar bloque a bloque, en el mismo orden que el origen */
    int k = 0;
    for (int j = 0; j < MAX_NUMS_BLOQUE_INODO; j++) {
        unsigned short borig = porig->i_nbloque[j];
        if (borig == NULL_BLOQUE)
            continue;
        int blibre = -1;
        for (int b = PRIM_BLOQUE_DATOS; b < MAX_BLOQUES_PARTICION; b++)
            if (ext_bytemaps->bmap_bloques[b] == 0) { blibre = b; break; }

        ext_bytemaps->bmap_bloques[blibre] = 1;
        ext_superblock->s_free_blocks_count--;
        pdest->i_nbloque[k++] = (unsigned short)blibre;
        memcpy(memdatos[blibre - PRIM_BLOQUE_DATOS].dato,
               memdatos[borig - PRIM_BLOQUE_DATOS].dato, SIZE_BLOQUE);
    }

    /* Nueva entrada del directorio */
    memset(directorio[posdest].dir_nfich, 0, LEN_NFICH);
    strcpy(directorio[posdest].dir_nfich, nombredestino);
    directorio[posdest].dir_inodo = (unsigned short)inodest;
    return 0;
}

/* ======================================================================
 * Funciones de escritura en particion.bin
 * ====================================================================== */
void Grabarinodosydirectorio(EXT_ENTRADA_DIR *directorio, EXT_BLQ_INODOS *inodos, FILE *fich)
{
    fseek(fich, 2 * SIZE_BLOQUE, SEEK_SET);
    fwrite(inodos, SIZE_BLOQUE, 1, fich);
    fseek(fich, 3 * SIZE_BLOQUE, SEEK_SET);
    fwrite(directorio, sizeof(EXT_ENTRADA_DIR), MAX_FICHEROS, fich);
    fflush(fich);
}

void GrabarByteMaps(EXT_BYTE_MAPS *ext_bytemaps, FILE *fich)
{
    fseek(fich, 1 * SIZE_BLOQUE, SEEK_SET);
    fwrite(ext_bytemaps, SIZE_BLOQUE, 1, fich);
    fflush(fich);
}

void GrabarSuperBloque(EXT_SIMPLE_SUPERBLOCK *ext_superblock, FILE *fich)
{
    fseek(fich, 0, SEEK_SET);
    fwrite(ext_superblock, SIZE_BLOQUE, 1, fich);
    fflush(fich);
}

void GrabarDatos(EXT_DATOS *memdatos, FILE *fich)
{
    fseek(fich, PRIM_BLOQUE_DATOS * SIZE_BLOQUE, SEEK_SET);
    fwrite(memdatos, SIZE_BLOQUE, MAX_BLOQUES_DATOS, fich);
    fflush(fich);
}
