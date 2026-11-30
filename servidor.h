/*
 * servidor.h - Búsqueda secuencial en el CSV, respuesta a una consulta y
 * manejo de señales de terminación.
 */
#ifndef SERVIDOR_H
#define SERVIDOR_H

#include <errno.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

#include "comun.h"

/* La pone en 1 el manejador de señales para pedir una salida ordenada. La
 * escribe el manejador (en el hilo principal) y la leen los hilos de atención:
 * `volatile sig_atomic_t` solo sirve entre un manejador y el hilo que
 * interrumpe, así que se usa un atómico de C11, que además se puede tocar
 * desde un manejador cuando no usa cerrojos internos. */
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "atomic_int debe ser lock-free");
static atomic_int terminar = 0;

/* Socket de escucha que el manejador debe cortar, o -1 si no hay ninguno */
static atomic_int escucha_senal = -1;

/* Con solo marcar la bandera quedaría una carrera: si la señal llegara entre
 * `while (!terminar)` y accept(), este se dormiría sin enterarse. shutdown()
 * (permitida en un manejador) la elimina: en Linux, aplicada a un socket de
 * escucha, hace fallar tanto el accept() en curso como cualquiera posterior.
 * Se conserva errno porque el manejador puede interrumpir otra llamada. */
static void manejar_senal(int senal) {
    (void)senal;
    int errno_previo = errno;
    int fd = escucha_senal;

    terminar = 1;
    if (fd != -1)
        shutdown(fd, SHUT_RDWR); /* aquí no se puede informar un fallo */

    errno = errno_previo;
}

/* SIGINT (Ctrl+C) y SIGTERM piden una salida ordenada. No se usa SA_RESTART:
 * así el accept() del principal, que es el único que espera conexiones, no se
 * reinicia y el ciclo puede revisar `terminar`. Los hilos de atención NO
 * reciben estas señales: nacen con SIGINT/SIGTERM bloqueadas porque la
 * máscara se hereda en pthread_create() (ver servidor.c). Así el manejador
 * corre siempre en el hilo principal y nunca interrumpe el recv() de otro.
 * SIGPIPE se ignora para que enviar a un cliente que ya cerró devuelva el
 * error EPIPE en vez de matar al proceso servidor. */
static inline int instalar_senales(void) {
    struct sigaction sa;

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = manejar_senal;

    /* Se registra el mismo manejador para Ctrl+C (SIGINT) y para `kill`
     * (SIGTERM). sigaction() devuelve -1 si no pudo instalarlo. */
    if (sigaction(SIGINT, &sa, NULL) == -1 || sigaction(SIGTERM, &sa, NULL) == -1)
        return -1;

    /* signal() devuelve SIG_ERR si falla; aquí se traduce a -1 / 0 */
    return signal(SIGPIPE, SIG_IGN) == SIG_ERR ? -1 : 0;
}

/* Indica si una línea del CSV cumple todos los criterios no vacíos */
static inline int coincide(const char *linea, const struct solicitud *sol) {
    const char *criterios[] = { sol->entidad, sol->fecha, sol->municipio };
    const int columnas[] = { COL_ENTIDAD, COL_FECHA, COL_MUNICIPIO };
    char valor[MAX_CAMPO];

    for (int i = 0; i < 3; i++) {
        if (criterios[i][0] == '\0')
            continue;

        campo(linea, columnas[i], valor, sizeof valor);

        /* Los criterios se combinan con Y: basta uno que no coincida para
         * descartar la línea sin revisar los demás */
        if (strcmp(valor, criterios[i]) != 0)
            return 0;
    }

    return 1;
}

/* Recorre el CSV completo desde disco, línea por línea. Copia en
 * `res->lineas` los primeros MAX_RESULTADOS registros coincidentes y deja en
 * `res->total` el número de coincidencias. Devuelve 0, o -1 si el archivo no
 * se pudo leer. Si llega una señal de terminación abandona el recorrido
 * (quien llama debe revisar `terminar`).
 *
 * Concurrencia: cada hilo llama aquí con su PROPIO `res` (variable
 * automática en atender_cliente, no static) y abre su PROPIO fopen() por
 * consulta. Cada fopen() crea en el kernel una descripción de archivo
 * abierta independiente, con su propio offset: NO hay un cursor modificable
 * compartido entre hilos, así que NO hace falta ningún mutex. coincide() y
 * campo() solo usan variables locales, por eso son reentrantes. Compartir un
 * único FILE* sí exigiría sincronización; abrir uno por hilo la evita.
 *
 * Memoria: el CSV nunca se carga completo. Solo hay una línea (el buffer de
 * getline) y el buffer interno de 4 KiB de stdio; por eso VmRSS se mantiene
 * en unos pocos MiB frente a los 512 MiB del archivo. */
static inline int buscar(const char *ruta, const struct solicitud *sol,
                         struct resultado *res)
{
    FILE *archivo = fopen(ruta, "r");
    char *linea = NULL; /* buffer dinámico que reserva getline() */
    size_t capacidad = 0;
    int estado = 0;

    res->total = 0;
    if (archivo == NULL)
        return -1;

    /* El primer getline lee el encabezado, que se descarta */
    if (getline(&linea, &capacidad, archivo) == -1)
        estado = -1;

    while (estado != -1 && !terminar && getline(&linea, &capacidad, archivo) != -1) {
        if (!coincide(linea, sol))
            continue;

        if (res->total < MAX_RESULTADOS) {
            /* Quita el salto de línea final (\n o \r\n): strcspn() da la
             * posición del primer \r o \n, y ahí se pone el fin de cadena */
            linea[strcspn(linea, "\r\n")] = '\0';
            snprintf(res->lineas[res->total], MAX_LINEA, "%s", linea);
        }

        res->total++;
    }

    /* getline() devuelve -1 al llegar al final, pero también si falla (error
     * de lectura o falta de memoria, que no siempre activa ferror()). Si el
     * recorrido no se interrumpió y no se llegó al final, el resultado está
     * incompleto y no se debe presentar como bueno */
    if (!terminar && !feof(archivo))
        estado = -1;

    free(linea);

    if (fclose(archivo) == EOF)
        estado = -1;

    return estado;
}

/* Envía la respuesta a una consulta: un único mensaje ERROR si la búsqueda
 * falló, o un REGISTRO por cada línea encontrada seguido de un FIN con el
 * total. Devuelve 1 si se enviaron todos los mensajes y 0 si alguno falló. */
static inline int responder(int fd, const struct resultado *res, int fallo) {
    struct respuesta resp;
    long mostrados;

    /* Se limpia TODA la estructura, incluido el relleno (padding) que el
     * compilador añade entre campos. Como la struct se envía tal cual por la
     * red, esos bytes también viajan: sin este memset llegaría basura del
     * stack y los dos extremos no verían exactamente el mismo mensaje. */
    memset(&resp, 0, sizeof resp);

    if (fallo) {
        resp.tipo = ERROR;
        return enviar_todo(fd, &resp, sizeof resp) == 1;
    }

    resp.tipo = REGISTRO;
    mostrados = res->total < MAX_RESULTADOS ? res->total : MAX_RESULTADOS;

    for (long i = 0; i < mostrados; i++) {
        snprintf(resp.linea, sizeof resp.linea, "%s", res->lineas[i]);

        if (enviar_todo(fd, &resp, sizeof resp) != 1)
            return 0;
    }

    /* El FIN marca el final de la respuesta; la conexión sigue abierta.
     * Se limpia de nuevo para no reenviar la última línea en `linea` ni el
     * total de la consulta anterior: así el FIN lleva solo tipo y total. */
    memset(&resp, 0, sizeof resp);
    resp.tipo = FIN;
    resp.total = res->total;

    return enviar_todo(fd, &resp, sizeof resp) == 1;
}

#endif
