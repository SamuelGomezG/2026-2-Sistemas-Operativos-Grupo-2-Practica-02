/*
 * servidor.c - Servidor TCP concurrente que atiende consultas sobre el CSV.
 * Uso: ./servidor [puerto] [ruta_csv]
 *
 * El hilo principal solo acepta conexiones; cada cliente es atendido por un
 * hilo independiente y desvinculado, de modo que accept() vuelve enseguida.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "servidor.h"

/* Datos que recibe cada hilo de atención. Se reserva con malloc() para que
 * el siguiente accept() no sobrescriba el descriptor antes de que el hilo
 * lo lea (pasar &fd_cliente sería una condición de carrera clásica). */
struct datos_cliente {
    int fd;
    const char *ruta;
};

/* Atiende todas las consultas de una conexión hasta TERMINAR, EOF o error.
 * El descriptor y los datos son propiedad de este hilo: al salir los libera. */
static void *atender_cliente(void *arg) {
    struct datos_cliente *datos = arg;
    int fd = datos->fd;
    const char *ruta = datos->ruta;
    struct solicitud sol;
    struct resultado res; /* automática: cada hilo tiene la suya en su pila */
    int r;
    sigset_t bloqueadas;

    /* Las señales de terminación se atienden en el hilo principal. Si no se
     * bloquearan aquí, el kernel podría entregarlas a un hilo dormido en
     * recv() y accept() no despertaría con EINTR: Ctrl+C no detendría el
     * servidor mientras hubiera clientes conectados. */
    sigemptyset(&bloqueadas);
    sigaddset(&bloqueadas, SIGINT);
    sigaddset(&bloqueadas, SIGTERM);
    int rc = pthread_sigmask(SIG_BLOCK, &bloqueadas, NULL);
    if (rc != 0)
        fprintf(stderr, "pthread_sigmask: %s\n", strerror(rc));

    /* Cada vuelta atiende una consulta; recv() se bloquea mientras este
     * cliente no envía nada, sin consumir CPU ni afectar a los demás. */
    while ((r = recibir_todo(fd, &sol, sizeof sol)) == 1) {
        if (sol.tipo == TERMINAR) { /* desconexión normal */
            printf("Orden de terminación recibida (fd %d).\n", fd);
            break;
        }

        printf("Consulta: entidad='%s' fecha='%s' municipio='%s'\n",
               sol.entidad, sol.fecha, sol.municipio);

        int fallo = buscar(ruta, &sol, &res) == -1;

        if (terminar) /* la búsqueda se interrumpió por una señal */
            break;

        if (fallo)
            perror(ruta);

        /* Si el envío falla, el cliente ya no está: termina solo este hilo */
        if (responder(fd, &res, fallo) != 1) {
            fprintf(stderr, "No se pudo enviar la respuesta (fd %d).\n", fd);
            break;
        }
    }

    if (r == 0) /* desconexión remota: el cliente hizo close() */
        printf("Cliente desconectado (fd %d).\n", fd);
    else if (r == -1) { /* desconexión inesperada o error de red */
        if (!terminar)
            perror("recv");
    }

    cerrar(fd);
    free(datos);
    return NULL;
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
        cerrar(fd_escucha);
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
        cerrar(fd_escucha);
        return 1;
    }

    /* Cola de conexiones pendientes mientras el servidor las acepta */
    if (listen(fd_escucha, 16) == -1) {
        perror("listen");
        cerrar(fd_escucha);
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

        struct datos_cliente *datos = malloc(sizeof *datos);
        if (datos == NULL) {
            perror("malloc");
            cerrar(fd_cliente);
            continue;
        }
        datos->fd = fd_cliente;
        datos->ruta = ruta;

        pthread_t hilo;
        int rc = pthread_create(&hilo, NULL, atender_cliente, datos);
        if (rc != 0) { /* pthread_create devuelve el código, no usa errno */
            fprintf(stderr, "pthread_create: %s\n", strerror(rc));
            cerrar(fd_cliente);
            free(datos);
            continue;
        }

        /* detach: el kernel libera pila y estado al terminar el hilo, y el
         * principal no necesita guardar pthread_t ni hacer join. Hacer join
         * aquí bloquearía accept() y un cliente lento frenaría a los demás. */
        rc = pthread_detach(hilo);
        if (rc != 0)
            fprintf(stderr, "pthread_detach: %s\n", strerror(rc));
    }

    cerrar(fd_escucha);
    printf("Servidor terminado.\n");
    return 0;
}
