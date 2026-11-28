/*
 * servidor.c - Servidor TCP que atiende consultas sobre el CSV.
 * Uso: ./servidor [puerto] [ruta_csv]
 *
 * En esta etapa el servidor atiende un cliente a la vez; la creación de un
 * hilo por cliente se añade en la etapa de concurrencia.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "servidor.h"

/* Atiende todas las consultas de una conexión hasta TERMINAR, EOF o error.
 * El descriptor lo cierra quien llama. */
static void atender(int fd, const char *ruta) {
    struct solicitud sol;
    struct resultado res;
    int r;

    /* Cada vuelta atiende una consulta; recv() se bloquea mientras el
     * cliente no envía nada. */
    while ((r = recibir_todo(fd, &sol, sizeof sol)) == 1) {
        if (sol.tipo == TERMINAR) {
            printf("Orden de terminación recibida (fd %d).\n", fd);
            break;
        }

        printf("Consulta: entidad='%s' fecha='%s' municipio='%s'\n",
               sol.entidad, sol.fecha, sol.municipio);

        int fallo = buscar(ruta, &sol, &res) == -1;

        if (fallo)
            perror(ruta);

        if (responder(fd, &res, fallo) != 1) {
            fprintf(stderr, "No se pudo enviar la respuesta (fd %d).\n", fd);
            break;
        }
    }

    if (r == 0) /* recv() == 0: el cliente cerró la conexión */
        printf("Cliente desconectado (fd %d).\n", fd);
    else if (r == -1)
        perror("recv");
}

/* Convierte el argumento de puerto y valida el rango 1-65535 */
static int leer_puerto(const char *texto, int *puerto) {
    char *fin;
    long valor;

    errno = 0;
    valor = strtol(texto, &fin, 10);

    if (errno != 0 || *texto == '\0' || *fin != '\0' || valor < 1 || valor > 65535)
        return -1;

    *puerto = (int)valor;
    return 0;
}

int main(int argc, char *argv[]) {
    int puerto = PUERTO_DEFAULT;
    const char *ruta = RUTA_CSV;
    int fd_escucha;
    int uno = 1;
    struct sockaddr_in direccion;

    if (argc > 3 || (argc > 1 && leer_puerto(argv[1], &puerto) == -1)) {
        fprintf(stderr, "Uso: %s [puerto] [ruta_csv]\n", argv[0]);
        return 1;
    }
    if (argc > 2)
        ruta = argv[2];

    /* Se falla rápido si el dataset no está o no se puede leer */
    if (access(ruta, R_OK) == -1) {
        perror(ruta);
        return 1;
    }
    if (instalar_senales() == -1) {
        perror("sigaction");
        return 1;
    }

    /* socket() devuelve un descriptor, igual que open(): -1 indica error */
    fd_escucha = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_escucha == -1) {
        perror("socket");
        return 1;
    }

    /* Permite reiniciar el servidor en el mismo puerto sin esperar a que
     * el kernel libere las conexiones en TIME_WAIT */
    if (setsockopt(fd_escucha, SOL_SOCKET, SO_REUSEADDR, &uno, sizeof uno) == -1) {
        perror("setsockopt");
        close(fd_escucha);
        return 1;
    }

    /* INADDR_ANY (0.0.0.0) escucha en todas las interfaces. Con
     * INADDR_LOOPBACK (127.0.0.1) solo se admitirían conexiones locales,
     * lo que incumpliría el requisito de dos computadores. */
    memset(&direccion, 0, sizeof direccion);
    direccion.sin_family = AF_INET;
    direccion.sin_addr.s_addr = htonl(INADDR_ANY);
    direccion.sin_port = htons((uint16_t)puerto);

    if (bind(fd_escucha, (struct sockaddr *)&direccion, sizeof direccion) == -1) {
        perror("bind");
        close(fd_escucha);
        return 1;
    }

    /* Cola de conexiones pendientes mientras el servidor las acepta */
    if (listen(fd_escucha, 16) == -1) {
        perror("listen");
        close(fd_escucha);
        return 1;
    }

    printf("Servidor TCP listo (PID %d) en 0.0.0.0:%d. CSV: %s\n",
           getpid(), puerto, ruta);
    printf("Esperando clientes...\n");

    while (!terminar) {
        /* accept() se bloquea hasta que llegue una conexión y devuelve un
         * descriptor NUEVO para hablar con ese cliente; fd_escucha sigue
         * libre para aceptar a los demás. */
        int fd_cliente = accept(fd_escucha, NULL, NULL);

        if (fd_cliente == -1) {
            if (errno == EINTR || errno == ECONNABORTED)
                continue;

            perror("accept");
            continue; /* un error de una conexión no detiene el servidor */
        }

        printf("Cliente conectado (fd %d).\n", fd_cliente);
        atender(fd_cliente, ruta);
        close(fd_cliente);
    }

    close(fd_escucha);
    printf("Servidor terminado.\n");
    return 0;
}
