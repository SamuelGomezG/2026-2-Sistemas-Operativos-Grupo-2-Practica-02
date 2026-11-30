# Plan de implementación — Práctica 2
## Sockets, hilos y comunicación cliente-servidor en Linux

> **Documento de diseño, actualizado para coincidir con el código implementado.** Nació como plan previo; ahora describe las decisiones vigentes. Si algo difiere, mandan el código y el `LEEME.md`, que además registra qué pruebas se han ejecutado y cuáles siguen pendientes.
>
> Fuentes verificadas: `practica02/practica2.pdf` (6 páginas, leído íntegramente), `practica01/practica1.pdf`, el código y el `LEEME.md` de `practica01/`, el CSV real, el estado actual de `practica02/` y los ejemplos de `leibniz/`.

### Convención de marcadores

Para distinguir con claridad el origen de cada afirmación (según se exige en la sección 9 del encargo):

| Marca | Significado |
|---|---|
| **[PDF]** | Requisito explícito de `practica2.pdf` (o condición de entrega/sustentación/evaluación). |
| **[Diseño]** | Decisión que se propone para satisfacer un requisito. Es una sola opción razonable, justificada; **no** se presentan arquitecturas alternativas entre las que elegir. |
| **[Recomendación]** | Ayuda adicional para pruebas, observación o sustentación. **No** es obligatoria y no debe tratarse como requisito. |

---

## 1. Resumen de la solución propuesta

**[Diseño]** Dos ejecutables independientes en C sobre Linux, compilados con `gcc` y un `Makefile`:

- **`servidor`**: hilo principal que crea un socket TCP IPv4, lo asocia a todas las interfaces (`INADDR_ANY`) y a un puerto, lo pone en escucha y queda en un ciclo `accept()`. Por cada cliente aceptado crea **un hilo POSIX independiente** con `pthread_create()` y lo **desvincula** con `pthread_detach()`, de modo que vuelve inmediatamente a `accept()` sin esperar a nadie.
- **`cliente`**: resuelve la IP o el nombre del servidor y el puerto (argumentos o entrada del usuario), se conecta con `connect()` y presenta un menú de línea de comandos que permite **varias consultas sobre la misma conexión** y una terminación controlada.

Sobre el cable circulan **mensajes binarios de tamaño fijo** (las mismas `struct solicitud` y `struct respuesta` de la práctica 1). Como TCP es un flujo de bytes, dos auxiliares mínimos —`enviar_todo()` y `recibir_todo()`— garantizan que cada mensaje se transmita y se reciba **completo**, reintentando envíos y recepciones parciales. El fin de cada respuesta lo marca un mensaje `FIN` (o `ERROR`), no el cierre de la conexión, porque la conexión se reutiliza.

Cada hilo **abre su propia lectura del CSV** con `fopen()` por consulta y lo recorre línea a línea con `getline()`. Así cada hilo tiene su propio descriptor, su propio cursor y su propio buffer: **el archivo no se carga en memoria y no hace falta ningún mutex para el CSV**. Los resultados (máximo 20 registros) se acumulan en una variable **automática, privada del hilo**, y se envían al cliente.

Decisiones que concentran el valor pedagógico y que se justifican en las secciones siguientes: `INADDR_ANY` en lugar de `127.0.0.1` (para admitir dos computadores), `pthread_detach()` en lugar de `pthread_join()` (para no complicar el ciclo de aceptación), `fopen()` por hilo y por consulta en lugar de un `FILE*` compartido (para no introducir sincronización innecesaria), e **ignorar `SIGPIPE`** (para que la desconexión abrupta de un cliente nunca mate al servidor).

Además, **keepalive TCP** detecta pares que pierden la red, y el **apagado es ordenado**: una lista de clientes activos (con mutex y variable de condición) permite cortar sus sockets y esperar a que cada hilo libere lo suyo.

---

## 2. Análisis de requisitos

### 2.1 Requisitos funcionales **[PDF]** (§4, §5, §6)

1. Al menos **dos criterios de búsqueda** relevantes para el dataset (se conservan tres: entidad, fecha, municipio).
2. Establecer una **conexión TCP** entre cliente y servidor.
3. Enviar una **solicitud de consulta** con sus parámetros.
4. Mostrar **uno o varios registros** coincidentes en el cliente.
5. **Informar explícitamente** cuando no hay coincidencias.
6. Permitir **varias consultas en una misma conexión**.
7. **Finalizar la conexión de forma controlada** desde el cliente.
8. Cliente y servidor en **dos computadores diferentes** conectados por red IP; no basta `localhost` (§2, fig. 1).
9. El servidor **sigue aceptando** mientras atiende clientes; la desconexión de uno no afecta a los demás ni detiene al servidor (§2, §6.2).
10. **Protocolo** que distinga consulta, parámetros, respuesta, registros, ausencia de resultados y orden de terminación, y que **no asuma que un `send()` equivale a un `recv()`** (§5.1).
11. Comprobar valores de retorno de conexión, envío, recepción y cierre; manejar errores de red **sin terminar el servidor** (§5.1, §9).
12. Un **hilo por cliente** con `pthread_create()`; el descriptor del cliente se cierra al terminar; recursos liberados con `pthread_join()` o `pthread_detach()` (§6.1).
13. Tres formas de desconexión: **normal** (orden de terminación), **remota** (`recv()` devuelve 0) e **inesperada/error** (§6.2).

### 2.2 Requisitos técnicos **[PDF]** (§7, §9, §10)

- C en Linux; `gcc`; `Makefile`; **cliente y servidor como ejecutables separados**; servidor **enlazado con hilos POSIX**.
- Sockets TCP sobre IPv4 o IPv6; llamadas `socket()`, `bind()`, `listen()`, `accept()`, `connect()`, `send()`/`recv()` (o `read()`/`write()`), `close()`.
- **El CSV completo permanece en disco**; prohibido cargarlo íntegramente en memoria. Búsqueda secuencial permitida explícitamente. Si varios hilos acceden a recursos compartidos **modificables**, debe garantizarse su uso correcto (§7).
- **Memoria dinámica** cuando sea necesaria, con **todo bloque liberado** (§7).
- El archivo debe ser **suficientemente grande** para que sea observable la diferencia entre datos en disco y datos residentes en memoria (§7).
- Sin dependencias externas ni bibliotecas adicionales (restricción del encargo, coherente con §9).

### 2.3 Condiciones de entrega **[PDF]** (§10) y evaluación

Carpeta del grupo con: código fuente completo de cliente y servidor; servidor concurrente con hilos; `Makefile`; **`LEEME.md`** (dataset; compilación y ejecución; dirección y puerto; protocolo; creación/finalización de hilos; desconexiones y errores; **al menos dos observaciones concretas** con herramientas de Linux); **repositorio Git con historial de desarrollo**.

Evaluación: arquitectura y sockets 15 %, hilos 15 %, desconexiones/errores/recursos 10 %, llamadas al sistema y herramientas 10 %, funcionamiento y calidad 10 %, **sustentación individual 40 %**. Criterio fundamental: *«una solución que produzca la salida correcta pero cuyo funcionamiento, sockets, hilos, llamadas al sistema o manejo de conexiones no puedan ser explicados por el estudiante podrá considerarse insuficiente»* (§ Evaluación).

**Sustentación presencial** [PDF]: cualquier integrante puede ser elegido para ejecutar, explicar o **modificar** la solución; se puede pedir ejecutar en dos computadores, mostrar los hilos, mostrar cuándo y por qué `accept()`/`recv()` bloquean, desconectar abruptamente un cliente y demostrar que el servidor sigue, explicar la detección de la desconexión y **modificar un parámetro o condición del protocolo**.

**Uso de IA** [PDF]: permitido como apoyo; cada integrante debe comprender y poder modificar todo el código; el **uso significativo debe declararse brevemente en el `LEEME.md`**.

### 2.4 Aspectos que el grupo debe poder explicar **[PDF]** (§5.2, §6.2)

`socket/bind/listen/accept/connect`; socket ↔ descriptor de archivo; por qué `accept()` bloquea; qué pasa si `recv()` corre sin datos; por qué `recv()` devuelve menos bytes; por qué un hilo por cliente; qué comparten y qué es propio de cada hilo; qué ocurre si un cliente queda conectado sin enviar; cómo se detecta el cierre normal; diferencia entre cerrar el socket de un cliente y el de escucha; problemas de concurrencia si se modificara información compartida; `pthread_join()` vs `pthread_detach()`.

---

## 3. Inspección previa a la implementación

> Las secciones 3.1 a 3.4 registran el punto de partida.

### 3.1 `practica01/`: organización, estilo y convenciones

Contenido verificado: `.git/`, `.gitignore`, `LEEME.md`, `Makefile`, `practica1.pdf`, `comun.h`, `cliente.h`, `servidor.h`, `servidor_fifo.c`, `cliente_fifo.c`, `servidor_shm.c`, `cliente_shm.c` y el CSV. Hay 9 commits (`git log`), el último `d68152d`. El repositorio Git **vive dentro de `practica01/`**; la raíz del workspace no es un repositorio.

Convenciones que conviene conservar por continuidad **[Diseño]**:

- **`gcc` + `Makefile`** con `CC`, `CFLAGS = -Wall -Wextra -O2`, reglas por patrón (`servidor_%: servidor_%.c ...`), objetivos `all`/`clean` y `.PHONY`. En práctica 1 se usaba `LDLIBS = -lrt -pthread` (por `shm_open`); aquí **`-lrt` ya no es necesario**.
- **Lógica compartida en cabezales con guardas de inclusión** (`#ifndef COMUN_H ...`) y funciones `static inline`: `comun.h` (protocolo, `campo()`, `leer_todo()`), `cliente.h` (menú, impresión), `servidor.h` (`coincide()`, `buscar()`, señales).
- **Comentarios en español que explican el *qué* y el *por qué***, no la instrucción obvia (p. ej. en `servidor.h` se explica por qué no se usa `SA_RESTART` y por qué se ignora `SIGPIPE`). Es exactamente el estándar pedagógico que pide este encargo.
- **Errores con `perror`**, mensajes con PID (`printf("... (PID %d)", getpid())`), `access(ruta, R_OK)` al arrancar, `Ctrl+C` como salida ordenada.
- **Nombres**: `servidor_*` / `cliente_*`; `struct solicitud`, `struct resultado`, `struct respuesta`; `enum { CONSULTA, TERMINAR }`, `enum { REGISTRO, FIN, ERROR }`; constantes `MAX_LINEA`, `MAX_RESULTADOS`, `MAX_CAMPO`, `COL_*`, `RUTA_CSV`.
- **Reutilización directa**: la interfaz de usuario (`cliente.h`) y la búsqueda (`servidor.h`) son independientes del mecanismo de transporte (FIFO/SHM); por eso son recuperables tal cual para TCP. Es la mayor continuidad disponible.

### 3.2 El CSV real (verificado, no supuesto)

Ruta: `practica01/Tasas_de_interés_activas_por_tipo_de_crédito_–_Últimos_dos_meses_20261009_part_000.csv`.

| Propiedad | Valor comprobado |
|---|---|
| Tamaño | **536 871 155 bytes** ≈ 512 MiB ≈ 537 MB (decimal). Coincide con el `LEEME.md` de práctica 1. |
| Líneas | **1 604 011** = 1 encabezado + **1 604 010 registros**. Coincide con el `LEEME.md`. |
| Columnas | **23** (verificadas en el encabezado y con `NF=23`). |
| Longitud máxima de línea | **456 bytes** → `MAX_LINEA 512` es holgado y correcto. |
| Codificación / saltos | **UTF-8**, saltos **LF** (sin CRLF); el nombre del archivo tiene acentos y un guion `–` (en-dash). |
| Formato de campos | **Todos entre comillas dobles**, separados por coma; hay **comas dentro de valores** (`"500,000,000"`). Por eso un `strtok`/`split` por coma es incorrecto y se conserva `campo()`, que lleva `en_comillas`. |
| Saltos de línea embebidos | **No**: 1 604 011 líneas físicas = 1 604 010 registros + cabecera. Confirma que leer con `getline()` **línea a línea** es válido. |

Encabezado (índices base 0, tal como los usa `comun.h`):

| # | Columna | # | Columna | # | Columna |
|---|---|---|---|---|---|
| 0 | `Tipo_Entidad` | 8 | `Tipo_de_crédito` | 16 | `Grupo_Etnico` |
| 1 | `Nombre_Tipo_Entidad` | 9 | `Tipo_de_garantía` | 17 | `Antiguedad_de_la_empresa` |
| 2 | **`Codigo_Entidad`** | 10 | `Producto de crédito` | 18 | `Tipo_de_Tasa` |
| 3 | `Nombre_Entidad` | 11 | `Plazo de crédito` | 19 | `Rango_monto_desembolsado` |
| 4 | **`Fecha_Corte`** | 12 | `Tasa_efectiva_promedio_ponderada` | 20 | `Clase_deudor` |
| 5 | `Tipo_de_persona` | 13 | `margen_adicional` | 21 | `Codigo_CIIU` |
| 6 | `Sexo` | 14 | `Montos_desembolsados` | 22 | **`Codigo_Municipio`** |
| 7 | `Tamaño_de_empresa` | 15 | `Numero_de_creditos_desembolsados` | | |

Valores de muestra: `Codigo_Entidad` = `"1"`, `"7"`, `"60"`; `Fecha_Corte` = `"31/07/2026"`, `"25/09/2026"`, `"14/08/2026"` (dd/mm/aaaa); `Codigo_Municipio` = `"76001"`, `"85125"`, `"23001"` (y `11001` = Bogotá según el `LEEME.md`). Criterios cortos → `MAX_CAMPO 16` basta; `leer_texto()` ya trunca con `snprintf`.

**Criterios de búsqueda (3, se reutilizan)** [PDF §4 exige ≥ 2]: `Codigo_Entidad` (col 2), `Fecha_Corte` (col 4), `Codigo_Municipio` (col 22), combinados con **Y**; criterio vacío = «cualquiera». Se devuelven los primeros **20** registros y el **total** de coincidencias; con total 0 se imprime «No se encontraron resultados.».

**Limitación real para la demostración «datos en disco»** [PDF §7 y encargo §3]: tras el primer recorrido secuencial, el **page cache** de Linux tiende a retener los 512 MiB completos en RAM si la máquina tiene memoria libre suficiente. Aunque el programa **nunca** reserva ni lee el dataset completo (solo una línea + el buffer de 4 KiB de `stdio`), las consultas siguientes pueden servirse desde la caché del kernel y no desde el disco. Esto **dificulta observar experimentalmente la diferencia disco/memoria** si se mide solo el tiempo de respuesta. La evidencia correcta y no engañosa se describe en §13: `VmRSS` del proceso (pocos MiB, constante), `strace -f` mostrando `openat` + miles de `read()` de 4 KiB + `close()` **en cada consulta**, y, si se dispone de root y se quiere forzar lectura física, `echo 3 > /proc/sys/vm/drop_caches` entre consultas. Se declara esta salvedad con honestidad; **no se presentan resultados inventados**.

### 3.3 `practica02/` y `leibniz/`

- Al comenzar, **`practica02/` contenía únicamente `practica2.pdf`**. El dataset no estaba en la carpeta, de ahí el enlace `datos.csv` (§16).
- **`leibniz/`** (ejemplos del curso, mismo estilo) confirma las convenciones esperadas. `pi_servidor_socket.c` usa `socket(AF_INET, SOCK_STREAM, 0)`, `SO_REUSEADDR`, `struct sockaddr_in`, `htons/htonl`, `bind`, `listen(fd, 5)`, `accept` y `read/write` sobre el descriptor; `pi_hilos_mutex.c` usa `pthread_create(&hilos[i], NULL, fn, &trabajos[i])`, `pthread_join`, `_GNU_SOURCE` + `gettid()` y explica global vs local. **Dos advertencias que se corrigen aquí**: esos ejemplos enlazan a `INADDR_LOOPBACK` (127.0.0.1, **sirve solo en localhost**) y envían `read()`/`write()` binarios sin tratar lecturas parciales de forma general. Para la práctica 2 se usa `INADDR_ANY` y bucles de envío/recepción completos.

### 3.4 Inventario de reutilización

| Componente | Origen | Adaptación necesaria **[Diseño]** |
|---|---|---|
| `struct solicitud`, `struct resultado`, `struct respuesta`, enums, `MAX_*`, `COL_*`, `RUTA_CSV` | `comun.h` | Se conservan **sin cambios de formato** (52 B y 528 B). Se añade `PUERTO_DEFAULT` y los *includes* de sockets. |
| `campo()` | `comun.h` | **Sin cambios**: ya maneja comas entre comillas y solo usa variables locales → segura entre hilos. |
| `leer_todo()` | `comun.h` | Se **generaliza** a `recibir_todo()` con `recv()` (mismo contrato 1/0/−1) y se añade su simétrico `enviar_todo()` con `send()`. En la FIFO bastaba `write()` atómico por `PIPE_BUF`; en TCP **no** existe esa garantía. |
| `coincide()`, `buscar()` | `servidor.h` | **Sin cambios de lógica**. `buscar()` ya recibe `struct resultado *` por parámetro (no global) y abre/cierra su propio `FILE*` → ideal para hilos. Solo se documenta que la `static struct resultado` de `servidor_fifo.c` **debe desaparecer**. |
| `leer_texto`, `leer_tipo`, `leer_criterios`, `leer_solicitud`, `imprimir_registro`, `imprimir_fin`, `campos_registro[]` | `cliente.h` | **Sin cambios**: el cliente es de un solo hilo. Se añade el lazo que recibe `REGISTRO` hasta `FIN`/`ERROR`. |
| `instalar_senales()`, `terminar` (`sig_atomic_t`) | `servidor.h` | Se conserva el **ignore de `SIGPIPE`** (aquí obligatorio) y, de forma menor, el manejador de `SIGINT`/`SIGTERM`. En la práctica 2 `terminar` pasó a `atomic_int`, porque lo leen varios hilos. |
| `Makefile`, `.gitignore`, estilo de comentarios, `perror` | práctica 1 / `leibniz` | `LDLIBS = -pthread` (ya sin `-lrt`); dos ejecutables; `.gitignore` con `*.csv` y los binarios. |

---

## 4. Arquitectura propuesta

**[Diseño]** Un proceso servidor con **N+1 hilos** y, en cada computador cliente, **un proceso cliente de un solo hilo**.

```
Computador SERVIDOR (proceso `servidor`, PID S)        Computador(es) CLIENTE
┌───────────────────────────────────────────────┐     ┌──────────────────────┐
│ hilo principal (TID = S)                       │     │ proceso `cliente`    │
│   socket() → setsockopt(SO_REUSEADDR)          │     │   getaddrinfo()      │
│   bind(INADDR_ANY:puerto) → listen()           │     │   socket()→connect() │
│   while(accept())  ← BLOQUEA aquí sin clientes │     │   menú / consultas   │
│        │ pthread_create() + pthread_detach()   │     └──────────┬───────────┘
│        ├── hilo cli.1 ── fd_1 ── recv()◄──────┼──── TCP ──────┘
│        ├── hilo cli.2 ── fd_2 ── recv()◄──────┼──── TCP ── cliente 2
│        └── hilo cli.N ── fd_N ...             │
│   cada hilo: fopen(CSV) propio por consulta    │
│              getline() / coincide() / enviar    │
│   CSV en disco (512 MiB), abierto por hilo     │
└───────────────────────────────────────────────┘
```

**Responsabilidades**

| Componente | Responsabilidad | Interactúa con | POSIX / biblioteca | Recursos que administra |
|---|---|---|---|---|
| Hilo principal | Crear socket de escucha, `bind`/`listen`, aceptar, registrar, crear y desvincular hilos; al apagar, cortar y esperar a los clientes | Kernel de red, hilos de atención | `socket`, `setsockopt`, `bind`, `listen`, `accept`, `pthread_create`, `pthread_detach`, `pthread_cond_wait`, `shutdown`, `close` | `fd_escucha`, un `pthread_t` por creación |
| Hilo de atención (×N) | Recibir solicitudes de **su** cliente, buscar en el CSV, responder, detectar desconexión, liberar | Su `fd_cliente`, el CSV, `comun.h`/`servidor.h` | `recv`, `send`, `fopen`, `getline`, `fclose`, `free`, `close` | Su `fd`, su `struct datos_cliente` (heap), su `struct resultado` (pila), su buffer de línea (heap) |
| Cliente | Resolver destino, conectar, menú, enviar, recibir e imprimir, terminar | Usuario, servidor | `getaddrinfo`, `socket`, `connect`, `send`, `recv`, `freeaddrinfo`, `close` | Su `fd`, la lista `addrinfo` |

**Flujo general**: (1) servidor arranca y valida que el CSV es legible; (2) queda en `accept()`; (3) cliente conecta → nace un hilo desvinculado; (4) dentro del hilo, un ciclo atiende consulta → `buscar()` → `responder()` → vuelve a `recv()`; (5) llega `TERMINAR`, `recv()==0` o error → el hilo cierra su `fd`, libera su argumento y muere; (6) el principal **nunca se enteró**: ya estaba de vuelta en `accept()`.

**Suficiencia**: no hay colas, `epoll`, pools, procesos adicionales ni índices, porque el PDF evalúa sockets, hilos y llamadas al sistema y permite expresamente la búsqueda secuencial. La única estructura compartida, la lista de clientes, existe para el apagado ordenado. **[Pedagógicamente]** hace visibles `accept()` bloqueante, `recv()` bloqueante, un descriptor por conexión, un TID por cliente y un uso real de mutex y variable de condición.

---

## 5. Diseño del protocolo TCP

### 5.1 Formato de mensajes **[Diseño]**

Se conserva el protocolo binario de tamaño fijo de la práctica 1. Ambos extremos compilan el **mismo** `comun.h`, por lo que el diseño es consistente.

| Mensaje | Sentido | Estructura (tamaño) | Contenido |
|---|---|---|---|
| `CONSULTA` | cliente → servidor | `struct solicitud` (52 B) | `tipo = CONSULTA`; `entidad[16]`, `fecha[16]`, `municipio[16]`; vacío = «cualquiera» |
| `TERMINAR` | cliente → servidor | `struct solicitud` (52 B) | `tipo = TERMINAR`; resto irrelevante |
| `REGISTRO` | servidor → cliente | `struct respuesta` (528 B) | `tipo = REGISTRO`; `linea[512]` = una línea CSV sin el salto; `total` sin uso |
| `FIN` | servidor → cliente | `struct respuesta` (528 B) | `tipo = FIN`; `total` = n.º total de coincidencias (puede ser 0) |
| `ERROR` | servidor → cliente | `struct respuesta` (528 B) | `tipo = ERROR`; el `fopen`/lectura del CSV falló |

- `struct solicitud`: `int tipo` + 3 × `char[16]` = 52 B. `struct respuesta`: `int tipo` + `long total` + `char linea[512]` = 528 B con el alineamiento habitual (idéntico al documentado en el `LEEME.md` de práctica 1).
- Los **tres criterios** viajan en la solicitud; **varios registros** viajan como **varios mensajes `REGISTRO`**; la **ausencia de resultados** es un `FIN` con `total = 0` (el cliente ya imprime «No se encontraron resultados.»); el **fin de la respuesta** es `FIN`/`ERROR`; la **orden de terminación** es `TERMINAR`.

### 5.2 Delimitación: tamaño fijo + lectura exacta **[Diseño]**

**Mecanismo elegido**: cada mensaje tiene un tamaño conocido y constante; el receptor **siempre consume exactamente ese número de bytes antes de interpretarlo**. No se usan `\n`, centinelas de texto ni prefijos de longitud. Es el más sencillo que resulta correcto para estos datos porque:

- Las líneas del CSV **no contienen saltos de línea embebidos** (verificado en §3.2), así que caben en `linea[512]` y no rompen el mensaje.
- El límite de 20 resultados acota cada respuesta a ≤ 20 × 528 B ≈ 10,5 KiB, sin streams de longitud desconocida.
- Reutiliza literalmente el contrato de `leer_todo()` que ya se domina de la práctica 1.

> **Diferencia clave frente a la FIFO** [PDF §5.1]: en la práctica 1 un `write()` de 528 B era **atómico** por ser `< PIPE_BUF` (4096 B), así que el emisor no necesitaba bucle. En TCP **no hay atomicidad**: un `send()` puede enviar 200 B y un `recv()` puede devolver 37 B, o puede juntar bytes de dos mensajes. Por eso **ambos sentidos** necesitan bucles de «exactamente N bytes».

### 5.3 Funciones auxiliares estrictamente necesarias (en `comun.h`) **[Diseño]**

Solo dos, `static inline`, compartidas por cliente y servidor:

- **`enviar_todo(fd, buf, n)`** → `1` si se enviaron los `n` bytes, `−1` si error. Lazo sobre `send(fd, …, 0)`: acumula los bytes ya enviados; si `send()` devuelve `> 0` pero `< n`, continúa con el resto; `EINTR` → reintenta; cualquier otro `−1` (en particular `EPIPE`/`ECONNRESET`) → `perror` y `−1`. Con `SIGPIPE` ignorado, ese `EPIPE` **no mata al proceso**.
- **`recibir_todo(fd, buf, n)`** → `1` completo, **`0` si el par cerró** (`recv() == 0`), `−1` si error. Lazo sobre `recv()`: acumula hasta `n`; `EINTR` → reintenta; `0` → desconexión remota; otro `−1` → `perror` y `−1`. Generaliza `leer_todo()` sin cambiar su contrato.

Con esto quedan cubiertos: **envíos parciales, recepciones parciales, delimitación, respuestas con varios registros y detección del final de respuesta**. El tamaño fijo no valida el contenido: el receptor fuerza el `'\0'` de las cadenas recibidas y el servidor cierra la conexión ante un `tipo` desconocido.

Una tercera auxiliar, **`activar_keepalive(fd)`**, la usan ambos extremos: `SO_KEEPALIVE`, `TCP_KEEPIDLE` 30 s, `TCP_KEEPINTVL` 5 s, `TCP_KEEPCNT` 3 y `TCP_USER_TIMEOUT` 45 000 ms.

### 5.4 Intercambio esperado

```
cliente                                             servidor (hilo del cliente)
  connect() ──────────────────────────────────────►  accept() → pthread_create()
  menú → enviar_todo(CONSULTA, 52 B) ─────────────►  recibir_todo(52 B) = 1
                                                       fopen(CSV) / getline() / coincide()
  recibir_todo(528 B) ◄──── REGISTRO ──────────────  enviar_todo(528 B)   (×k, k ≤ 20)
  imprimir_registro()          …                      …
  recibir_todo(528 B) ◄──── FIN(total) ────────────  enviar_todo(528 B)
  imprimir_fin(total, k)   [conexión SIGUE abierta]
  menú → enviar_todo(CONSULTA, 52 B) ─────────────►  otro ciclo (mismo fd, mismo hilo)
  menú → enviar_todo(TERMINAR, 52 B) ─────────────►  recibe TERMINAR → sale del ciclo
  close(fd)                                          close(fd), free(arg), hilo termina
```

`TERMINAR` **no genera respuesta**: el cliente cierra tras enviarlo y el hilo termina tras recibirlo. `ERROR` se emite como **único** mensaje de esa consulta y **no** cierra la conexión (el cliente puede reintentar). El fin de una respuesta es un **mensaje**, nunca el cierre del socket: así se satisfacen las consultas consecutivas [PDF §4.6].

### 5.5 Supuesto declarado (ver §16)

El formato binario supone **misma ABI en ambos computadores** (Linux x86-64, little-endian, `long` de 8 B, mismo `comun.h`). Es coherente con los ejemplos del curso (`leibniz` envía `long long`/`double` crudos). Si se exigieran arquitecturas heterogéneas haría falta serialización explícita (`htonl`, etc.), lo cual **no se evalúa y añade complejidad innecesaria**; se declara, no se oculta.

---

## 6. Diseño del servidor

**Archivo**: `servidor.c` (+ `servidor.h`, `comun.h`). **Uso**: `./servidor <puerto> [ruta_csv]`.

### 6.1 Arranque (hilo principal) **[Diseño]**

1. `access(ruta_csv, R_OK)` para fallar rápido si el CSV no está/legible (continuidad con práctica 1). **`ruta_csv`** = `argv[2]` o `RUTA_CSV`.
2. Instalar las señales: **ignorar `SIGPIPE`** y registrar el manejador de `SIGINT`/`SIGTERM` (§9.2). **[PDF §5.1, §6.2]** Sin ignorar `SIGPIPE`, un `send()` hacia un cliente que cerró abruptamente podría **terminar el proceso servidor completo**.
3. `socket(AF_INET, SOCK_STREAM, 0)` → `fd_escucha`, comprobando `−1`.
4. `setsockopt(fd_escucha, SOL_SOCKET, SO_REUSEADDR, …)`: permite reiniciar en el mismo puerto sin esperar `TIME_WAIT` (reutilizado de `leibniz`, muy útil en la sustentación, donde se rearranca varias veces). Se comprueba su retorno.
5. `struct sockaddr_in` con `sin_family = AF_INET`, **`sin_addr.s_addr = htonl(INADDR_ANY)`** y `sin_port = htons(puerto)`; `bind()`. **[Diseño clave]** `INADDR_ANY` (0.0.0.0) escucha en **todas** las interfaces; `INADDR_LOOPBACK` (usado en `leibniz`) **solo admitiría `localhost` e incumpliría** el requisito de dos computadores [PDF §2]. El puerto se valida (rango 1–65535) antes de `htons`.
6. `listen(fd_escucha, 16)`: cola de conexiones pendientes. Con hilos desvinculados el `accept()` vuelve enseguida, así que la cola rara vez se llena; un valor pequeño fijo es suficiente y más simple que gestionar `SOMAXCONN`.
7. Imprimir `PID`, IP de escucha y puerto (facilita `ps`, `ss`, `lsof` y la sustentación).

### 6.2 Ciclo de aceptación **[Diseño]**

```
mientras no se haya pedido terminar:
    fd_cliente = accept(fd_escucha, NULL, NULL)
    si fd_cliente == -1:
        si terminar → salir del ciclo          (lo provocó el apagado)
        EINTR / ECONNABORTED → continue
        otro error → perror; si es falta de recursos, sleep(1); continue
    activar_keepalive(fd_cliente)              (si falla, avisar y seguir)
    reservar struct datos_cliente { fd, ruta, sig } con malloc
    si malloc falla → perror, close(fd_cliente), continue
    bloquear SIGINT/SIGTERM
    registrar_cliente(datos)                   (antes de crear el hilo)
    rc = pthread_create(&hilo, NULL, atender_cliente, datos)
    desbloquear SIGINT/SIGTERM
    si rc != 0 → fprintf(strerror(rc)), retirar_cliente(datos), continue
    pthread_detach(hilo)                       (ver §8.1)
al salir: escucha_senal = -1; close(fd_escucha); cortar_clientes_y_esperar()
```

`accept()` con `NULL, NULL` basta: no se necesita la dirección del cliente para atenderlo (más simple; `ss` la mostrará durante la observación). **`accept()` se bloquea** aquí mientras no hay conexiones: es exactamente el fenómeno que pide explicar el PDF §5.2.

### 6.3 Hilo de atención `atender_cliente()` **[Diseño]**

Recibe `struct datos_cliente *`. Extrae `fd` y `ruta`; declara **`struct resultado res;` como variable automática (NO `static`)** y `struct solicitud sol;` también automáticas.

```
mientras (r = recibir_todo(fd, &sol, sizeof sol)) == 1:
    si sol.tipo == TERMINAR → romper (desconexión NORMAL)
    si sol.tipo != CONSULTA → romper (solicitud inválida)
    forzar '\0' en entidad, fecha y municipio
    fallo = (buscar(ruta, &sol, &res) == -1)
    si terminar → romper
    si fallo → perror(ruta)
    si responder(fd, &res, fallo) != 1 → romper (error de envío / cliente caído)
volver a recibir_todo(...)   ← BLOQUEA esperando la siguiente consulta del MISMO cliente

al salir: si terminar → "cerrada por el apagado"
          si r == 0   → "cliente desconectado" (DESCONEXIÓN REMOTA)
          si r == -1  → desconexión INESPERADA / error
retirar_cliente(datos)   (close + free, bajo el mutex)
```

- **`responder()`** (en `servidor.h`, adaptado de `servidor_fifo.c`): si `fallo`, un solo `ERROR`; si no, un `REGISTRO` por cada una de las `min(total, 20)` líneas y un `FIN` con el total. Cada mensaje sale con `enviar_todo()`. Si cualquiera falla, devuelve `0` para que el hilo termine.
- **`buscar()`** (de la práctica 1; además se detiene si `terminar` y devuelve error si no llegó al final del archivo sin haberse interrumpido): `fopen(ruta, "r")`, descarta el encabezado con el primer `getline()`, recorre con `getline()` + `coincide()`, guarda las primeras 20 líneas (quitando `\r\n` con `strcspn`), cuenta el total, `free(linea)`, `fclose()`. En memoria: **una línea + buffer de 4 KiB de `stdio`**.
- El `recv()` del comienzo de cada vuelta es el **bloqueo del hilo mientras el cliente no envía nada** [PDF §6.3]; no consume CPU y no afecta a otros hilos ni al `accept()` principal.

### 6.4 Errores que contempla

`socket/setsockopt/bind/listen/access` (fatales de arranque → salir con código 1, liberando lo abierto); `accept` (recuperables → `continue`); `malloc`/`pthread_create`/`pthread_detach` (por conexión → cerrar ese `fd` y seguir); `recv/send` y solicitud inválida (por conexión → terminar el hilo); `fopen/getline/fclose` (por consulta → `ERROR` al cliente, conexión viva); `close` (solo `perror`). Detalle y clasificación en §9.

---

## 7. Diseño del cliente

**Archivo**: `cliente.c` (+ `cliente.h`, `comun.h`). **Uso**: `./cliente <host> <puerto>`; si faltan argumentos, se piden con `leer_texto()` (el PDF admite «parámetros **o** entrada del usuario»). `host` puede ser **IP o nombre**.

**[Diseño]** Secuencia:

1. Ignorar `SIGPIPE` (simetría: si el servidor cae mientras el cliente envía, debe fallar con `EPIPE`, no morir por señal).
2. `getaddrinfo(host, puerto, &hints, &res)` con `hints.ai_family = AF_INET`, `ai_socktype = SOCK_STREAM`. **[Diseño]** Es la forma POSIX más simple de admitir **IP y nombre** y evitar la IP quemada de `leibniz`; se recorre la lista de resultados con `socket()` + `connect()` hasta que uno funcione; `ECONNREFUSED` → «El servidor no está en ejecución». `freeaddrinfo()` siempre. Tras conectar, `activar_keepalive()`. Se elige **IPv4** por continuidad con el curso (el PDF permite IPv4 o IPv6; IPv6 no aporta aquí).
3. Ciclo de menú (reutiliza `leer_solicitud()`): `enviar_todo(fd, &sol, 52 B)`; si `TERMINAR`, `break`; si no, lazo `recibir_todo(fd, &resp, 528 B)` imprimiendo cada `REGISTRO` con `imprimir_registro()` hasta `FIN`/`ERROR`; con `FIN` llama `imprimir_fin(total, mostrados)` (ya imprime «No se encontraron resultados.» si `total == 0`); con `ERROR` informa y **continúa el menú**.
4. `close(fd)` y salida controlada. Si en cualquier punto `enviar_todo`/`recibir_todo` devuelve `0` o `−1`, se informa «El servidor terminó inesperadamente» y se cierra con código 1.
5. Entrada validada: `leer_texto()` devuelve 1 (correcta), 0 (demasiado larga; descarta el resto de la línea) o -1 (fin de entrada). El menú acepta exactamente `1` o `2`; un criterio largo se vuelve a pedir; `Ctrl+D` termina sin enviar consultas a medias.

**Suficiencia**: el cliente **no crea hilos** (un proceso por usuario, un socket, una conversación); por eso **no necesita `-pthread`** aunque el `Makefile` lo enlace de forma común e inocua. Interfaz, impresión y formateo de registros se heredan intactos de `cliente.h`.

---

## 8. Diseño de concurrencia

### 8.1 Creación, ciclo de vida y finalización **[Diseño]**

- **Creación**: en el hilo principal, **inmediatamente después de cada `accept()` exitoso**. Se pasa un `struct datos_cliente` **reservado con `malloc`**, no la dirección de una variable local del ciclo: pasar `&fd_cliente` sería una **condición de carrera clásica** (el siguiente `accept()` sobrescribiría el valor antes de que el hilo lo leyera). El puntero a `argv`/`RUTA_CSV` vive toda la ejecución, así que copiarlo como `const char *` es seguro.
- **Función**: `void *atender_cliente(void *arg)` (§6.3). Procesa **todas** las consultas sucesivas de ese cliente en su propio lazo.
- **Terminación**: `TERMINAR`, `recv() == 0`, error de `recv`/`send`, solicitud inválida o apagado del servidor. El hilo termina siempre con `retirar_cliente()` (`close` + `free`) y `return NULL`.
- **Estrategia elegida: `pthread_detach()`**, aplicada en el principal justo tras `pthread_create()`. **[PDF §6.1 admite join o detach; se elige una sola]**
  - **Técnica**: con `join` el principal tendría que guardar los `pthread_t` en una lista y esperarlos; hacer `pthread_join()` dentro del ciclo de `accept()` **bloquearía la aceptación** (justo lo que el PDF prohíbe), y recoger los terminados sin bloquearse exigiría un hilo «recolector». Con `detach`, la biblioteca de hilos (NPTL/glibc) **recupera automáticamente la pila y las estructuras del hilo** al terminar y el principal solo vuelve a `accept()`. Es el mínimo correcto para un servidor que acepta indefinidamente.
  - **Pedagógica**: obliga a explicar la diferencia join/detach (exigida en §6 del encargo) y a reconocer que «no hay `pthread_join()`» **no** significa fuga de recursos.
  - Consecuencia: al apagar no se puede hacer `join`. Para no salir con hilos a medias, el principal mantiene la **lista de clientes activos** (`mutex_clientes`, `sin_clientes`): hace `shutdown()` de cada socket y espera con `pthread_cond_wait()` en un `while` hasta que la lista quede vacía. `retirar_cliente()` hace el `close()` bajo el mutex para que nunca se corte un descriptor reutilizado.

### 8.2 Información compartida vs. privada **[Diseño]** (responde a §6.2 y §4.3)

| Compartida por TODOS los hilos (segura) | Propiedad de CADA hilo (privada) |
|---|---|
| El **archivo CSV en disco** (recurso de solo lectura). | `fd_cliente` y el socket asociado. |
| `RUTA_CSV` / puntero `ruta_csv` y `PUERTO_DEFAULT`: **inmutables** tras el arranque. | `struct datos_cliente *` (heap) y su liberación. |
| Constantes y tipos del protocolo en `comun.h` (solo lectura). | `struct solicitud sol`, **`struct resultado res`** (automáticas, en **su pila**). |
| `fd_escucha` (principal y su manejador de señales). | `FILE *` propio de `fopen()`, su **cursor/offset** y su buffer de 4 KiB. |
| `terminar` (`atomic_int`), escrito por el manejador y leído por todos. | Buffer de `getline()`, liberado dentro de `buscar()`. |
| `stdout`/`stderr` (el kernel serializa las escrituras cortas). | Contador de resultados, `struct respuesta` temporal, estado del lazo. |
| **Modificable y protegida por mutex:** la lista de clientes activos. | |

> **Punto crítico de corrección respecto a la práctica 1**: `servidor_fifo.c` declaraba `static struct resultado res;`. En un servidor **monohilo** era correcto; con hilos, `static` = **una sola instancia compartida** → dos consultas simultáneas se pisarían `res.total` y `res.lineas` (condición de carrera). Aquí `res` es **automática en `atender_cliente()`**: cada hilo tiene su propia pila. Es el cambio mínimo e imprescindible.

### 8.3 Acceso concurrente al CSV (sin mutex para el archivo) **[Diseño]**

**[PDF §7]** permite «*cada hilo del servidor puede leer secuencialmente el archivo para atender una consulta*». Se adopta literalmente:

- **Cada consulta, en su hilo, hace su propio `fopen(ruta, "r")` y su propio `fclose()`**. `fopen()` crea una **descripción de archivo abierto independiente** en el kernel, con **su propio offset**. Por tanto **no existe un cursor modificable compartido** y **para el CSV no hace falta ningún mutex, semáforo ni `pread`**.
- `fopen` por consulta (no una vez al arrancar) es lo que evita compartir un `FILE*`: un único `FILE*` global tendría un cursor mutable y exigiría sincronización, exactamente lo que el encargo pide evitar («*Evita compartir un cursor de lectura modificable entre hilos sin protección*», §4.5).
- La búsqueda es secuencial: `getline()` → `coincide()` (usa `campo()`, que solo toca variables locales) → si coincide y `total < 20`, copia la línea a `res.lineas`; incrementa `total` siempre. `coincide()` y `campo()` son **reentrantes** por diseño.
- **Dataset en disco**: solo hay una línea y el buffer interno de `stdio` (4 KiB) en memoria del proceso; nunca una copia de los 512 MiB. `VmRSS` se mantiene en unos pocos MiB.
- Los resultados se **envían desde la variable privada del hilo** con `enviar_todo()`; no se comparte buffer de respuesta entre hilos.
- **[Justificación técnica]** Correcto porque el archivo es de solo lectura y el kernel da estado independiente por `open`. **[Justificación pedagógica]** Permite explicar que *compartir un archivo* no implica *compartir un cursor*, y por qué aquí **no** aparece una condición de carrera (a diferencia de la memoria compartida de la práctica 1).

### 8.4 Memoria dinámica y quién la libera **[Diseño]**

| Bloque | Quién lo reserva | Quién lo libera | Cuándo |
|---|---|---|---|
| `struct datos_cliente` | hilo principal (`malloc`, tras `accept`) | el **hilo de atención** (`free` en `retirar_cliente`) | al terminar la conexión o al apagar |
| buffer de línea de `getline()` | `buscar()` (implícito) | `buscar()` (`free(linea)`) | al cerrar el `FILE*` de esa consulta |
| lista `struct addrinfo` | cliente (`getaddrinfo`) | cliente (`freeaddrinfo`) | justo tras `connect()` |
| `struct solicitud/resultado/respuesta`, `char valor[16]` | automáticas (pila del hilo) | el compilador | al retornar / al morir el hilo |
| pilas de los hilos desvinculados | `pthread_create` | **NPTL/glibc** (por `detach`) | al terminar el hilo |
| `fd_cliente`, `fd_escucha`, `FILE*` | `accept`/`socket`/`fopen` | `close()` / `fclose()` | fin de conexión / consulta / proceso |

No hay `mmap`, ni buffers globales de resultados, ni caché de líneas. Todo bloque reservado tiene un dueño y un punto de liberación único.

---

## 9. Manejo de errores y liberación de recursos

### 9.1 Clasificación **[Diseño]** (responde a §4.4: recuperables / fin de conexión / detención del servidor)

| Situación | Valor / `errno` | Clase | Hilo de atención | Hilo principal |
|---|---|---|---|---|
| **`SIGPIPE`** al enviar a cliente caído | (señal) | **Prevención** | `SIGPIPE` ignorado → `send` devuelve `−1/EPIPE`; termina **solo esa conexión** | Sigue en `accept()`; **el proceso no muere** |
| Desconexión **normal** | llega `TERMINAR` | Fin de conexión | Sale del lazo, `close`, `free`, `return NULL` | No se entera |
| Desconexión **remota** | `recv() == 0` | Fin de conexión | `recibir_todo` → `0`; mensaje «cliente desconectado»; `close`, `free` | No se entera |
| Desconexión **inesperada** | `recv() = −1` (`ECONNRESET`, `ETIMEDOUT`), `send() = −1` (`EPIPE`) | Fin de conexión | `perror` acotado; `close`, `free`, `return NULL` | No se entera |
| Llamada interrumpida | `EINTR` en `accept/recv/send` | **Recuperable** | reintento dentro de `*_todo()` | `continue` y revisa `terminar` |
| CSV ilegible en una consulta | `fopen`/`fclose`/`ferror` | **Recuperable (por consulta)** | Envía un único `ERROR`, **mantiene la conexión** | No se entera |
| `accept` abortado o sin recursos | `ECONNABORTED`, `EMFILE`, `ENFILE`, `ENOBUFS`, `ENOMEM` | **Recuperable** | — | `perror` + `continue`; si faltan recursos, `sleep(1)` antes, porque la conexión sigue en cola |
| Cliente sin red | `recv() = −1` (`ETIMEDOUT` u otro) gracias al keepalive | Fin de conexión | Libera con `retirar_cliente()` | No se entera |
| Solicitud con `tipo` desconocido | — | Fin de conexión | Registra, cierra y libera | No se entera |
| `pthread_create` falla | `rc != 0` (usa `strerror(rc)`, **no `errno`**) | **Recuperable (por conexión)** | — | `close(fd)`, `free(datos)`, `continue` |
| `pthread_detach` falla | `rc != 0` | Recuperable | El hilo ya corre; se registra; no se detiene el servidor | `continue` |
| `malloc` falla | `NULL` | Recuperable (por conexión) | — | `close(fd)`, `continue` |
| `connect` falla (cliente) | `ECONNREFUSED` / `getaddrinfo` | Fin del **cliente** | — | Cliente informa y sale con 1 |
| `socket/setsockopt/bind/listen/access` al arrancar | `−1` | **Fatal de arranque** | — | `perror`, libera lo abierto, `return 1` |
| `close`/`fclose` fallan | `−1`/`EOF` | Informativo | `perror`, se continúa la limpieza | `perror` |

**Regla que satisface el PDF §5.1/§6.2**: *ningún error de un cliente propaga hacia el principal*. El principal **solo** se detiene por fallos de arranque o por `SIGINT`/`SIGTERM` (bandera `terminar`). Los errores de `send` se tratan siempre con `SIGPIPE` ignorado: es la salvaguarda concreta contra «la terminación del proceso servidor».

### 9.2 Señales **[Diseño]**

- `SIGPIPE` → `SIG_IGN` en **cliente y servidor** (obligatorio por corrección).
- `SIGINT`/`SIGTERM` → manejador que guarda `errno`, pone `terminar = 1` (`atomic_int` *lock-free*) y hace `shutdown()` del socket de escucha, **sin `SA_RESTART`**. Solo con la bandera, una señal entre `while (!terminar)` y `accept()` dejaría al servidor dormido; en Linux, `shutdown()` hace fallar el `accept()` en curso o posterior (no es una garantía de POSIX). Los hilos nacen con estas señales bloqueadas (máscara heredada en `pthread_create()`), así que el manejador corre en el principal.
- **Keepalive** **[PDF §6.2, pérdida de conectividad]**: sin él, un `recv()` sobre una conexión silenciosa sin red podría esperar indefinidamente. Un par vivo pero callado responde las sondas y no se desconecta; por eso no se usa `SO_RCVTIMEO`.
- Un `kill -9` no implica error: si no quedan datos pendientes, el kernel del cliente envía FIN y el servidor ve `recv() == 0`; en otros casos puede ver `EPIPE` o `ECONNRESET`.

### 9.3 Liberación de recursos

`retirar_cliente()` (`close` + `free`) **siempre**, en el camino de salida único del hilo; `fclose()`/`free(linea)` en `buscar()`; `freeaddrinfo()` en el cliente; `close(fd)` del cliente; `close(fd_escucha)` y espera de los hilos al apagar; pilas de hilos por `detach`. Se verifica con `/proc/<PID>/fd` y `ps -L` (§13) que **no crecen** tras muchas conexiones/desconexiones.

---

## 10. Organización de archivos

**[Diseño]** Contenido de `practica02/`:

| Archivo | Responsabilidad |
|---|---|
| `PLAN_IMPLEMENTACION.md` | Este documento de diseño. |
| `comun.h` | Constantes (`MAX_LINEA 512`, `MAX_RESULTADOS 20`, `MAX_CAMPO 16`, `COL_*`, `RUTA_CSV`, `PUERTO_DEFAULT`), `struct solicitud/resultado/respuesta`, enums, `campo()`, **`enviar_todo()`**, **`recibir_todo()`**, `activar_keepalive()`, `cerrar()`, `parsear_puerto()`. Incluye `<sys/socket.h>`, `<stddef.h>`, `<unistd.h>`. Compartido por ambos ejecutables. |
| `servidor.h` | `coincide()`, `buscar()`, `responder()`, `instalar_senales()`, `terminar`. Solo lo incluye `servidor.c`. |
| `cliente.h` | `leer_texto/leer_tipo/leer_criterios/leer_solicitud`, `campos_registro[]`, `imprimir_registro`, `imprimir_fin` y el lazo `recibir_respuesta()`. Solo lo incluye `cliente.c`. |
| `servidor.c` | `main()` (arranque, `bind`/`listen`, ciclo `accept`), `struct datos_cliente`, **`atender_cliente()`** (función del hilo), lista de clientes activos y apagado. Incluye `<pthread.h>`, `<netinet/in.h>`, `<arpa/inet.h>`, `<signal.h>`. |
| `cliente.c` | `main()`: `getaddrinfo`/`connect`, menú, envío/recepción, terminación. Incluye `<netdb.h>`, `<sys/socket.h>`. |
| `Makefile` | `CC = gcc`, `CFLAGS = -Wall -Wextra -O2`, **`LDLIBS = -pthread`**, dos objetivos `servidor` y `cliente` (con `servidor.c`/`cliente.c` + cabezales), `all`, `clean`, `.PHONY`. Sin `-lrt`: no hay `shm_open`. |
| `LEEME.md` | Documentación de entrega + guía de estudio (estructura en §14). |
| `.gitignore` | `*.csv` y los dos ejecutables (continuidad con práctica 1: el dataset de 512 MiB no se versiona). |
| `datos.csv` → symlink | Enlace al CSV de `practica01/` (ver §16). Alternativamente se pasa la ruta con `[ruta_csv]`. |
| `.git/` | `git init` + commits por etapa (§11) para el historial [PDF §10]. |

**Funciones previstas y su propósito** (sin código): `campo`, `enviar_todo`, `recibir_todo`, `coincide`, `buscar`, `responder`, `instalar_senales`, `atender_cliente`, `registrar_cliente`, `retirar_cliente`, `cortar_clientes_y_esperar`, `activar_keepalive`, `cerrar`, `parsear_puerto`, `recibir_respuesta`, `main` (×2), `leer_*`, `imprimir_*`. Cada una tiene una única razón de existir; no hay capas de «servicio», «repositorio» ni «controlador».

### 10.1 Suficiencia del diseño (por componente)

`comun.h` centraliza **solo** lo que ambos extremos deben acordar (formato del cable + las dos funciones que arreglan el flujo de bytes). `servidor.h` y `cliente.h` son cabezales `static inline` porque la lógica es corta y se usa en un solo `.c` cada uno: evita `.o` adicionales y mantiene el `Makefile` con dos reglas. Separar en más archivos no aportaría nada. `atender_cliente()` vive en `servidor.c` (no en un `.h`) porque es el único punto que usa `pthread` y conviene que quede junto al `accept()` que lo crea.

### 10.2 Dónde van los comentarios pedagógicos (qué + por qué)

Los comentarios en español **explican decisiones**; no repiten el nombre de la función. Lugares principales:

| Lugar | Qué aclarar |
|---|---|
| `main` servidor: `socket`/`setsockopt`/`bind`/`listen` | Qué devuelve cada llamada; **`INADDR_ANY` vs `127.0.0.1`** y por qué es imprescindible para dos máquinas; por qué `SO_REUSEADDR`; por qué `htons`. |
| `main` servidor: `accept` en ciclo | **Diferencia entre `fd_escucha` y `fd_cliente`**: el primero nunca se cierra por cliente; el segundo es nuevo por conexión; por qué `accept()` **bloquea** y por qué el principal no debe hacer `join`. |
| `pthread_create` / argumento | Por qué el `fd` se pasa en un `malloc` y **no** como `&variable_local` (condición de carrera); quién hace `free`. |
| `pthread_detach` | Por qué `detach` y no `join`; qué recupera NPTL/glibc; **qué pasaría si se hiciera `join` aquí**. |
| `comun.h`: `enviar_todo`/`recibir_todo` | **TCP es flujo de bytes**: por qué `send`/`recv` pueden devolver menos; por qué la FIFO no necesitaba el bucle de envío; qué significa `recv() == 0`; por qué se reintenta `EINTR`. |
| `comun.h`: tamaño fijo de mensajes | Cómo `sizeof` delimita cada mensaje y por qué `FIN` (no el cierre) marca el fin de la respuesta. |
| `servidor.h`: `buscar()` | Por qué **`fopen` por hilo y por consulta** = cursor independiente = **sin mutex**; por qué el CSV sigue en disco; por qué `res` ya no es `static`. |
| `atender_cliente`: lazo y salida | Las **tres** desconexiones y cómo se distinguen (`TERMINAR`, `0`, `−1`); qué ocurre si el cliente queda en silencio (`recv` bloqueado, sin CPU). |
| `instalar_senales` y manejador | Por qué se **ignora `SIGPIPE`**, por qué no se usa `SA_RESTART`, por qué `atomic_int` y por qué `shutdown()` en el manejador. |
| Lista de clientes | Qué protege el mutex, por qué `close()` va dentro y para qué sirve la variable de condición. |
| `activar_keepalive` | Qué caso cubre y por qué no expulsa a un cliente callado. |
| `cliente.c`: `getaddrinfo` | Por qué resuelve IP **y** nombre; por qué el cliente **no** hace `bind()`; `freeaddrinfo`. |
| Cada `close`/`free` | Quién es el dueño del recurso y por qué se libera en ese punto exacto. |

---

## 11. Plan de implementación incremental

Orden recomendado **[Diseño]**. Cada etapa tiene objetivo y **criterio de finalización** verificable; se sugiere un commit por etapa para el historial [PDF §10]. **[Recomendación]**: construir primero un servidor **monohilo** (etapa 2) para aislar errores de sockets/protocolo antes de introducir hilos; es una técnica de depuración, no una segunda arquitectura entregada.

| # | Etapa | Objetivo | Criterio de finalización |
|---|---|---|---|
| 1 | Preparación | `git init`, `.gitignore`, hacer accesible el CSV (symlink o ruta), `comun.h` con constantes/estructuras/`campo()`/`enviar_todo()`/`recibir_todo()`, `Makefile` con dos reglas | `make` genera `servidor` y `cliente` sin advertencias (`-Wall -Wextra`); `make clean` los elimina |
| 2 | Servidor monohilo + protocolo | `socket`→`bind(INADDR_ANY)`→`listen`→`accept`, un `atender_cliente()` llamado directamente, `buscar()`, `responder()` | Una consulta válida, una sin resultados y varias consecutivas funcionan en `localhost`; `TERMINAR` cierra; los `*_todo()` se prueban con respuestas de 20 registros |
| 3 | Cliente completo | `getaddrinfo`/`connect`, menú, lazo `recibir_respuesta()` | Flujo extremo a extremo en `localhost`; «No se encontraron resultados.» aparece con `FIN(total=0)` |
| 4 | Concurrencia | Refactor a `pthread_create` + `pthread_detach`, `struct datos_cliente` con `malloc`, `res` automática, `SIGPIPE` ignorado | Dos clientes simultáneos; un cliente inactivo no bloquea al otro ni al `accept()` |
| 5 | Robustez | `EINTR`, `pthread_create`/`malloc` fallidos, desconexión abrupta, `close`/`free` en todos los caminos | `kill -9` de un cliente no afecta al servidor; `/proc/<PID>/fd` y `ps -L` no crecen tras 20 conexiones |
| 6 | Red real + observación | Ejecutar en dos computadores; levantar evidencia con `ss`, `ps -L`, `/proc`, `strace -f`, `lsof` | Conexión remota demostrada; **≥ 2 observaciones concretas** recopiladas para el `LEEME.md` |
| 7 | Documento y cierre | Redactar `LEEME.md` (§14), preparar Q&A (§15), revisión de consistencia (§17) | Todos los ítems de entrega [PDF §10] cubiertos; `make clean && make` limpio |
| 8 | Endurecimiento tras revisión | Keepalive, apagado ordenado, validación de entradas y casos límite | Pruebas T13–T18 |

---

## 12. Plan de pruebas

**[Diseño]** Cada caso: **qué se comprueba / cómo reproducirlo / resultado esperado / requisito que valida**. Se separa el ámbito: **(1M)** = una sola máquina durante el desarrollo; **(2M)** = **obligatoriamente dos computadores** [PDF §2].

| # | Prueba | Qué comprueba | Cómo reproducirla | Resultado esperado | Valida [PDF] | Ámbito |
|---|---|---|---|---|---|---|
| T1 | Compilación independiente | `Makefile` produce dos ejecutables y el servidor enlaza hilos | `make clean && make`; `ldd servidor` | `servidor` y `cliente` creados, sin warnings; `libpthread`/`-pthread` presente | §9, §10.1/3 | 1M |
| T2 | Conexión TCP remota | Comunicación por red IP real | Servidor en PC-A (`./servidor 5000`), cliente en PC-B (`./cliente <IP-A> 5000`), mismo LAN | `connect()` exitoso; `ss` muestra `ESTABLISHED` con IP-A↔IP-B (no 127.0.0.1) | §2, §5, sustentación | **2M** |
| T3 | Consulta válida | Búsqueda y registros | Menú `1`, entidad `7` (o fecha `25/09/2026`) | Se listan `k` registros (≤ 20) y «Se muestran k de N coincidencias» | §4.3/4 | 1M y 2M |
| T4 | Consulta sin coincidencias | Aviso explícito | Criterio imposible (ej. entidad `99999`) | `FIN(total=0)` → «No se encontraron resultados.»; **sin** `REGISTRO` | §4.5 | 1M |
| T5 | Varias consultas, misma conexión | Conexión persistente | 3 consultas distintas seguidas sin salir del menú | Tres respuestas correctas; un solo `ESTABLISHED` y un solo hilo durante toda la sesión | §4.6 | 1M |
| T6 | Varios clientes simultáneos | Concurrencia | 3 clientes conectados a la vez desde terminales/PCs distintos | `ps -L` muestra `NLWP = 1 + 3`; `ss` muestra 3 `ESTABLISHED` | §6.1, §2 | 1M y 2M |
| T7 | Cliente inactivo no bloquea | Aislamiento entre hilos | Cliente A conectado sin enviar; cliente B hace una consulta | B responde con normalidad; `wchan` de A está en espera de `recv()`, el principal sigue en `accept()` | §6.1, §6.2 | 1M |
| T8 | Desconexión controlada | Orden `TERMINAR` | Menú `2` en un cliente | El hilo de ese cliente desaparece (`NLWP` baja en 1), su `fd` se cierra, los demás clientes siguen | §4.7, §6.2 | 1M |
| T9 | Desconexión abrupta | `kill -9` / cerrar terminal / desenchufar red | Matar el proceso cliente en medio de una consulta, o `Ctrl+C` sobre él | El hilo detecta `recv()==0` o `ECONNRESET`/`EPIPE`, cierra y termina; **el servidor NO muere** (clave: `SIGPIPE` ignorado) | §6.2, §5.1 | 1M y 2M |
| T10 | Servidor sigue aceptando tras desconexión | Disponibilidad continua | Tras T8/T9 conectar un cliente nuevo | Nueva conexión aceptada y atendida; `fd_escucha` sigue en `LISTEN` | §2, §6.2 | 1M |
| T11 | Cierre y liberación de recursos | Sin fugas | Repetir 20× conectar→consultar→terminar; observar `/proc/<PID>/fd`, `ps -L`, `ss` | N.º de fds y de hilos vuelve al valor inicial (1 principal); sin `CLOSE_WAIT` acumulados; `VmRSS` estable | §6.1, §7, §9 | 1M |
| T12 | Observación del SO | Herramientas de Linux | Ejecutar comandos de §13 durante T2/T6/T7/T9 | Evidencia de procesos, hilos, sockets, llamadas bloqueantes y syscalls recolectada | §8, `LEEME` | 1M y 2M |
| T13 | Pérdida de red | Keepalive | Con un cliente callado, cortar su red más de un minuto | El hilo termina con error de red en unos 45 s; con red, el cliente callado sigue | §6.2 | **2M** |
| T14 | Apagado ordenado | Liberación | `Ctrl+C`/`SIGTERM` sin clientes, con inactivos y en plena consulta | Código 0 y un cierre por cliente | §6.1, §7 | 1M |
| T15 | Señal antes de `accept()` | Carrera de señales | Forzar `raise(SIGINT)` justo antes de `accept()` | El servidor sale | §9 | 1M |
| T16 | Mensajes inválidos | Validación | Criterios sin `'\0'`, `tipo` desconocido, mensaje incompleto | Sin lecturas inválidas; el servidor sigue | §5.1 | 1M |
| T17 | Sin descriptores | `EMFILE` | Reducir `ulimit -n` | Un aviso por segundo como máximo; se recupera | §5.1 | 1M |
| T18 | Entrada del cliente | Validación | `25`, líneas largas, `Ctrl+D` | Rechazo o salida limpia | §4 | 1M |

El estado de ejecución de cada prueba se registra en la sección 8 del `LEEME.md`.

**[Recomendación]** Para T2/T6/T9 en dos máquinas: confirmar antes con `ip addr`/`hostname -I` la IP del servidor, que ambos equipos estén en la misma red y que ningún firewall bloquee el puerto; el servidor imprime su `PID` e IP para facilitar `ss`/`lsof`. Para forzar envíos/recepciones parciales [Recomendación]: además del uso real, se puede verificar el lazo de `*_todo()` con una respuesta de 20 `REGISTRO` (≈ 10,5 KiB) y observar en `strace` varios `sendto`/`recvfrom` por mensaje; **no** se añade código artificial al programa.

---

## 13. Observación del sistema operativo

> **[PDF §8 exige al menos dos observaciones concretas en el `LEEME.md`]** Todo lo siguiente es **una propuesta de comandos + comportamiento esperado según el diseño + evidencia a recopilar**. **No son resultados ya medidos**: `<PID>`, `<TID>`, `<PUERTO>`, `<IP>` se rellenarán en la ejecución real. No se inventan salidas.

### 13.1 Comandos por herramienta

| Herramienta | Comando concreto | Qué se espera observar (a verificar) | Evidencia a guardar |
|---|---|---|---|
| `ps` | `ps -o pid,ppid,stat,wchan:24,nlwp,rss,cmd -p <PID>` | Proceso `servidor` dormido (`S`); **`NLWP` crece en 1 por cliente conectado**; `RSS` de unos pocos MiB pese al CSV de 512 MiB | Captura con 0, 1, 2 y 3 clientes |
| `ps` (hilos) | `ps -L -o pid,tid,stat,wchan:24,cmd -p <PID>` | Un `TID` por hilo; el principal con `wchan` de aceptación, los de atención con `wchan` de espera de datos | Lista de TIDs y su `wchan` |
| `pstree` | `pstree -p <PID>` | Los hilos aparecen como `{servidor}` bajo el PID del servidor | Captura |
| `/proc` | `ls -l /proc/<PID>/fd`; `ls /proc/<PID>/task/`; `cat /proc/<PID>/task/<TID>/wchan`; `grep -E 'State|Threads|VmRSS' /proc/<PID>/status` | `fd` del socket de escucha (`socket:[inode]`) + un `fd` por cliente + el CSV solo durante la consulta; un directorio por TID; `State: S (sleeping)`; **`inet_csk_accept`** para el principal y espera de recepción para los trabajadores | `ls -l` antes/después de conectar y de desconectar |
| `ss` | `ss -tanp`; `ss -tanpo` (temporizadores de keepalive); `ss -tanp state established '( dport = :<PUERTO> or sport = :<PUERTO> )'` | Un socket `LISTEN` en `0.0.0.0:<PUERTO>` y un `ESTABLISHED` por cliente con IP real de PC-B; tras desconexión, `FIN-WAIT`/`CLOSE_WAIT` breve y luego desaparición | Captura con 2 clientes + tras `kill -9` |
| `lsof` | `lsof -nP -p <PID>`; `lsof -nP -iTCP -a -p <PID>` | Descriptores `IPv4 TCP` del listener y de cada conexión; el CSV abierto solo mientras corre `buscar()` | Captura durante una consulta |
| `strace` | `strace -f -o traza_serv.log -e trace=accept,accept4,clone,clone3,recvfrom,sendto,openat,read,close,shutdown,setsockopt ./servidor <PUERTO>` y `strace -f -p <PID> -e trace=network,read,write` | `-f` es **imprescindible** para seguir los hilos (`clone`); por conexión: `accept` → `setsockopt` → `clone3` (el nombre exacto depende de glibc); por consulta: `openat(CSV)` → miles de `read(..., 4096)` → `close(CSV)` → `sendto` de los `REGISTRO`/`FIN`; el `accept` del principal queda sin retornar mientras no hay clientes | `traza_serv.log` de una sesión con 1 consulta y 1 desconexión |
| `top`/`htop` | `top -H -p <PID>` (o `htop` + `H`) | Estado por hilo; el servidor ocioso consume ~0 % CPU (bloqueos, no espera activa); durante una consulta un hilo pasa a `R` | Captura |
| `ipcs` | `ipcs -a` | **No aplicable**: la práctica 2 usa sockets y `pthread`, **no** memoria compartida/FIFO System V. Se ejecuta para constatar que no hay objetos IPC del programa (a diferencia de la práctica 1) | Nota en el `LEEME.md` explicando por qué no aplica |

### 13.2 Fenómenos exigidos y cómo se evidencian

- **Procesos cliente/servidor**: `ps -o pid,ppid,...` en ambos equipos (el cliente es proceso propio, no hijo del servidor).
- **Descriptores asociados a sockets**: `/proc/<PID>/fd` + `lsof` (comparar antes/después de cada conexión).
- **Conexiones TCP establecidas**: `ss -tanp` con `LISTEN` y varios `ESTABLISHED`.
- **Llamadas al sistema de cada programa**: `strace -f` en servidor y `strace` en cliente (`socket`, `connect`, `sendto`, `recvfrom`, `close`).
- **Hilos creados**: `ps -L` / `/proc/<PID>/task/` / `pstree`; `NLWP` crece con cada cliente.
- **Bloqueo del principal en `accept()`**: `wchan` ≈ `inet_csk_accept` y `strace` con `accept(` sin línea de retorno.
- **Bloqueo de un hilo en `recv()`** (cliente conectado sin enviar): `ps -L` muestra ese TID en `S` y su `wchan` en espera de datos; `strace -f` muestra `recvfrom(` pendiente; `top -H` ~0 % CPU.
- **Servidor tras desconectarse un cliente**: repetir `ps -L`, `/proc/<PID>/fd` y `ss` → el TID y el fd desaparecen, el `LISTEN` permanece, un cliente nuevo conecta (T10).

### 13.3 Dos observaciones mínimas sugeridas para el `LEEME.md`

**[Recomendación]** (se elegirán las que realmente se ejecuten; se sustituirán por salidas reales):

1. **Bloqueos diferenciados**: con un cliente conectado en silencio, `ps -L -o pid,tid,stat,wchan:24 -p <PID>` + `/proc/<PID>/task/<TID>/wchan` → principal en aceptación, hilo de atención en espera de recepción, ambos `S`. Explica `accept()`/`recv()` bloqueantes y que un cliente inactivo no consume CPU.
2. **Secuencia de syscalls y lectura desde disco**: `strace -f -e trace=accept,accept4,clone,clone3,recvfrom,sendto,openat,read,close,shutdown,setsockopt` → un `clone` por conexión y, por consulta, `openat(CSV)` + `read` de 4096 B repetidos + `close`, con `VmRSS` estable en `/proc/<PID>/status`. Explica creación de hilos y que **el dataset permanece en disco** (solo una línea en memoria).

Complemento recomendado: `ss -tanp` con 2 clientes para mostrar los `ESTABLISHED` y el `LISTEN`, y la repetición tras `kill -9` para demostrar que el servidor sigue (criterio de sustentación).

---

## 14. Estructura propuesta para `LEEME.md`

**[PDF §10]** exige 9 contenidos; **[encargo §6]** añade la guía de estudio. **[Diseño]** Índice propuesto, conciso pero autosuficiente para estudiar directamente de él:

| # | Sección | Contenido (y requisito que cubre) |
|---|---|---|
| 1 | **Dataset** | Nombre/ruta real, 512 MiB, 1 604 010 registros, 23 columnas, UTF-8, comas entre comillas, los 3 criterios con columna y ejemplo, límite de 20 resultados, aviso de «sin resultados». **[PDF §10.1]** |
| 2 | **Compilación** | `make`, `make clean`, `gcc -Wall -Wextra -O2 -pthread`, dos ejecutables, qué hace cada bandera. **[PDF §10.2]** |
| 3 | **Ejecución** | `./servidor <puerto> [ruta_csv]` en PC-A y `./cliente <host> <puerto>` en PC-B (o entrada interactiva), orden de arranque, menú `1`/`2`, salida controlada. **[PDF §10.3]** |
| 4 | **Dirección IP y puerto** | El servidor escucha en `INADDR_ANY` (`0.0.0.0`) en el puerto elegido; el cliente usa la IP/nombre real de PC-A; cómo se configuran (argumentos + `PUERTO_DEFAULT`), por qué **no** `127.0.0.1`, `hostname -I`, firewall. **[PDF §10.4]** |
| 5 | **Protocolo de comunicación** | Tabla de los 5 mensajes, tamaños 52/528 B, `FIN`/`ERROR` como fin de respuesta, `enviar_todo`/`recibir_todo`, **por qué TCP exige bucles y la FIFO no**, diagrama del intercambio. **[PDF §10.5]** |
| 6 | **Hilos** | `pthread_create` por `accept`, `pthread_detach`, `struct datos_cliente` con `malloc`, `res` automática, tabla compartido/privado, `fopen` por hilo (sin mutex), `join` vs `detach`. **[PDF §10.6]** |
| 7 | **Desconexiones y errores** | Tabla de §9.1, `SIGPIPE`, las tres desconexiones, qué errores no detienen el servidor, liberación de recursos. **[PDF §10.7]** |
| 8 | **Observaciones con herramientas de Linux** | **≥ 2 observaciones concretas** con comando, salida real y explicación (§13.3). Incluir la nota de que `ipcs` no aplica aquí. **[PDF §10.8]** |
| 9 | **Uso de herramientas de IA** | Declaración breve y honesta: apoyo para diseño/documentación/depuración; los integrantes revisaron y pueden explicar y modificar todo el código. **[PDF § Uso de IA; encargo §6.9]** |
| 10 | **Preparación para la sustentación y el parcial** | Guía de estudio (detalle abajo). **[Encargo §6]** |
| 11 | **Preguntas posibles del docente** | Q&A orientativas (§15 de este plan). **[Encargo §6]** |

### 14.1 Contenido de la sección 10 (guía de estudio)

Debe estar **ligado a este diseño y al código real**, no ser definiciones genéricas:

- **Sockets y TCP**: socket ↔ descriptor de archivo (`socket()` devuelve un `int` como `open()`; vive en `/proc/<PID>/fd`); qué hace cada una de `socket/bind/listen/accept/connect`; `send`/`recv`; por qué `accept()` bloquea (no hay conexiones en la cola); qué pasa si `recv()` corre sin datos (el hilo duerme, `S`, sin CPU); por qué `recv()` devuelve menos bytes (segmentos TCP, buffer del kernel, no mensajes); **cerrar el `fd_cliente` vs cerrar el `fd_escucha`** (el primero termina una conversación; el segundo dejaría de admitir clientes). Relacionar con `INADDR_ANY` y `SO_REUSEADDR` del código.
- **Hilos y concurrencia**: por qué un hilo por cliente (si el principal atendiera, un cliente lento bloquearía `accept()`); proceso vs hilo (memoria/direcciones compartidas vs pila y TID propios); tabla compartido/privado de §8.2; qué pasa si un cliente no envía (su hilo duerme en `recv()`, los demás siguen); **`pthread_join()` vs `pthread_detach()` con énfasis en que aquí se usa `detach`** y por qué un `join` en el ciclo de aceptación sería incorrecto; condiciones de carrera: la del argumento (`&fd_local`), la del `static struct resultado`, y por qué el `FILE*` por hilo las evita sin mutex.
- **Conexiones y recursos**: `recv() == 0` = el par hizo `close()`/FIN ordenado; desconexión normal (`TERMINAR`) vs inesperada (`ECONNRESET`/`EPIPE` o caída); cliente abrupto → el hilo cierra y el servidor sigue; cómo se garantiza (hilos desvinculados + `SIGPIPE` ignorado + errores locales); liberación de `fd`, `malloc`, `getline`, `addrinfo` y pilas.
- **Linux y observación**: qué aporta cada herramienta usada (`ps`, `pstree`, `/proc`, `lsof`, `strace`, `ss`, `top -H`); cómo identificar PID/TID/fd; cómo reconocer una llamada bloqueante (`wchan`, `State: S`, `accept(`/`recvfrom(` sin retorno en `strace`); cómo interpretar `NLWP`, `ESTABLISHED` y `VmRSS`; **la salvedad del page cache** (§3.2) para no confundir «datos en disco» con «datos en la caché del kernel».

---

## 15. Preguntas de sustentación y conceptos para el parcial

**[Encargo §6, §8.15]** Preguntas que comprueban comprensión **interna**, con respuestas orientativas ancladas a este diseño. Deben poder responderse señalando el archivo/función concretos.

### Sockets y TCP

| Pregunta posible | Respuesta orientativa |
|---|---|
| ¿Qué es un socket en Linux y qué relación tiene con un descriptor? | `socket()` devuelve un `int`, igual que `open()`: es una entrada en la tabla de descriptores del proceso que apunta a una estructura del kernel (`socket:[inode]` en `/proc/<PID>/fd`). Por eso `recv/send/close` funcionan como sobre un archivo. En el servidor hay un descriptor para `fd_escucha` y uno nuevo por cada `accept()`. |
| ¿Qué hacen `bind()`, `listen()` y `accept()`? | `bind()` fija IP+puerto (`INADDR_ANY` + `htons`); `listen()` crea la cola de conexiones pendientes; `accept()` **bloquea** hasta que llega una y devuelve **otro** descriptor para hablar con ese cliente, dejando el de escucha libre. |
| ¿Por qué el servidor usa `INADDR_ANY` y no `127.0.0.1`? | `127.0.0.1` solo acepta conexiones locales; la práctica exige dos computadores. `0.0.0.0` escucha en todas las interfaces. Es la diferencia concreta frente a `pi_servidor_socket.c` de `leibniz`. |
| ¿Por qué el cliente no llama a `bind()`? | El kernel le asigna un puerto efímero automáticamente al hacer `connect()`; solo el servidor necesita un puerto conocido. |
| ¿Por qué `accept()` bloquea al principal y eso no es un problema? | Bloquea porque no hay conexiones en la cola; pero en cuanto llega una crea un hilo y vuelve a bloquearse. El trabajo con el cliente lo hace **otro** hilo, así que el principal nunca deja de aceptar. |
| ¿Qué ocurre si `recv()` se ejecuta y aún no llegaron datos? | El hilo se duerme (`State: S`, `wchan` de espera, `strace` muestra `recvfrom(` sin retorno). No consume CPU. Si el cliente queda en silencio, solo ese hilo espera. |
| ¿Por qué `recv()` puede devolver menos bytes de los pedidos? | TCP es un **flujo de bytes**, no de mensajes: entrega lo que hay en el buffer del kernel en ese instante, según segmentos y ventana. Por eso `recibir_todo()` acumula hasta completar `sizeof(struct solicitud)`/`(struct respuesta)`. |
| ¿Y `send()`? ¿Un `send()` = un `recv()`? | No. `send()` puede escribir solo parte si el buffer de envío está lleno; `recv()` puede leer parte o juntar trozos. De ahí **dos** bucles, uno por sentido. En la FIFO de la práctica 1 esto no hacía falta por `PIPE_BUF`. |
| ¿Cómo sabe el cliente que terminó una respuesta si la conexión sigue abierta? | Por el mensaje `FIN` (o `ERROR`), no por EOF. Cada mensaje se delimita por su **tamaño fijo**; el lazo lee `struct respuesta` hasta ver `FIN`. |
| ¿Qué pasaría si las dos máquinas tuvieran distinta arquitectura? | El protocolo envía `struct` crudas (enteros/`long`, padding). Asumimos misma ABI (x86-64 Linux). Con arquitecturas distintas habría que serializar (`htonl`, campos byte a byte). Se declara en §16; no se evalúa. |

### Hilos y concurrencia

| Pregunta posible | Respuesta orientativa |
|---|---|
| ¿Por qué un hilo por cliente? | Si el principal atendiera la consulta (recorrer 512 MiB), dejaría de hacer `accept()`: un cliente lento bloquearía a todos. Un hilo por cliente aísla la espera de cada `recv()`. |
| ¿Proceso vs hilo? | Proceso = espacio de direcciones propio; hilos de un proceso **comparten** código, datos globales, heap y descriptores, pero tienen **pila, TID y estado de bloqueo propios**. Aquí todos los hilos ven el mismo `fd_escucha` y el mismo CSV, pero cada uno tiene su `fd_cliente` y su `res`. |
| ¿Qué comparten y qué es privado? | Tabla §8.2. Comparten: CSV en disco (solo lectura), constantes, `ruta_csv`, `terminar` y la lista de clientes (con mutex). Privado: `fd`, `datos_cliente`, `res` automática, `FILE*`/cursor, buffer de `getline`. |
| ¿Qué pasa si un cliente se conecta y no envía nada? | Su hilo queda bloqueado en `recv()`; el principal sigue en `accept()` y los otros hilos atienden. `top -H` muestra ~0 % CPU en ese hilo. |
| ¿Por qué `pthread_detach()` y no `pthread_join()`? | `join` obligaría a guardar los `pthread_t` y esperar; hacerlo en el ciclo de `accept()` **bloquearía la aceptación**, o exigiría un hilo recolector. Con `detach`, NPTL/glibc recupera pila y estructuras al terminar el hilo, y el principal sigue aceptando. Es la opción mínima correcta. |
| ¿Entonces no se liberan los recursos del hilo? | Sí: con `detach` los recupera NPTL/glibc automáticamente. «No hay `join`» ≠ fuga. Además el hilo cierra **su** `fd` y libera `datos` (`retirar_cliente()`) antes de `return NULL`. |
| ¿Qué condiciones de carrera se evitaron? | (1) Pasar `&fd_local` a `pthread_create` → se usa un `malloc` por conexión. (2) `static struct resultado` → se usa variable automática por hilo. (3) Un `FILE*` global con cursor mutable → cada hilo hace su propio `fopen`, así que **el CSV no necesita mutex**. (4) Señal antes de `accept()` → `shutdown()` en el manejador. (5) Lista de clientes → mutex. |
| ¿Por qué no hay mutex en el acceso al CSV? | Cada `fopen()` crea una descripción de archivo abierto con offset propio en el kernel; el archivo es de solo lectura. El mutex del servidor protege otra cosa: la lista de clientes, que sí modifican varios hilos. |
| ¿Por qué el cliente no tiene hilos? | Un cliente = un usuario, un socket, una conversación secuencial. Solo el servidor necesita `-pthread`. |

### Conexiones, errores y recursos

| Pregunta posible | Respuesta orientativa |
|---|---|
| ¿Qué significa que `recv()` devuelva 0? | Llegó el FIN: el par cerró su socket, él mismo o su kernel al morir el proceso. Es la **desconexión remota**. |
| ¿Cómo se detecta un cable desconectado? | No llega FIN ni RST. El keepalive deja de recibir respuesta y `recv()` falla (normalmente `ETIMEDOUT`). Un cliente callado con red sí responde y no se desconecta. |
| ¿Cómo apaga el servidor sin perder recursos? | El manejador corta la escucha; el principal hace `shutdown()` de cada cliente y espera en la variable de condición hasta que todos hayan hecho `close()` y `free()`. |
| ¿Cómo se distingue una desconexión normal de una inesperada? | Normal: llega un mensaje `TERMINAR`. Remota: `recv() == 0`. Inesperada: `recv()/send()` devuelve `−1` con `ECONNRESET`/`EPIPE`/`ETIMEDOUT`, o el proceso cliente murió. Las tres convergen en el mismo camino de salida (`close` + `free`). |
| ¿Qué pasaría si NO se ignorara `SIGPIPE`? | Un `send()` tras la caída abrupta de un cliente dispararía `SIGPIPE`, cuya acción por defecto **termina todo el proceso servidor**. Por eso se pone `SIG_IGN` al arrancar (y en el cliente): el error se convierte en `EPIPE` local a ese hilo. |
| ¿Cómo se garantiza que el servidor sigue funcionando? | Errores de un cliente solo terminan **su** hilo; el principal únicamente sale por fallos de arranque o `SIGINT`. `accept()` con `EINTR`/`ECONNABORTED` hace `continue`; si `pthread_create` falla se cierra ese `fd` y se sigue. |
| ¿Cómo se liberan sockets, memoria y recursos de hilos? | `retirar_cliente()` (`close` + `free`) en la salida única del hilo; `fclose`/`free(linea)` en `buscar()`; `freeaddrinfo` y `close` en el cliente; `close(fd_escucha)` al salir; pilas por `detach`. Verificable con `/proc/<PID>/fd` y `ps -L` (T11). |
| ¿Modifique el protocolo: ¿qué cambiaría? (sustentación) | Si el docente pide cambiar, p. ej., el n.º de resultados o un cuarto criterio: están centralizados en `MAX_RESULTADOS`/`struct solicitud` de `comun.h` y en `coincide()`/`responder()`; cambiar `MAX_RESULTADOS` solo altera al servidor (un valor enorme desbordaría la pila del hilo). Un criterio nuevo cambia el formato: hay que actualizar el `_Static_assert` y la validación, y recompilar en ambos equipos. Si pidiera **delimitadores de texto**, habría que sustituir los `*_todo()` por lectura hasta `\n` y revisar que las líneas CSV no contienen `\n` (§3.2 lo confirma). Saber dónde está cada decisión es el objetivo. |

### Linux y observación

| Pregunta posible | Respuesta orientativa |
|---|---|
| ¿Qué información da cada herramienta? | `ps`/`pstree`: PID/PPID/estado/hilos; `/proc/<PID>/`: fds, `task/<TID>/wchan`, `status` (`State`, `Threads`, `VmRSS`); `lsof`: fds y sockets; `strace -f`: syscalls (el `-f` sigue los `clone` de los hilos); `ss`: `LISTEN`/`ESTABLISHED`; `top -H`: CPU por hilo; `ipcs`: **no aplica** aquí (no hay IPC System V). |
| ¿Cómo identificar los hilos y sus descriptores? | `ps -L -p <PID>` o `/proc/<PID>/task/`; `ls -l /proc/<PID>/fd`. `NLWP` = n.º de hilos = 1 + n.º de clientes. |
| ¿Cómo reconocer una llamada bloqueante? | `State: S` + `wchan` (`inet_csk_accept` para el principal, espera de datos para un trabajador) y en `strace` una línea `accept(`/`recvfrom(` sin su `= retorno`. |
| ¿Cómo interpretar `VmRSS` con un CSV de 512 MiB? | Se mantiene en unos pocos MiB: el programa solo tiene una línea y el buffer de 4 KiB. Ojo: el **page cache** del kernel sí puede tener el archivo en RAM; eso no es memoria del proceso y no contradice el requisito (§3.2, §16). |

---

## 16. Riesgos, limitaciones y decisiones pendientes

Solo lo que **realmente** puede afectar la implementación o la demostración; el resto se omite. Se distingue entre limitación asumida, supuesto declarado y detalle pendiente.

### 16.1 Supuestos declarados (se asumen y se continúa)

- **[Diseño]** **Misma ABI en ambos computadores** (Linux x86-64, little-endian, `long` de 8 B, idéntico `comun.h` compilado en ambos lados). El protocolo envía `struct` crudas. Cohere con los ejemplos del curso; la serialización explícita no se evalúa y añadiría complejidad. Si el docente lo cuestiona, la respuesta está en §15.
- **[Diseño]** **IPv4** (`AF_INET`). El PDF admite IPv4 o IPv6; se elige IPv4 por continuidad y porque no aporta nada aquí.
- **[Diseño]** **Un mismo repositorio/código para ambos equipos**: cliente y servidor se compilan desde el mismo `comun.h`, garantizando tamaños de mensaje idénticos.
- **[Diseño]** El número de clientes simultáneos en la sustentación es pequeño (2–4); `listen(..., 16)` y búsquedas secuenciales concurrentes son suficientes.

### 16.2 Limitaciones reales

1. **El CSV no se versiona**: `practica02/datos.csv` es un enlace a `../practica01/` y `RUTA_CSV` apunta a él; también se puede pasar `[ruta_csv]`. La entrega debe indicar cómo obtener el dataset.
2. **Page cache y «datos en disco»** [PDF §7]: tras el primer escaneo, el kernel puede servir el archivo desde RAM. **No** es un incumplimiento (el programa nunca carga el dataset), pero **dificulta medir la diferencia disco/memoria por tiempo**. Mitigación honesta: evidenciar con `VmRSS` constante + `strace` (`openat`/`read` de 4 KiB/`close` por consulta) y, si hay root, `drop_caches`. **No se fabricarán resultados**.
3. **Coste por consulta**: recorrer 1 604 010 líneas (~512 MiB) tarda del orden de segundos y, con varios clientes concurrentes, la E/S crece linealmente. Es **esperado y aceptable** (el PDF permite búsqueda secuencial y no evalúa índices). Conviene mencionarlo en la sustentación para explicar por qué un hilo está en `R` durante la consulta.
4. **Apagado y detección de caídas**: el `shutdown()` de la escucha depende del comportamiento de Linux. La detección de un par sin red no es inmediata (unos 45 s) y `TCP_USER_TIMEOUT` cortaría también a un par vivo que dejara datos atascados más de ese tiempo.
5. **`pthread_detach`** implica que no hay `pthread_join`: no se recoge un valor de retorno (no se necesita). La espera del apagado la hace la variable de condición.
6. **Nombre/ruta con UTF-8** (`interés`, `crédito`, `–`): `RUTA_CSV`, el `Makefile` y los argumentos deben tratar la cadena tal cual, sin transcodificaciones. Ya era así en práctica 1; no requiere código adicional.
7. **`ipcs` no aplica**: aquí no hay FIFO/System V (a diferencia de la práctica 1), solo sockets y `pthread`. Se mencionará en el `LEEME.md` para no presentar una observación irrelevante como si fuera evidencia.

### 16.3 Detalles pendientes (menores, no impiden avanzar)

- **Puerto por defecto**: se propone `PUERTO_DEFAULT = 5000` (o cualquier puerto > 1024 libre), documentado y sobreescribible por argumento en ambos programas. Valor exacto a fijar al implementar.
- **Carpeta/nombre del grupo e integrantes** [PDF §10]: `practica01/LEEME.md` tiene `_(completar)_` y no hay nombre de grupo en los archivos. Es información que **no puede deducirse del repositorio**; se deja como campo a rellenar en el `LEEME.md`. No se convierte en pregunta bloqueante.
- **Prueba en dos computadores**: realizada (laptop y servidor físico); ver la sección 9.6 del `LEEME.md`. En esa ejecución la ruta pasó por un enrutador de subred de Tailscale. Las demás capturas (un solo equipo) están en las secciones 8 y 9.
- **IP real de los dos computadores y reglas de firewall**: se determinan el día de la prueba T2; el diseño ya usa `INADDR_ANY`, así que no requiere cambios de código.

---

## 17. Revisión de consistencia del diseño

Chequeo del diseño frente al encargo. Indica dónde se cubre cada punto; **no** acredita pruebas ejecutadas.

| # | Pregunta | Respuesta |
|---|---|---|
| 1 | ¿Se cubren todos los requisitos obligatorios del PDF? | **Sí.** §2 lista funcionales (1–13), técnicos, entrega, sustentación, evaluación y uso de IA; §4–§10 los satisfacen uno a uno; §14 cubre los 9 ítems del `LEEME.md`; §13 cubre las ≥ 2 observaciones. |
| 2 | ¿El diseño respeta las restricciones técnicas? | **Sí.** C + `gcc` + `Makefile`, dos ejecutables, `-pthread` solo necesario en el servidor (§10), sin dependencias externas, sin `-lrt`, `send`/`recv`, comprobación de retornos (§9). |
| 3 | ¿Se maneja correctamente el carácter de flujo de TCP? | **Sí.** §5.2/§5.3: `enviar_todo()` y `recibir_todo()` con lazos de «exactamente N bytes», `EINTR`, delimitación por tamaño fijo, varios `REGISTRO`, fin por `FIN`/`ERROR`, diferencia explícita frente a la atomicidad de la FIFO. |
| 4 | ¿El servidor atiende clientes concurrentemente sin que la desconexión de uno afecte a los demás? | **Sí.** §4, §6.2, §8.1, §9.1: `accept()` → `pthread_create` + `detach` → vuelta inmediata a `accept()`; los errores de un cliente terminan solo su hilo; `SIGPIPE` ignorado evita la muerte del proceso. |
| 5 | ¿Se administran correctamente los recursos? | **Sí.** §8.4 y §9.3: dueño y punto de liberación para `fd`, `malloc`, `getline`, `addrinfo`, `FILE*` y pilas, incluso al apagar; verificación con T11, `/proc/<PID>/fd`, `ps -L`. |
| 6 | ¿Se mantiene el CSV en disco? | **Sí.** §3.2, §8.3: `fopen`/`getline` por consulta y por hilo; solo una línea + 4 KiB en memoria; `VmRSS` estable; salvedad del page cache declarada en §3.2/§16.2. |
| 7 | ¿El diseño evita complejidad que no aporta valor? | **Sí.** Sin índices, hash, `epoll`, pools, colas, procesos extra, mutex sobre el CSV, `pread` ni serialización. Cada decisión (detach, `INADDR_ANY`, `fopen` por hilo, structs fijas) se justifica como **la más sencilla correcta** en §5, §6, §8. |
| 8 | ¿Las decisiones están suficientemente justificadas para defenderlas? | **Sí.** Cada decisión clave lleva justificación **técnica** y **pedagógica** (§5.2, §6.1, §8.1, §8.3, §9.2); §10.2 fija dónde irán los comentarios qué+por-qué; §15 da respuestas de sustentación ligadas al código. |
| 9 | ¿El plan contempla las pruebas que exige la sustentación? | **Sí.** §12 (T1–T12) cubre los 12 casos pedidos, con qué/cómo/esperado/requisito y separación **1M vs 2M**; incluye conexión remota, simultaneidad, desconexión abrupta, continuidad del servidor y observación. |
| 10 | ¿El `LEEME.md` cubrirá requisitos formales y preparación para sustentación/parcial? | **Sí.** §14: 9 contenidos obligatorios + sección de estudio (sockets, hilos, conexiones/recursos, Linux/observación) + Q&A (§15) + declaración de IA. Los temas exigidos en el encargo §6 están todos enumerados en §14.1. |
| 11 | ¿Hay limitaciones sin resolver? | Las declaradas en §16 (page cache, ABI homogénea, dependencia de Linux en el apagado, tiempo de detección) y el hecho de que la prueba en dos computadores no usó un enlace directo. |

**Conclusión**: el diseño coincide con el código actual. La prueba en dos computadores está registrada en el `LEEME.md`.
