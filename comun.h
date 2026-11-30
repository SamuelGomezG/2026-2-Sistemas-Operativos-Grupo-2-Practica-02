/*
 * comun.h - Definiciones compartidas por el cliente y el servidor TCP:
 * formato de los mensajes (protocolo), criterios de búsqueda y utilidades
 * que garantizan el envío y la recepción completos sobre un flujo de bytes.
 */
#ifndef COMUN_H
#define COMUN_H

#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

/* Archivo CSV por defecto. datos.csv es un enlace al dataset de práctica 1;
 * el servidor también acepta otra ruta como argumento. */
#define RUTA_CSV "datos.csv"

/* Puerto TCP por defecto; ambos programas permiten cambiarlo por argumento */
#define PUERTO_DEFAULT 5000

#define MAX_LINEA 512     /* la línea más larga del CSV mide 456 bytes */
#define MAX_RESULTADOS 20 /* registros que se devuelven por consulta */
#define MAX_CAMPO 16      /* tamaño de cada criterio de búsqueda */

/* Detección de un par que perdió la conectividad (ver activar_keepalive) */
#define KEEPALIVE_ESPERA 30       /* s de silencio antes de la primera sonda */
#define KEEPALIVE_INTERVALO 5     /* s entre sondas sin respuesta */
#define KEEPALIVE_SONDAS 3        /* sondas sin respuesta antes de rendirse */
#define TIMEOUT_SIN_ACK_MS 45000  /* ms máximos sin confirmación: 30 + 3 * 5 s */

/* Columnas del CSV usadas como criterios de búsqueda (empiezan en 0) */
#define COL_ENTIDAD 2
#define COL_FECHA 4
#define COL_MUNICIPIO 22

/* Una solicitud es o bien una CONSULTA con criterios o bien la orden de
 * TERMINAR la conexión. Ambas caben en el MISMO mensaje y se distinguen por
 * `tipo`: así el servidor nunca necesita esperar un segundo recv() para saber
 * qué quiere el cliente. */
enum { CONSULTA, TERMINAR };

/* Los tres criterios viajan juntos en un único mensaje de tamaño fijo: el
 * servidor no tiene que marcar dónde acaba cada parámetro ni coordinar varias
 * lecturas. Un criterio vacío ("") significa "cualquiera" y no se filtra. */
struct solicitud {
    int tipo;
    char entidad[MAX_CAMPO];
    char fecha[MAX_CAMPO];
    char municipio[MAX_CAMPO];
};

/* Resultado de una búsqueda en el CSV: cuántos registros coincidieron en
 * total y una copia de los primeros MAX_RESULTADOS. */
struct resultado {
    long total;
    char lineas[MAX_RESULTADOS][MAX_LINEA];
};

/* Por cada consulta el servidor envía de 0 a MAX_RESULTADOS mensajes
 * REGISTRO seguidos de un FIN (o un único ERROR si no pudo leer el CSV). */
enum { REGISTRO, FIN, ERROR };

/* Mensaje de respuesta. Su tamaño fijo es lo que delimita cada mensaje:
 * el receptor siempre consume exactamente sizeof(struct respuesta) bytes. */
struct respuesta {
    int tipo;
    long total;            /* solo en FIN: total de registros coincidentes */
    char linea[MAX_LINEA]; /* solo en REGISTRO: línea del CSV */
};

/* El protocolo envía las estructuras tal cual, sin serializar. Estos dos
 * chequeos fallan al compilar si se usara una ABI con otro alineamiento. */
_Static_assert(sizeof(struct solicitud) == 52, "struct solicitud debe medir 52 bytes");
_Static_assert(sizeof(struct respuesta) == 528, "struct respuesta debe medir 528 bytes");

/* ---------- Utilidades ---------- */

/* Valida un puerto escrito como texto y lo devuelve como entero (1..65535),
 * o -1 si la cadena está vacía, tiene caracteres sobrantes, desborda o cae
 * fuera de rango. -1 es un centinela inequívoco: ningún puerto válido es
 * negativo. Es la ÚNICA regla de validación del proyecto y vive aquí porque
 * cliente y servidor deben aceptar exactamente los mismos valores: si cada
 * uno validara distinto, el htons()/bind() de un lado y el getaddrinfo() del
 * otro podrían no coincidir. El cliente solo necesita comprobar, por eso
 * descarta el valor devuelto. */
static inline int parsear_puerto(const char *texto) {
    char *fin;
    long valor;

    errno = 0;
    valor = strtol(texto, &fin, 10);

    if (errno != 0 || *texto == '\0' || *fin != '\0' || valor < 1 || valor > 65535)
        return -1;

    return (int)valor;
}

/* Copia en `salida` el campo número `n` de una línea CSV. Las comas que
 * están dentro de comillas (ej. "500,000,000") no separan campos. */
static inline void campo(const char *linea, int n, char *salida, size_t tam) {
    int en_comillas = 0;
    int columna = 0; // columna en la que estamos parados (la primera es 0)
    size_t j = 0;

    /* Recorre los caracteres de UNA sola línea de izquierda a derecha,
     * hasta su salto de línea o su final. Solo se copian los
     * caracteres que caen dentro de la columna pedida (`columna == n`). */
    for (const char *p = linea; *p && *p != '\n' && *p != '\r'; p++) {
        if (*p == '"') {
            en_comillas = !en_comillas;
        }
        else if (*p == ',' && !en_comillas) {
            if (columna == n) // terminó el campo buscado
                break;

            columna++;
        }
        else if (columna == n && j + 1 < tam) {
            salida[j++] = *p;
        }
    }

    salida[j] = '\0';
}

/* Envía exactamente `n` bytes. TCP es un flujo de bytes: send() puede
 * aceptar solo una parte si el buffer de envío se llena, así que se repite
 * hasta completar el mensaje. Devuelve 1 si envió todo y -1 si hubo error.
 *
 * En la FIFO de la práctica 1 este bucle NO hacía falta en el emisor: un
 * write() de 528 B es menor que PIPE_BUF (4096 B) y el kernel garantiza que
 * es atómico. TCP no ofrece esa garantía, por eso aquí envío Y recepción
 * usan bucles. Es la diferencia esencial entre un pipe y un socket TCP. */
static inline int enviar_todo(int fd, const void *buf, size_t n) {
    size_t enviados = 0;

    while (enviados < n) {
        ssize_t r = send(fd, (const char *)buf + enviados, n - enviados, 0);

        if (r == -1) {
            if (errno == EINTR) /* una señal interrumpió la llamada: reintentar */
                continue;

            perror("send");
            return -1;
        }
        if (r == 0) /* no debería ocurrir con SOCK_STREAM y n > 0 */
            return -1;

        enviados += (size_t)r;
    }

    return 1;
}

/* Cierra un descriptor e informa si falla. No se reintenta close() tras
 * EINTR: en Linux el estado del descriptor queda indefinido y reintentar
 * podría cerrar un descriptor reutilizado por otro hilo. */
static inline void cerrar(int fd) {
    if (close(fd) == -1)
        perror("close");
}

/* Si el otro computador pierde la red (cable, Wi-Fi, apagón) no llega ningún
 * FIN ni RST: un recv() sin nada más configurado esperaría indefinidamente.
 * Con keepalive el KERNEL sondea una conexión silenciosa y, si nadie
 * responde, la da por muerta: recv() retorna -1 (normalmente ETIMEDOUT).
 * Un par vivo pero callado NO se desconecta, porque su kernel contesta las
 * sondas sin que el programa haga nada; por eso no se usa SO_RCVTIMEO.
 * TCP_USER_TIMEOUT cubre el otro caso, datos enviados que nunca se confirman.
 * También cortaría a un par vivo que dejara datos nuestros atascados más de
 * ese tiempo. Devuelve 0, o -1 si alguna opción no se pudo activar. */
static inline int activar_keepalive(int fd) {
    int activar = 1;
    int espera = KEEPALIVE_ESPERA;
    int intervalo = KEEPALIVE_INTERVALO;
    int sondas = KEEPALIVE_SONDAS;
    unsigned int sin_ack = TIMEOUT_SIN_ACK_MS;

    if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &activar, sizeof activar) == -1 ||
        setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &espera, sizeof espera) == -1 ||
        setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intervalo, sizeof intervalo) == -1 ||
        setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &sondas, sizeof sondas) == -1 ||
        setsockopt(fd, IPPROTO_TCP, TCP_USER_TIMEOUT, &sin_ack, sizeof sin_ack) == -1)
        return -1;

    return 0;
}

/* Recibe exactamente `n` bytes, porque recv() puede entregar menos de los
 * pedidos. Devuelve 1 si completó el mensaje, 0 si el otro extremo cerró la
 * conexión y -1 si hubo error. */
static inline int recibir_todo(int fd, void *buf, size_t n) {
    size_t recibidos = 0;

    while (recibidos < n) {
        ssize_t r = recv(fd, (char *)buf + recibidos, n - recibidos, 0);

        if (r == 0) /* el par hizo close(): desconexión remota */
            return 0;

        if (r == -1) {
            if (errno == EINTR) /* una señal interrumpió la llamada: reintentar */
                continue;

            perror("recv");
            return -1;
        }

        recibidos += (size_t)r;
    }

    return 1;
}

#endif
