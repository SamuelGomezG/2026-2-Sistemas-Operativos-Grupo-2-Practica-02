/*
 * servidor.h - Búsqueda secuencial en el CSV, respuesta a una consulta y
 * manejo de señales de terminación.
 */
#ifndef SERVIDOR_H
#define SERVIDOR_H

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "comun.h"

/* La pone en 1 el manejador de señales para pedir una salida ordenada */
static volatile sig_atomic_t terminar = 0;

static void manejar_senal(int senal) {
    (void)senal;
    terminar = 1;
}

/* SIGINT (Ctrl+C) y SIGTERM solo marcan la bandera, para que el hilo
 * principal cierre el socket de escucha y salga. No se usa SA_RESTART: así,
 * accept() y recv() bloqueados retornan con EINTR.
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
 * En memoria solo hay una línea a la vez (el buffer de getline). */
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

    if (ferror(archivo))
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

    /* El FIN marca el final de la respuesta; la conexión sigue abierta */
    memset(&resp, 0, sizeof resp);
    resp.tipo = FIN;
    resp.total = res->total;

    return enviar_todo(fd, &resp, sizeof resp) == 1;
}

#endif
