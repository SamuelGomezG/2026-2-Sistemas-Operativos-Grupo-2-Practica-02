/*
 * cliente.h - Interfaz de línea de comandos del cliente TCP:
 * menú, lectura de criterios, impresión de resultados y recepción de una
 * respuesta completa.
 */
#ifndef CLIENTE_H
#define CLIENTE_H

#include <stdio.h>
#include <string.h>

#include "comun.h"

/* Muestra un mensaje y lee una línea del teclado sin el salto de línea.
 * Devuelve 1 si la copió entera en `destino`, 0 si no cabe (no se trunca en
 * silencio) y -1 si se acabó la entrada (Ctrl+D). Con 0 y -1, `destino`
 * queda vacío. */
static inline int leer_texto(const char *mensaje, char *destino, size_t tam)
{
    char buf[64];
    int sobrante = 0;

    destino[0] = '\0';
    printf("%s", mensaje);
    fflush(stdout);
    if (fgets(buf, sizeof buf, stdin) == NULL)
        return -1;

    /* Sin '\n', puede quedar resto de la línea: se consume ahora para que no
     * se tome como respuesta a la pregunta siguiente */
    if (strchr(buf, '\n') == NULL) {
        int c;

        while ((c = getchar()) != '\n' && c != EOF)
            sobrante = 1;
    }

    buf[strcspn(buf, "\r\n")] = '\0';
    if (sobrante || strlen(buf) >= tam)
        return 0;

    snprintf(destino, tam, "%s", buf);
    return 1;
}

/* Muestra el menú hasta que el usuario elija una opción válida y devuelve
 * CONSULTA o TERMINAR. Si se cierra la entrada estándar (Ctrl+D) se toma
 * como "terminar". */
static inline int leer_tipo(void)
{
    char opcion[8];

    while (1) {
        printf("\n=== Tasas de interés activas por tipo de crédito ===\n"
               "1. Consultar registros\n"
               "2. Terminar la conexión y salir\n");

        leer_texto("Opción: ", opcion, sizeof opcion);

        /* Se revisa primero el fin de entrada: una "1" sin salto de línea
         * final también deja la entrada en EOF y debe terminar */
        if (strcmp(opcion, "2") == 0 || feof(stdin))
            return TERMINAR;

        /* Se compara la línea completa: "25" o "1abc" no son opciones */
        if (strcmp(opcion, "1") == 0)
            return CONSULTA;

        printf("Opción inválida.\n");
    }
}

/* Pide UN criterio y repite la pregunta mientras no quepa en el campo.
 * Devuelve 1, o -1 si se acabó la entrada. */
static inline int pedir_criterio(const char *mensaje, char *destino)
{
    int r;

    while ((r = leer_texto(mensaje, destino, MAX_CAMPO)) == 0)
        printf("Demasiado largo (máximo %d bytes).\n", MAX_CAMPO - 1);

    return r;
}

/* Pide los criterios de búsqueda y los guarda en `sol`.
 * Un criterio vacío significa "cualquiera". Devuelve 1, o -1 si se acabó la
 * entrada antes de completarlos. */
static inline int leer_criterios(struct solicitud *sol)
{
    printf("Deje un criterio vacío para no filtrar por él.\n");

    if (pedir_criterio("Código de entidad (ej. 7 = Bancolombia): ", sol->entidad) == -1 ||
        pedir_criterio("Fecha de corte (dd/mm/aaaa): ", sol->fecha) == -1 ||
        pedir_criterio("Código de municipio (ej. 11001 = Bogotá): ", sol->municipio) == -1)
        return -1;

    return 1;
}

/* Devuelve una solicitud COMPLETA y lista para enviar. Se inicializa a cero
 * para que, cuando el usuario elige TERMINAR, los criterios queden vacíos y
 * no viaje basura del stack dentro de la struct de 52 bytes. */
static inline struct solicitud leer_solicitud(void)
{
    struct solicitud sol = { 0 };

    sol.tipo = leer_tipo();

    /* Un Ctrl+D a mitad de los criterios significa salir: enviar la consulta
     * a medias filtraría menos de lo que el usuario quería */
    if (sol.tipo == CONSULTA && leer_criterios(&sol) == -1)
        sol = (struct solicitud){ .tipo = TERMINAR };

    return sol;
}

/* Columnas del CSV que se muestran de cada registro, con su etiqueta */
static const struct {
    int columna;
    const char *nombre;
} campos_registro[] = {
    { 3, "Entidad" },          { COL_FECHA, "Fecha de corte" }, { COL_MUNICIPIO, "Municipio" },
    { 8, "Tipo de crédito" },  { 10, "Producto" },              { 11, "Plazo" },
    { 12, "Tasa efectiva %" }, { 14, "Monto" },                 { 15, "Créditos" },
};

/* Muestra solo 9 de las 23 columnas: las que identifican al registro y
 * permiten comprobar la búsqueda (entidad, fecha, municipio, producto, tasa,
 * monto...). Imprimir la línea CSV cruda sería ilegible por las comillas y
 * las comas internas, así que se extraen con campo() campo por campo. */
static inline void imprimir_registro(int numero, const char *linea)
{
    char valor[128];

    printf("\n--- Registro %d ---\n", numero);

    for (size_t i = 0; i < sizeof campos_registro / sizeof campos_registro[0]; i++) {
        campo(linea, campos_registro[i].columna, valor, sizeof valor);
        printf("  %s: %s\n", campos_registro[i].nombre, valor);
    }
}

/* Cierra la consulta distinguiendo DOS cifras que no siempre coinciden:
 * `total` es TODAS las coincidencias del CSV y `mostrados` solo las
 * MAX_RESULTADOS que el servidor envió. Con total 0 se informa de forma
 * explícita, que es un requisito de la práctica. */
static inline void imprimir_fin(long total, int mostrados)
{
    if (total == 0)
        printf("\nNo se encontraron resultados.\n");
    else
        printf("\nSe muestran %d de %ld registros coincidentes.\n", mostrados, total);
}

/* Recibe e imprime una respuesta completa: varios REGISTRO y luego FIN, o un
 * único ERROR. La conexión sigue abierta en todos los casos.
 * Devuelve 1 si la consulta terminó bien, 0 si el servidor informó un error
 * recuperable y -1 si la conexión falló. */
static inline int recibir_respuesta(int fd)
{
    struct respuesta resp;
    int mostrados = 0;
    int r;

    /* El fin de la respuesta es el mensaje FIN (o ERROR), nunca el cierre
     * de la conexión: por eso se sigue usando el mismo socket. */
    while ((r = recibir_todo(fd, &resp, sizeof resp)) == 1 && resp.tipo == REGISTRO) {
        resp.linea[MAX_LINEA - 1] = '\0'; /* llega por la red: se asegura el fin */
        imprimir_registro(++mostrados, resp.linea);
    }

    if (r != 1) {
        fprintf(stderr, "El servidor terminó inesperadamente.\n");
        return -1;
    }
    if (resp.tipo == ERROR) {
        fprintf(stderr, "El servidor no pudo leer el archivo CSV.\n");
        return 0;
    }
    if (resp.tipo != FIN) {
        fprintf(stderr, "Respuesta inesperada del servidor.\n");
        return -1;
    }

    imprimir_fin(resp.total, mostrados);
    return 1;
}

#endif
