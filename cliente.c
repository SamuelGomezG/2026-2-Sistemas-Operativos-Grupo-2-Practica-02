/*
 * cliente.c - Cliente TCP que consulta el servidor sobre el CSV.
 * Uso: ./cliente [host] [puerto]
 *
 * Si faltan argumentos se piden por teclado. El host puede ser una IP o un
 * nombre; el puerto es el que esté escuchando el servidor.
 */
#include <errno.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "cliente.h"

/* Resuelve el host y se conecta al primero de sus resultados que funcione.
 * Devuelve el descriptor conectado o -1 si no pudo. */
static int conectar(const char *host, const char *puerto) {
    struct addrinfo hints;
    struct addrinfo *resultado;
    struct addrinfo *p;
    int fd = -1;
    int rc;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;       /* IPv4, igual que el servidor */
    hints.ai_socktype = SOCK_STREAM; /* TCP */

    /* getaddrinfo acepta tanto una IP como un nombre */
    rc = getaddrinfo(host, puerto, &hints, &resultado);
    if (rc != 0) {
        fprintf(stderr, "No se pudo resolver %s: %s\n", host, gai_strerror(rc));
        return -1;
    }

    /* getaddrinfo() puede devolver VARIAS direcciones para un mismo nombre.
     * Se prueban en orden hasta que una conecte; por eso socket()+connect()
     * están dentro del lazo y no se intenta una sola vez. */
    for (p = resultado; p != NULL; p = p->ai_next) {
        fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd == -1) {
            perror("socket");
            continue;
        }

        /* El cliente no hace bind(): el kernel le asigna un puerto efímero */
        if (connect(fd, p->ai_addr, p->ai_addrlen) == 0)
            break;

        /* ECONNREFUSED significa que la máquina existe pero NADIE escucha en
         * ese puerto (el servidor no está arriba o se usa otro puerto). Se
         * distingue de un error de red para dar un mensaje útil al usuario. */
        if (errno == ECONNREFUSED)
            fprintf(stderr, "El servidor no está en ejecución.\n");
        else
            perror("connect");

        cerrar(fd);
        fd = -1;
    }

    /* La lista la reserva getaddrinfo() y la libera el cliente */
    freeaddrinfo(resultado);
    return fd;
}

int main(int argc, char *argv[]) {
    char host_buf[64];
    char puerto_buf[16];
    const char *host;
    const char *puerto;
    int fd;

    if (argc > 3) {
        fprintf(stderr, "Uso: %s [host] [puerto]\n", argv[0]);
        return 1;
    }

    if (argc > 1) {
        host = argv[1];
    } else {
        if (leer_texto("Servidor (IP o nombre): ", host_buf, sizeof host_buf) == 0) {
            fprintf(stderr, "Nombre de servidor demasiado largo; páselo como argumento.\n");
            return 1;
        }
        host = host_buf; /* vacío si se acabó la entrada: se rechaza abajo */
    }

    if (argc > 2) {
        puerto = argv[2];
    } else {
        if (leer_texto("Puerto: ", puerto_buf, sizeof puerto_buf) == 0) {
            fprintf(stderr, "Puerto inválido: es demasiado largo.\n");
            return 1;
        }
        puerto = puerto_buf; /* vacío si se acabó la entrada: se rechaza abajo */
    }

    if (host[0] == '\0') {
        fprintf(stderr, "Falta el host del servidor.\n");
        return 1;
    }
    /* parsear_puerto() está en comun.h y es el MISMO validador que usa el
     * servidor. El cliente solo necesita saber si es válido: el valor entero
     * se descarta porque getaddrinfo() recibe el puerto como cadena. */
    if (parsear_puerto(puerto) == -1) {
        fprintf(stderr, "Puerto inválido: '%s'.\n", puerto);
        return 1;
    }

    /* Si el servidor desaparece, send() debe fallar con EPIPE en vez de
     * matar al cliente con la señal SIGPIPE */
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return 1;
    }

    fd = conectar(host, puerto);
    if (fd == -1) {
        fprintf(stderr, "No se pudo conectar a %s:%s.\n", host, puerto);
        return 1;
    }

    /* Si el servidor pierde la red mientras se espera una respuesta, el
     * cliente tampoco debe quedarse en recv() para siempre */
    if (activar_keepalive(fd) == -1)
        perror("setsockopt (keepalive)");

    printf("Conectado a %s:%s.\n", host, puerto);

    while (1) {
        struct solicitud sol = leer_solicitud();

        if (enviar_todo(fd, &sol, sizeof sol) != 1) {
            fprintf(stderr, "No se pudo enviar la solicitud (¿servidor ausente?).\n");
            cerrar(fd);
            return 1;
        }

        if (sol.tipo == TERMINAR)
            break;

        /* Se compara con < 0 y no con != 1 a propósito: recibir_respuesta()
         * devuelve 0 cuando el servidor envió ERROR (no pudo leer el CSV).
         * Eso es recuperable y NO cierra la conexión, así que se vuelve al
         * menú; solo -1 (conexión perdida) obliga a terminar el cliente. */
        if (recibir_respuesta(fd) < 0) {
            cerrar(fd);
            return 1;
        }
    }

    cerrar(fd);
    printf("Conexión terminada.\n");
    return 0;
}
