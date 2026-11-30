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
#include <signal.h>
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
 * El descriptor y los datos son propiedad de este hilo: al salir los libera.
 * Nace con SIGINT/SIGTERM bloqueadas: la máscara de señales se hereda en
 * pthread_create() (ver main), así que un Ctrl+C solo puede interrumpir el
 * accept() del hilo principal y nunca el recv() de este hilo. */
static void *atender_cliente(void *arg) {
    struct datos_cliente *datos = arg;
    int fd = datos->fd;
    const char *ruta = datos->ruta;
    struct solicitud sol;
    struct resultado res; /* automática: cada hilo tiene la suya en su pila */
    int r;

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
    else if (r == -1 && !terminar) /* recibir_todo() ya diagnosticó el error */
        printf("Cliente (fd %d) desconectado por error de red.\n", fd);

    /* Salida ÚNICA de la conexión: este hilo es el dueño del descriptor y
     * del argumento reservado con malloc. El principal pudo hacer detach
     * precisamente porque ya no necesita ninguno de los dos; por eso los
     * libera aquí y no en main. Los tres tipos de desconexión convergen aquí. */
    cerrar(fd);
    free(datos);
    return NULL;
}

int main(int argc, char *argv[]) {
    int puerto = PUERTO_DEFAULT;
    const char *ruta = RUTA_CSV;
    int fd_escucha;
    int uno = 1;
    struct sockaddr_in direccion;
    sigset_t senales;

    /* Una señal dirigida al PROCESO (Ctrl+C, kill) se entrega a CUALQUIER
     * hilo que no la tenga bloqueada, no necesariamente al principal. Si
     * cayera en un hilo de atención dormido en recv(), el accept() del
     * principal NO recibiría EINTR y el servidor parecería colgado hasta el
     * siguiente cliente. La máscara de señales se HEREDA en pthread_create():
     * por eso se bloquea aquí, antes de crear cada hilo, y se desbloquea en
     * main enseguida, de modo que solo el principal pueda recibir la señal
     * mientras está en accept(). Bloquear dentro del propio hilo deja una
     * ventana entre su nacimiento y esa llamada; este orden la elimina. */
    sigemptyset(&senales);
    sigaddset(&senales, SIGINT);
    sigaddset(&senales, SIGTERM);

    /* parsear_puerto() está en comun.h: es el MISMO criterio que usa el
     * cliente. El || cortocircuita: si no hay argumento, puerto conserva
     * PUERTO_DEFAULT y no se llama al validador. */
    if (argc > 3 || (argc > 1 && (puerto = parsear_puerto(argv[1])) == -1)) {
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

    /* AF_INET + SOCK_STREAM = TCP sobre IPv4. htonl()/htons() convierten la
     * dirección y el puerto al ORDEN DE BYTES DE LA RED (big-endian), que es
     * el que espera el kernel y el que usará el cliente al conectar; en un
     * x86 little-endian olvidarlos dejaría el puerto con los bytes invertidos
     * y bind() escucharía en otro puerto. */
    /* INADDR_ANY (0.0.0.0) escucha en todas las interfaces. Con
     * INADDR_LOOPBACK (127.0.0.1) solo se admitirían conexiones locales,
     * lo que incumpliría el requisito de dos computadores. */
    memset(&direccion, 0, sizeof direccion);
    direccion.sin_family = AF_INET;
    direccion.sin_addr.s_addr = htonl(INADDR_ANY);
    direccion.sin_port = htons((uint16_t)puerto);

    /* bind() ASOCIA el socket ya creado con esta dirección y puerto locales:
     * es lo que da al servidor un punto de conexión conocido al que pueden
     * dirigirse los clientes. Falla (por ejemplo) si el puerto está ocupado. */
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

    /* Cada EINTR de accept() vuelve aquí: la bandera `terminar` la puso el
     * manejador de SIGINT/SIGTERM, así que el servidor sale de forma ordenada
     * en vez de seguir esperando conexiones. */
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

        /* Sin esto, un cliente que pierde la red dejaría su hilo en recv()
         * para siempre. Si falla se atiende igual: solo se pierde la
         * detección de ese caso. */
        if (activar_keepalive(fd_cliente) == -1)
            perror("setsockopt (keepalive)");

        struct datos_cliente *datos = malloc(sizeof *datos);
        if (datos == NULL) {
            perror("malloc");
            cerrar(fd_cliente);
            continue;
        }
        datos->fd = fd_cliente;
        datos->ruta = ruta;

        pthread_t hilo;
        int rc_bloqueo, rc, rc_desbloqueo;

        /* Se bloquea ANTES de crear el hilo, NO dentro de él: la máscara de
         * señales se copia en pthread_create(), así el hilo nace ya con
         * SIGINT/SIGTERM bloqueadas y no existe la ventana en la que un
         * Ctrl+C pudiera desviarse a su recv(). El desbloqueo se hace antes
         * de CUALQUIER rama (incluso si pthread_create falla) para no dejar
         * al principal sin poder recibir señales. pthread_sigmask devuelve el
         * código de error directamente, no usa errno, igual que pthread_create
         * y pthread_detach. */
        rc_bloqueo = pthread_sigmask(SIG_BLOCK, &senales, NULL);
        if (rc_bloqueo != 0) {
            fprintf(stderr, "pthread_sigmask(SIG_BLOCK): %s\n", strerror(rc_bloqueo));
            cerrar(fd_cliente);
            free(datos);
            continue;
        }

        rc = pthread_create(&hilo, NULL, atender_cliente, datos);
        rc_desbloqueo = pthread_sigmask(SIG_UNBLOCK, &senales, NULL);

        if (rc != 0) { /* pthread_create devuelve el código, no usa errno */
            fprintf(stderr, "pthread_create: %s\n", strerror(rc));
            cerrar(fd_cliente);
            free(datos);
        }
        if (rc_desbloqueo != 0) {
            /* Sin el desbloqueo el principal ya no recibiría Ctrl+C: se
             * considera fatal y se sale ordenadamente del ciclo. */
            fprintf(stderr, "pthread_sigmask(SIG_UNBLOCK): %s\n", strerror(rc_desbloqueo));
            break;
        }
        if (rc != 0)
            continue;

        /* detach: el kernel libera pila y estado al terminar el hilo, y el
         * principal no necesita guardar pthread_t ni hacer join. Hacer join
         * aquí bloquearía accept() y un cliente lento frenaría a los demás.
         * Si detach llegara a fallar, el hilo quedaría joinable y el kernel
         * reclamaría sus recursos al salir el proceso; con un pthread_t
         * válido no ocurre. */
        rc = pthread_detach(hilo);
        if (rc != 0)
            fprintf(stderr, "pthread_detach: %s\n", strerror(rc));
    }

    /* Cerrar el socket de ESCUCHA no es lo mismo que cerrar el de un cliente:
     * aquí ya no se aceptarán conexiones nuevas y el servidor termina; el
     * cierre de cada fd_cliente, en cambio, solo cerró una conversación y por
     * eso NUNCA detuvo al servidor. */
    cerrar(fd_escucha);
    printf("Servidor terminado.\n");
    return 0;
}
