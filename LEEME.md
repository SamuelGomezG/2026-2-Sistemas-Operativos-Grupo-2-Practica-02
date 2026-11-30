# 2026-2 - Sistemas Operativos - Grupo 2 - Práctica 2

Sockets, hilos y comunicación cliente-servidor en Linux. Un proceso `servidor`
atiende consultas sobre un CSV y varios procesos `cliente` se conectan por TCP.
El servidor crea un hilo POSIX por cada cliente, de modo que puede atender a
varios a la vez y seguir aceptando conexiones nuevas.

Integrantes: Samuel Gómez Guio, Maikol Andres Ovalle Roa, Leiner Esteban Reyes Agudelo

## 1. Dataset

*Tasas de interés activas por tipo de crédito – Últimos dos meses*
(Superintendencia Financiera, datos abiertos). Cada fila resume los créditos
desembolsados por una entidad en una fecha de corte, con su tasa, monto, plazo,
municipio, etc.

| Propiedad | Valor |
|---|---|
| Tamaño | 536 871 155 bytes ≈ 512 MiB |
| Líneas | 1 604 011 = encabezado + 1 604 010 registros |
| Columnas | 23 |
| Codificación | UTF-8, saltos LF |
| Campos | todos entre comillas; hay comas dentro de valores (`"500,000,000"`) |
| Línea más larga | 456 bytes (por eso `MAX_LINEA` es 512) |

El archivo no se versiona (`.gitignore` excluye `*.csv`). En esta carpeta se
usa un enlace simbólico:

```sh
ln -s "../practica01/Tasas_de_interés_activas_por_tipo_de_crédito_–_Últimos_dos_meses_20261009_part_000.csv" datos.csv
```

También se puede pasar otra ruta al servidor:

```sh
./servidor 5000 /ruta/al/archivo.csv
```

Criterios de búsqueda (se combinan con Y; uno vacío significa "cualquiera"):

| Criterio | Columna | Ejemplo |
|---|---|---|
| Código de entidad | `Codigo_Entidad` (2) | `7` (Bancolombia), `1` |
| Fecha de corte | `Fecha_Corte` (4) | `25/09/2026` |
| Código de municipio | `Codigo_Municipio` (22) | `11001` (Bogotá), `85125` |

El servidor devuelve como máximo `MAX_RESULTADOS = 20` registros y el total de
coincidencias. Si el total es 0, el cliente imprime
`No se encontraron resultados.`.

## 2. Compilación

```sh
make          # genera servidor y cliente
make clean    # elimina los ejecutables
```

El `Makefile` usa:

```make
CC = gcc
CFLAGS = -Wall -Wextra -O2
LDLIBS = -pthread
```

- `-Wall -Wextra`: advertencias; la compilación no produce ninguna.
- `-O2`: optimización.
- `-pthread`: necesario para `pthread_create`/`pthread_detach` del servidor.
  Se enlaza también en el cliente de forma inocua.
- No se usa `-lrt`: en esta práctica no hay `shm_open` ni semáforos POSIX.
- No hay dependencias externas.
- `parsear_puerto()` vive en `comun.h` y es el **único** validador: cliente y
  servidor aceptan exactamente los mismos valores (1–65535), de modo que el
  `htons()`/`bind()` de un lado y el `getaddrinfo()` del otro no pueden divergir.

Organización del código:

| Archivo | Contenido |
|---|---|
| `comun.h` | Constantes y estructuras del protocolo, `campo()`, `enviar_todo()`, `recibir_todo()`, `activar_keepalive()`, `cerrar()`, `parsear_puerto()` |
| `servidor.h` | `coincide()`, `buscar()`, `responder()`, `instalar_senales()`, `terminar` |
| `cliente.h` | Menú, lectura de criterios, impresión, `recibir_respuesta()` |
| `servidor.c` | `main()`, socket de escucha, `accept()`, `atender_cliente()`, lista de clientes activos y apagado |
| `cliente.c` | `main()`, `getaddrinfo()`, `connect()`, ciclo de consultas |
| `Makefile` | Dos ejecutables, `-Wall -Wextra -O2`, `-pthread` |
| `LEEME.md` | Este documento |

El historial de desarrollo está en el repositorio Git de esta carpeta.

## 3. Ejecución

Primero el servidor, después los clientes.

```sh
# PC-A (servidor)
./servidor 5000
# o, para usar el puerto y el CSV por defecto:
./servidor

# PC-B (cliente)
./cliente 192.168.1.50 5000
# si se omiten argumentos, el cliente los pide por teclado:
./cliente
```

Menú del cliente:

```text
1. Consultar registros
2. Terminar la conexión y salir
```

- `1` pide los tres criterios y muestra hasta 20 registros.
- `2` envía `TERMINAR`, cierra **solo esa conexión** y termina el cliente. El
  servidor y los demás clientes siguen funcionando.
- `Ctrl+C` (o `kill`) en el servidor lo termina de forma ordenada: corta las
  conexiones y espera a que cada hilo libere sus recursos.
- `Ctrl+C` en un cliente lo cierra; el servidor detecta la desconexión y sigue.
- El menú solo acepta exactamente `1` o `2`. Un criterio de más de 15 bytes se
  vuelve a pedir (no se trunca). `Ctrl+D` en el menú o en un criterio termina la
  conexión sin enviar una consulta a medias.

## 4. Dirección IP y puerto

El servidor escucha en `INADDR_ANY` (`0.0.0.0`), es decir, en **todas** las
interfaces. Por eso puede recibir conexiones de otro computador:

```c
direccion.sin_addr.s_addr = htonl(INADDR_ANY);
direccion.sin_port = htons(puerto);
```

No se usa `INADDR_LOOPBACK` (`127.0.0.1`) porque solo admitiría conexiones
locales e incumpliría el requisito de dos computadores.

Para conocer la IP del servidor:

```sh
hostname -I
ip -4 addr show
```

El servidor imprime al arrancar:

```text
Servidor TCP listo (PID 12345) en 0.0.0.0:5000. CSV: datos.csv
```

El cliente debe usar la IP o el nombre real del PC-A, no `127.0.0.1`. Si hay
firewall, hay que permitir el puerto; por ejemplo, con `ufw`:

```sh
sudo ufw allow 5000/tcp
```

`SO_REUSEADDR` permite reiniciar el servidor en el mismo puerto sin esperar a
que el kernel libere las conexiones en `TIME_WAIT`.

## 5. Protocolo de comunicación

Se conserva el protocolo binario de tamaño fijo de la práctica 1. Ambos
extremos compilan el mismo `comun.h`, así que los tamaños coinciden.

| Mensaje | Sentido | Estructura | Tamaño | Contenido |
|---|---|---|---|---|
| `CONSULTA` | cliente → servidor | `struct solicitud` | 52 B | `tipo`, `entidad[16]`, `fecha[16]`, `municipio[16]` |
| `TERMINAR` | cliente → servidor | `struct solicitud` | 52 B | `tipo = TERMINAR`; el resto no se usa |
| `REGISTRO` | servidor → cliente | `struct respuesta` | 528 B | una línea del CSV en `linea[512]` |
| `FIN` | servidor → cliente | `struct respuesta` | 528 B | `total` de coincidencias (puede ser 0) |
| `ERROR` | servidor → cliente | `struct respuesta` | 528 B | no se pudo leer el CSV |

`comun.h` incluye dos `_Static_assert` que fallan al compilar si las estructuras
no miden 52 y 528 bytes. Esto documenta el supuesto de misma ABI (Linux x86-64,
little-endian, `long` de 8 bytes) en ambos computadores. Para arquitecturas
heterogéneas habría que serializar los campos; no es el caso de esta práctica.

### Delimitación y flujo TCP

Cada mensaje tiene tamaño fijo. El receptor siempre consume exactamente
`sizeof(struct solicitud)` o `sizeof(struct respuesta)` bytes antes de
interpretarlo. El fin de una respuesta es el mensaje `FIN` (o `ERROR`), **no**
el cierre de la conexión, porque la conexión se reutiliza para más consultas.

TCP es un flujo de bytes, no una secuencia de mensajes:

- `send()` puede aceptar solo una parte de los datos.
- `recv()` puede devolver menos bytes de los pedidos o juntar bytes de dos
  mensajes.

Por eso hay dos auxiliares en `comun.h`:

```c
enviar_todo(fd, buf, n);   /* 1 = envió todo, -1 = error */
recibir_todo(fd, buf, n);  /* 1 = completo, 0 = el par cerró, -1 = error */
```

Ambos repiten la llamada hasta completar los `n` bytes y reintentan si el kernel
devuelve `EINTR`. `recibir_todo()` devuelve 0 cuando `recv()` devuelve 0: el otro
extremo hizo `close()`.

En la FIFO de la práctica 1 un `write()` de 528 B era atómico porque era menor
que `PIPE_BUF` (4096 B), así que el emisor no necesitaba bucle. En TCP no existe
esa garantía: por eso aquí **envío y recepción** usan bucles.

### Intercambio típico

```text
cliente                                             servidor
  connect() ──────────────────────────────────────► accept() → pthread_create()
  enviar_todo(CONSULTA, 52) ──────────────────────► recibir_todo(52)
                                                        fopen(CSV) / getline() / coincide()
  recibir_todo(528) ◄──── REGISTRO ──────────────── enviar_todo(528)   (×k, k ≤ 20)
  imprimir_registro()          …                       …
  recibir_todo(528) ◄──── FIN(total) ────────────── enviar_todo(528)
  imprimir_fin(total, k)      [la conexión sigue abierta]
  enviar_todo(CONSULTA, 52) ──────────────────────► otro ciclo, mismo fd y mismo hilo
  enviar_todo(TERMINAR, 52) ──────────────────────► sale del ciclo
  close(fd)                                           close(fd), free(arg)
```

`TERMINAR` no genera respuesta. `ERROR` es el único mensaje de esa consulta y
**no** cierra la conexión: el cliente puede seguir consultando.

### Validación de lo recibido

Un tamaño fijo delimita el mensaje, pero no garantiza que su contenido sea
válido. El servidor cierra la conexión si `tipo` no es `CONSULTA` ni
`TERMINAR`, y fuerza el `'\0'` final de los tres criterios antes de usarlos. El
cliente hace lo mismo con `linea` en cada `REGISTRO`.

## 6. Hilos

El hilo principal del servidor solo crea el socket de escucha y acepta:

```text
socket() → setsockopt(SO_REUSEADDR) → bind(INADDR_ANY:puerto) → listen(16)
while (!terminar) {
    fd_cliente = accept(...);           // se bloquea sin clientes
    activar_keepalive(fd_cliente);
    malloc(datos_cliente);
    registrar_cliente(datos);           // antes de crear el hilo
    pthread_create(&hilo, NULL, atender_cliente, datos);
    pthread_detach(hilo);
}
close(fd_escucha);
cortar_clientes_y_esperar();            // apagado ordenado
```

(El pseudocódigo omite el manejo de errores y la máscara de señales.)

Cada hilo de atención ejecuta su propio ciclo:

```text
recibir_todo(fd, &sol, 52)   // se bloquea si el cliente no envía
buscar(ruta, &sol, &res)     // recorre el CSV completo
responder(fd, &res, fallo)   // REGISTRO... + FIN, o ERROR
```

### Qué se comparte y qué es privado

| Compartido por todos los hilos (seguro) | Propio de cada hilo |
|---|---|
| El CSV en disco, abierto en modo lectura | `fd_cliente` y su socket |
| `ruta_csv` y `PUERTO_DEFAULT`, inmutables tras el arranque | `struct datos_cliente *` reservado con `malloc` |
| Constantes y tipos de `comun.h` | `struct solicitud sol` y `struct resultado res` automáticas |
| `terminar` (`atomic_int`) | `FILE *` de `fopen`, su cursor y su buffer de 4 KiB |
| `fd_escucha`, usado por el principal y por su manejador de señales | buffer de `getline()`, liberado en `buscar()` |
| `stdout`/`stderr`, serializados por el kernel/stdio | contador de resultados y estado del ciclo |

Hay además un recurso compartido **modificable**: la lista de clientes activos
(ver más abajo). Esa sí necesita un mutex.

Puntos de corrección importantes:

- `struct resultado res` es **automática** dentro de `atender_cliente()`. En la
  práctica 1 era `static`; con hilos, `static` sería una sola instancia
  compartida y dos consultas simultáneas se pisarían.
- El descriptor se pasa en un `struct datos_cliente` reservado con `malloc`, no
  como `&fd_cliente` (variable local del ciclo). Pasar la dirección de una
  variable local sería una condición de carrera: el siguiente `accept()` podría
  sobrescribirla antes de que el hilo la leyera.
- Cada hilo hace su propio `fopen(ruta, "r")` por consulta. `fopen` crea una
  descripción de archivo abierto independiente en el kernel, con su propio
  offset. No hay un cursor compartido que proteger, así que **no hace falta
  mutex para el CSV**.
- El CSV nunca se carga completo: en memoria solo hay una línea de `getline()` y
  el buffer interno de `stdio` (4 KiB). `VmRSS` se mantiene en unos pocos MiB.

### `pthread_detach()` en lugar de `pthread_join()`

Con `join` habría que guardar los `pthread_t` y esperarlos. Hacer `join` dentro
del ciclo de `accept()` bloquearía la aceptación de nuevos clientes; recoger los
hilos terminados sin bloquearse exigiría un hilo recolector. Con `detach`, la
biblioteca de hilos (NPTL, parte de glibc) recupera sola la pila y las
estructuras del hilo cuando termina (puede guardar la pila para reutilizarla), y
el principal vuelve inmediatamente a `accept()`. Por eso el servidor no llama a
`pthread_join()`; eso no significa fuga de recursos.

### Lista de clientes activos y apagado ordenado

Si `main` retornara sin más, el proceso terminaría y los hilos desvinculados
morirían sin ejecutar su `close()` ni su `free()`. Como no se les puede hacer
`join`, el principal lleva una lista enlazada de clientes activos, protegida por
`mutex_clientes`:

1. `registrar_cliente()` la añade **antes** de `pthread_create()`; así el hilo no
   puede intentar retirarse sin estar en la lista.
2. `retirar_cliente()`, con el mutex tomado, saca el nodo, hace `close()` y
   `free()`, y avisa por `sin_clientes` si la lista quedó vacía. El `close()` va
   dentro del mutex para que el apagado nunca haga `shutdown()` sobre un número
   de descriptor ya reutilizado.
3. `cortar_clientes_y_esperar()` hace `shutdown()` de cada socket, lo que
   despierta al hilo bloqueado en `recv()` o `send()`, y espera con
   `pthread_cond_wait()` en un `while` hasta que la lista quede vacía.
   `pthread_cond_wait()` suelta el mutex mientras duerme.

Un hilo que está recorriendo el CSV revisa `terminar` en cada línea y abandona
la búsqueda.

Esto es un ejemplo real de lo que pasaría si varios hilos modificaran
información compartida: sin mutex, dos retiradas simultáneas podrían corromper
la lista.

### Señales y Ctrl+C

`SIGPIPE` se ignora en cliente y servidor. Sin eso, un `send()` a un cliente que
ya cerró dispararía `SIGPIPE` y, con la acción por defecto, terminaría **todo el
proceso servidor**.

El manejador de `SIGINT` y `SIGTERM` hace dos cosas: pone `terminar = 1` y llama
a `shutdown()` sobre el socket de escucha (guardando y restaurando `errno`). No
se usa `SA_RESTART`.

Con solo la bandera habría una carrera: si la señal llegara entre
`while (!terminar)` y `accept()`, este se dormiría sin enterarse hasta el
siguiente cliente. En Linux, `shutdown()` sobre un socket de escucha hace fallar
tanto el `accept()` en curso como cualquiera posterior, así que el orden de
llegada ya no importa. Es un comportamiento de Linux, no algo que POSIX
garantice. `shutdown()` está permitida dentro de un manejador.

`terminar` es un `atomic_int` de C11. `volatile sig_atomic_t` solo sirve entre
un manejador y el hilo al que interrumpe; aquí los hilos de atención también
leen la bandera. Un `_Static_assert` comprueba que el atómico es *lock-free*,
condición para usarlo en un manejador.

El matiz importante es **quién recibe la señal**. Una señal dirigida al proceso
(`Ctrl+C`, `kill`) se entrega a **cualquier hilo que no la tenga bloqueada**, no
necesariamente al principal. Si cayera en un hilo de atención dormido en
`recv()`, el `accept()` no se interrumpiría y el servidor parecería colgado
hasta el siguiente cliente. La máscara de señales **se hereda en
`pthread_create()`**, por eso en `servidor.c` el principal hace:

```c
pthread_sigmask(SIG_BLOCK, &senales, NULL);
pthread_create(&hilo, NULL, atender_cliente, datos);
pthread_sigmask(SIG_UNBLOCK, &senales, NULL);
```

El hilo nace **ya** con `SIGINT`/`SIGTERM` bloqueadas y el principal las
desbloquea enseguida para ser el único que pueda recibirlas mientras está en
`accept()`. Si en cambio cada hilo las bloqueara al empezar
`atender_cliente()`, quedaría una ventana entre su nacimiento y esa llamada en
la que el `Ctrl+C` podría desviarse a su `recv()`. Este orden elimina la
ventana sin añadir un hilo dedicado con `sigwait()`. El manejador corre siempre
en el hilo principal. El desbloqueo se ejecuta justo después de
`pthread_create()`, falle o no, para no dejar al principal sin señales.

## 7. Desconexiones y errores

### Las tres desconexiones

| Tipo | Cómo se detecta | Qué hace el servidor |
|---|---|---|
| Normal | llega `TERMINAR` | sale del ciclo y libera; el principal sigue aceptando |
| Remota | `recv()` devuelve 0 | imprime "Cliente desconectado" y libera |
| Inesperada | `recv()`/`send()` devuelve -1 (`ECONNRESET`, `EPIPE`, `ETIMEDOUT`) | informa con `perror` y libera; solo termina ese hilo |

Las tres convergen en el mismo camino de salida:

```c
retirar_cliente(datos);   /* close(fd) y free(datos) */
return NULL;
```

La clasificación depende de **lo que observa el servidor**, no de cómo murió el
cliente. Si un proceso cliente termina de golpe (`kill -9`, `Ctrl+C`), su kernel
cierra el socket por él:

- Si estaba inactivo y sin datos pendientes de leer, envía un FIN normal y el
  servidor ve `recv() == 0`, igual que con un `close()`.
- Si dejó datos sin leer, o el servidor le sigue enviando, su kernel responde
  con RST y el servidor puede ver `ECONNRESET` o `EPIPE`.

Cuál de los dos aparece depende del momento. En las dos situaciones solo termina
el hilo de ese cliente.

### Pérdida de conectividad: keepalive

Si se corta la red (cable, Wi-Fi, apagón) no llega FIN ni RST. Un `recv()` sobre
una conexión silenciosa podría esperar indefinidamente. `activar_keepalive()`
se aplica en ambos extremos:

| Opción | Valor | Efecto |
|---|---|---|
| `SO_KEEPALIVE` | 1 | activa las sondas del kernel |
| `TCP_KEEPIDLE` | 30 s | silencio antes de la primera sonda |
| `TCP_KEEPINTVL` | 5 s | separación entre sondas sin respuesta |
| `TCP_KEEPCNT` | 3 | sondas sin respuesta antes de rendirse |
| `TCP_USER_TIMEOUT` | 45 000 ms | máximo con datos enviados sin confirmar |

Cuando la red desaparece, `recv()` retorna -1 (normalmente `ETIMEDOUT`) y se
sigue el camino de la desconexión inesperada. Un cliente **vivo pero callado no
se desconecta**: su kernel responde las sondas. Por eso no se usa `SO_RCVTIMEO`,
que expulsaría a un usuario que simplemente está pensando. Límite conocido:
`TCP_USER_TIMEOUT` también cortaría a un cliente vivo que dejara datos del
servidor atascados más de 45 s.

### Errores y alcance

| Situación | Clase | Comportamiento |
|---|---|---|
| `access`, `socket`, `setsockopt`, `bind`, `listen` fallan al arrancar | Fatal de arranque | `perror`, cierra lo abierto y sale con código 1 |
| `accept` recibe `EINTR` o `ECONNABORTED` | Recuperable | `continue`; se revisa `terminar` |
| `accept` falla por falta de recursos (`EMFILE`, `ENFILE`, `ENOBUFS`, `ENOMEM`) | Recuperable | informa y espera 1 s antes de reintentar; la conexión sigue en cola y sin la pausa el error se repetiría sin parar |
| `activar_keepalive` falla | Recuperable | avisa y atiende igual, sin esa detección |
| Solicitud con `tipo` desconocido | Fin de esa conexión | la registra y la cierra |
| `malloc` o `pthread_create` fallan por conexión | Recuperable | cierra ese `fd`, libera y sigue |
| `recv`/`send` fallan en un cliente | Fin de esa conexión | termina solo ese hilo; el proceso sigue |
| `fopen`/lectura del CSV fallan en una consulta | Recuperable por consulta | envía un único `ERROR` y mantiene la conexión |
| `connect`/`getaddrinfo` fallan en el cliente | Fin del cliente | informa y sale con código 1 |

`pthread_create` y `pthread_detach` devuelven el código de error directamente;
no usan `errno`. Por eso se imprime con `strerror(rc)`.

### Liberación de recursos

| Recurso | Quién lo reserva | Quién lo libera | Cuándo |
|---|---|---|---|
| `struct datos_cliente` | hilo principal (`malloc`) | hilo de atención (`free`, en `retirar_cliente`) | al terminar la conexión o al apagar el servidor |
| buffer de `getline()` | `buscar()` | `buscar()` (`free`) | al terminar esa consulta |
| `struct addrinfo` | cliente (`getaddrinfo`) | cliente (`freeaddrinfo`) | tras conectar |
| `fd_cliente` | `accept` | hilo de atención (`close`) | al terminar la conexión |
| `fd_escucha` | `socket` | principal (`close`) | al salir del servidor |
| pilas de hilos | `pthread_create` | glibc/NPTL (por `detach`) | al terminar el hilo |

## 8. Pruebas realizadas

Las secciones 8.1 y 8.2 se ejecutaron en un solo equipo. La prueba entre dos
computadores se documenta en la sección 9.6.

### 8.1 Con el código actual

Ejecutadas en Linux x86-64, en un solo equipo, con un **CSV sintético** (no el
dataset real). `valgrind` y `gdb` no estaban disponibles.

| # | Prueba | Resultado |
|---|---|---|
| A1 | `make clean && make` y `gcc -fanalyzer` (gcc 13.3.0) | Sin advertencias |
| A2 | Consultas con y sin resultados, varias por conexión, 3 clientes, uno inactivo, `TERMINAR`, 20 ciclos | Correcto; hilos y descriptores vuelven al valor inicial (1 y 4) |
| A3 | A2 y A4 compilando con `-fsanitize=address,undefined` y con `-fsanitize=thread` | Ningún aviso. ThreadSanitizer necesitó `setarch -R` en este kernel |
| A4 | `SIGINT` con 3 clientes inactivos, `SIGTERM` sin clientes y `SIGINT` durante 2 consultas | Código 0; un cierre registrado por cada cliente |
| A5 | `SIGINT` justo antes de `accept()`, forzado con una biblioteca `LD_PRELOAD` de prueba que llama a `raise()` | El código actual sale con 0. La versión anterior al cambio quedó colgada hasta matarla |
| A6 | 52 bytes con criterios sin `'\0'`; `tipo = 7`; mensaje incompleto | Responde `FIN(0)`, cierra la conexión inválida y sigue atendiendo |
| A7 | `ulimit -n` en 5 y un segundo cliente | 4 errores de `accept` en 3,2 s (no un ciclo continuo); lo atiende al liberarse un descriptor |
| A8 | `kill -9` al cliente inactivo y durante una búsqueda sin resultados | El servidor registró «Cliente desconectado» (`recv() == 0`) y siguió |
| A9 | `kill -9` durante una búsqueda con resultados | `send: Broken pipe`; terminó solo ese hilo y el servidor siguió |
| A10 | Cliente: `25`, `1abc`, líneas y criterios demasiado largos, host largo, `Ctrl+D` en el menú, los criterios y el host | Rechazo o salida limpia, sin consultas accidentales |
| A11 | Cliente callado 100 s **con** red (espacio de red aislado, `unshare -rn`) | Siguió conectado; `ss -to` mostraba `timer:(keepalive,...)` |
| A12 | Corte de red simulado en ese espacio (`ip link set lo down`) | El hilo terminó a los 35 s con `recv: Connection timed out`. La versión sin keepalive seguía con el hilo bloqueado a los 90 s |

A11 y A12 simulan el corte sobre *loopback*; entre dos equipos se probó en D6
(sección 9.6).

### 8.2 Con el código actual y el dataset real

Ejecutadas en un solo equipo con el CSV de 536 871 155 bytes.

| # | Prueba | Resultado |
|---|---|---|
| T1 | `make clean && make` (gcc 13.3.0) | `servidor` y `cliente` generados, sin advertencias; `-pthread` en el `Makefile` |
| T2 | Conexión por IP de LAN | Cliente conectado a `192.168.10.50:5020` (interfaz real, no `127.0.0.1`), en un solo equipo |
| T3 | Consulta válida (entidad `7`) | 20 registros mostrados de 529 532 coincidencias |
| T4 | Consulta sin coincidencias (`99999`) | `No se encontraron resultados.` |
| T5 | Seis consultas en la misma conexión | Entidad `7`: 529 532; `99999`: 0; entidad `1`: 465 798; fecha `25/09/2026`: 120 423; municipio `11001`: 188 933; los tres criterios (`7`, `25/09/2026`, `11001`): 2 570. Un solo `ESTABLISHED` en el servidor y un solo hilo de atención |
| T6 | Tres consultas simultáneas (entidad `7`) | Las tres reportaron 529 532 coincidencias; `NLWP = 4` |
| T7 | Cliente inactivo no bloquea | Otro cliente consultó con normalidad |
| T8 | Desconexión con `TERMINAR` | El hilo desapareció; el servidor siguió |
| T9 | `kill -9` a un cliente inactivo | `Cliente desconectado`; el hilo terminó |
| T9b | `kill -9` durante una búsqueda con resultados | `send: Broken pipe`; el hilo terminó y un cliente nuevo fue atendido |
| T10 | Reconexión tras desconexión | Nueva conexión aceptada y consulta respondida |
| T11 | 20 ciclos conectar → consultar → terminar | 20 correctos; 4 descriptores y 1 hilo antes y después; `VmRSS` 1992 kB antes y después |
| T12 | Observación con herramientas | `ps`, `pstree`, `top`, `ss`, `lsof`, `/proc`, `strace` e `ipcs` (sección 9) |
| T13 | `Ctrl+C` (`SIGINT`) con un cliente inactivo | Código 0; «Conexión cerrada por el apagado del servidor» y «Servidor terminado.» |

También se comprobó:

- Cliente sin servidor: `El servidor no está en ejecución.` y código 1.
- CSV inexistente al arrancar: el servidor no arranca (código 1).
- Ruta del CSV eliminada después de arrancar (con un enlace temporal; el dataset
  no se tocó): el cliente recibe `ERROR`; al restaurar el enlace, la **misma
  conexión** vuelve a consultar.
- Host por nombre: `./cliente localhost 5033` funciona.
- Puerto inválido (`0`): se rechaza con mensaje.

## 9. Observaciones con herramientas de Linux

Salidas reales, obtenidas con el código actual y el dataset real en un solo
equipo. Los PID, TID, puertos efímeros y direcciones cambian en cada ejecución.
Las capturas se lanzaron desde un script, con la salida redirigida a archivos.
Para facilitar la lectura se abreviaron las rutas largas (`…`), se redujeron
espacios en blanco de `ss`, se cortaron líneas largas de `strace`, se omitieron
las líneas de traza anteriores al primer `accept` (en el cliente, al
`socket(AF_INET, …)`) y las cabeceras de memoria de `top`, y se resumen las
llamadas repetidas donde se indica.

En la columna `STAT` de `ps`, `S` es dormido y `R`, ejecutándose o listo; `<`
indica prioridad alta (aquí *nice* -3, heredado del proceso que lanzó el
servidor) y `l`, multihilo.

### 9.1 Bloqueos diferenciados: `accept()` y `recv()`

Con el servidor ocioso, `accept()` duerme al hilo principal:

```text
$ ps -o pid,ppid,stat,wchan:24,nlwp,rss,cmd -p 136508
    PID    PPID STAT WCHAN                    NLWP   RSS CMD
 136508  136409 S<   inet_csk_accept             1  1712 ./servidor 5025 datos.csv

$ ps -L -o pid,tid,stat,wchan:24,cmd -p 136508
    PID     TID STAT WCHAN                    CMD
 136508  136508 S<   inet_csk_accept          ./servidor 5025 datos.csv

$ ps -o ni= -p 136508
 -3

$ grep -E '^(State|Threads|VmRSS)' /proc/136508/status
State:	S (sleeping)
VmRSS:	    1712 kB
Threads:	1
```

Con un cliente conectado pero sin enviar nada, aparece un hilo más. El principal
sigue en `accept()` (`inet_csk_accept`) y el de atención está bloqueado
esperando datos (`wait_woken`):

```text
$ ps -o pid,ppid,stat,wchan:24,nlwp,rss,cmd -p 136508
    PID    PPID STAT WCHAN                    NLWP   RSS CMD
 136508  136409 S<l  inet_csk_accept             2  1728 ./servidor 5025 datos.csv

$ ps -L -o pid,tid,stat,wchan:24,cmd -p 136508
    PID     TID STAT WCHAN                    CMD
 136508  136508 S<l  inet_csk_accept          ./servidor 5025 datos.csv
 136508  136519 S<l  wait_woken               ./servidor 5025 datos.csv

$ for t in /proc/136508/task/*; do echo "$(basename $t): $(cat $t/wchan)"; done
136508: inet_csk_accept
136519: wait_woken

$ grep -E '^(State|Threads|VmRSS)' /proc/136508/status
State:	S (sleeping)
VmRSS:	    1728 kB
Threads:	2

$ pstree -p 136508
servidor(136508)---{servidor}(136519)

$ top -H -b -n 1 -p 136508
Threads:   2 total,   0 running,   2 sleeping,   0 stopped,   0 zombie
    PID USER      PR  NI    VIRT    RES    SHR S  %CPU  %MEM     TIME+ COMMAND
 136508 gguio     17  -3   10920   1728   1592 S   0.0   0.0   0:00.00 servidor
 136519 gguio     17  -3   10920   1728   1592 S   0.0   0.0   0:00.00 servidor
```

Los dos hilos están dormidos y `top` les asigna 0 % de CPU.

Del lado del **cliente**, el proceso tiene un solo hilo. En esta captura está
bloqueado leyendo su entrada, que era una tubería (`anon_pipe_read`); desde una
terminal interactiva el `wchan` sería otro. Su descriptor 3 es el socket:

```text
$ ps -o pid,ppid,stat,wchan:24,nlwp,cmd -p 136518
    PID    PPID STAT WCHAN                    NLWP CMD
 136518  136409 S<   anon_pipe_read              1 ./cliente 127.0.0.1 5025

$ ls -l /proc/136518/fd
total 0
lr-x------ 1 gguio gguio 64 Nov 29 21:02 0 -> pipe:[436783]
l-wx------ 1 gguio gguio 64 Nov 29 21:02 1 -> …/cli_34.log
l-wx------ 1 gguio gguio 64 Nov 29 21:02 2 -> …/cli_34.log
lrwx------ 1 gguio gguio 64 Nov 29 21:02 3 -> socket:[448531]
```

### 9.2 `strace`: llamadas al sistema del servidor y del cliente

Las trazas del servidor se obtuvieron así (cambiando el puerto y el archivo):

```sh
strace -f -o obs_conn.log -e trace=accept,accept4,clone,clone3,recvfrom,sendto,openat,read,close,shutdown,setsockopt \
  ./servidor 5027 datos.csv
```

**Conexión que solo envía `TERMINAR`, seguida de `Ctrl+C`:**

```text
136583 accept(3, NULL, NULL)            = 4
136583 setsockopt(4, SOL_SOCKET, SO_KEEPALIVE, [1], 4) = 0
136583 setsockopt(4, SOL_TCP, TCP_KEEPIDLE, [30], 4) = 0
136583 setsockopt(4, SOL_TCP, TCP_KEEPINTVL, [5], 4) = 0
136583 setsockopt(4, SOL_TCP, TCP_KEEPCNT, [3], 4) = 0
136583 setsockopt(4, SOL_TCP, TCP_USER_TIMEOUT, [45000], 4) = 0
136583 clone3({flags=CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|…}, …) = 136587
136583 accept(3, NULL, NULL <unfinished ...>
136587 recvfrom(4, "\1\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"..., 52, 0, NULL, NULL) = 52
136587 close(4)                         = 0
136587 +++ exited with 0 +++
136583 <... accept resumed>)            = ? ERESTARTSYS (To be restarted if SA_RESTART is set)
136583 --- SIGINT {si_signo=SIGINT, si_code=SI_USER, si_pid=136409, si_uid=1000} ---
136583 shutdown(3, SHUT_RDWR)           = 0
136583 close(3)                         = 0
136583 +++ exited with 0 +++
```

Se ve `accept()` devolviendo el descriptor 4, las cinco opciones de keepalive,
`clone3` creando el hilo (la llamada que usa glibc aquí para `pthread_create`),
el `recvfrom` de la solicitud y el `close` del descriptor. Al llegar `SIGINT`, el
manejador hace `shutdown(3)` sobre la escucha y el principal la cierra.
`ERESTARTSYS` es un código interno del kernel que `strace` deja ver: como el
manejador se instaló sin `SA_RESTART`, `accept()` no se reinicia y al programa
le llega `EINTR`.

**Consulta a la entidad `7` y `TERMINAR`:**

```text
136592 accept(3, NULL, NULL)            = 4
136592 setsockopt(4, SOL_SOCKET, SO_KEEPALIVE, [1], 4) = 0
136592 setsockopt(4, SOL_TCP, TCP_KEEPIDLE, [30], 4) = 0
136592 setsockopt(4, SOL_TCP, TCP_KEEPINTVL, [5], 4) = 0
136592 setsockopt(4, SOL_TCP, TCP_KEEPCNT, [3], 4) = 0
136592 setsockopt(4, SOL_TCP, TCP_USER_TIMEOUT, [45000], 4) = 0
136592 clone3({flags=CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|…}, …) = 136596
136592 accept(3, NULL, NULL <unfinished ...>
136596 recvfrom(4, "\0\0\0\0007\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"..., 52, 0, NULL, NULL) = 52
136596 openat(AT_FDCWD, "datos.csv", O_RDONLY) = 6
136596 read(6, "\"Tipo_Entidad\",\"Nombre_Tipo_Enti"..., 4096) = 4096
…  (131 072 llamadas read devuelven 4096 B)
136596 read(6, "ino\",\"No aplica\",\"Consumo\",\"Sin "..., 4096) = 243
136596 read(6, "", 4096)                = 0
136596 close(6)                         = 0
136596 sendto(4, "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\"1\",\"BC-ESTABLEC"..., 528, 0, NULL, 0) = 528
…  (19 REGISTRO más)
136596 sendto(4, "\1\0\0\0\0\0\0\0|\24\10\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"..., 528, 0, NULL, 0) = 528   <- FIN
136596 recvfrom(4, "\1\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"..., 52, 0, NULL, NULL) = 52
136596 close(4)                         = 0
136596 +++ exited with 0 +++
136592 <... accept resumed>)            = ? ERESTARTSYS (To be restarted if SA_RESTART is set)
136592 --- SIGINT {si_signo=SIGINT, si_code=SI_USER, si_pid=136409, si_uid=1000} ---
136592 shutdown(3, SHUT_RDWR)           = 0
136592 close(3)                         = 0
136592 +++ exited with 0 +++
```

Hay **21 `sendto`** de 528 B: 20 `REGISTRO` y 1 `FIN`. El total fue 529 532, pero
solo se envían los primeros 20. Las lecturas coinciden con el tamaño del
archivo: `536 871 155 = 131 072 × 4096 + 243`, más una lectura final que
devuelve 0. El programa recorre el archivo en bloques de 4 KiB.

**Apagado con un cliente conectado y callado (`Ctrl+C`):**

```text
136663 accept(3, NULL, NULL)            = 4
136663 setsockopt(4, SOL_SOCKET, SO_KEEPALIVE, [1], 4) = 0
136663 setsockopt(4, SOL_TCP, TCP_KEEPIDLE, [30], 4) = 0
136663 setsockopt(4, SOL_TCP, TCP_KEEPINTVL, [5], 4) = 0
136663 setsockopt(4, SOL_TCP, TCP_KEEPCNT, [3], 4) = 0
136663 setsockopt(4, SOL_TCP, TCP_USER_TIMEOUT, [45000], 4) = 0
136663 clone3({flags=CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|…}, …) = 136667
136663 accept(3, NULL, NULL <unfinished ...>
136667 recvfrom(4,  <unfinished ...>
136663 <... accept resumed>)            = ? ERESTARTSYS (To be restarted if SA_RESTART is set)
136663 --- SIGINT {si_signo=SIGINT, si_code=SI_USER, si_pid=136658, si_uid=1000} ---
136663 shutdown(3, SHUT_RDWR)           = 0
136663 close(3)                         = 0
136663 shutdown(4, SHUT_RDWR)           = 0
136667 <... recvfrom resumed>"", 52, 0, NULL, NULL) = 0
136667 close(4)                         = 0
136667 +++ exited with 0 +++
136663 +++ exited with 0 +++
```

En orden: el manejador corta la escucha (`shutdown(3)`); el principal la cierra y
hace `shutdown(4)` sobre el cliente; el `recvfrom` pendiente del otro hilo
retorna 0; ese hilo hace `close(4)` y termina; por último sale el proceso. La
espera en la variable de condición no aparece porque `futex` no está en el
filtro.

**Cliente** (una consulta sin resultados y `TERMINAR`):

```sh
strace -o obs_cliente.log -e trace=socket,connect,setsockopt,sendto,recvfrom,close \
  ./cliente 127.0.0.1 5030
```

```text
socket(AF_INET, SOCK_STREAM, IPPROTO_TCP) = 3
connect(3, {sa_family=AF_INET, sin_port=htons(5030), sin_addr=inet_addr("127.0.0.1")}, 16) = 0
setsockopt(3, SOL_SOCKET, SO_KEEPALIVE, [1], 4) = 0
setsockopt(3, SOL_TCP, TCP_KEEPIDLE, [30], 4) = 0
setsockopt(3, SOL_TCP, TCP_KEEPINTVL, [5], 4) = 0
setsockopt(3, SOL_TCP, TCP_KEEPCNT, [3], 4) = 0
setsockopt(3, SOL_TCP, TCP_USER_TIMEOUT, [45000], 4) = 0
sendto(3, "\0\0\0\099999\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"..., 52, 0, NULL, 0) = 52
recvfrom(3, "\1\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"..., 528, 0, NULL, NULL) = 528
sendto(3, "\1\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"..., 52, 0, NULL, 0) = 52
close(3)                                = 0
+++ exited with 0 +++
```

El cliente no llama a `bind()`: pasa de `socket()` a `connect()`. Envía 52 B,
recibe un único mensaje de 528 B (`FIN`, `tipo = 1`) y envía `TERMINAR`.

### 9.3 Conexiones y recursos

Cliente conectado por la IP de LAN:

```text
$ ss -tanp | grep ':5020'
LISTEN   0   16   0.0.0.0:5020   0.0.0.0:*   users:(("servidor",pid=136410,fd=3))
ESTAB   0   0   192.168.10.50:5020   192.168.10.50:37202 users:(("servidor",pid=136410,fd=4))
ESTAB   0   0   192.168.10.50:37202   192.168.10.50:5020  users:(("cliente",pid=136412,fd=3))
```

Descriptores del servidor con un cliente callado:

```text
$ ls -l /proc/136508/fd
total 0
lrwx------ 1 gguio gguio 64 Nov 29 21:02 0 -> socket:[437677]
l-wx------ 1 gguio gguio 64 Nov 29 21:02 1 -> …/srv_5025.log
l-wx------ 1 gguio gguio 64 Nov 29 21:02 2 -> …/srv_5025.log
lrwx------ 1 gguio gguio 64 Nov 29 21:02 3 -> socket:[436781]
lrwx------ 1 gguio gguio 64 Nov 29 21:02 4 -> socket:[436782]

$ lsof -nP -a -p 136508 -d 0-99
COMMAND     PID  USER   FD   TYPE             DEVICE SIZE/OFF    NODE NAME
servidor 136508 gguio    0u  unix 0x0000000000000000      0t0  437677 type=STREAM (CONNECTED)
servidor 136508 gguio    1w   REG              259,5      112 6170041 …/srv_5025.log
servidor 136508 gguio    2w   REG              259,5      112 6170041 …/srv_5025.log
servidor 136508 gguio    3u  IPv4             436781      0t0     TCP *:5025 (LISTEN)
servidor 136508 gguio    4u  IPv4             436782      0t0     TCP 127.0.0.1:5025->127.0.0.1:47964 (ESTABLISHED)

$ ss -tanpo | grep ':5025'
LISTEN   0   16   0.0.0.0:5025   0.0.0.0:*   users:(("servidor",pid=136508,fd=3))
ESTAB   0   0   127.0.0.1:5025   127.0.0.1:47964 users:(("servidor",pid=136508,fd=4)) timer:(keepalive,27sec,0)
ESTAB   0   0   127.0.0.1:47964   127.0.0.1:5025  users:(("cliente",pid=136518,fd=3)) timer:(keepalive,27sec,0)
```

El 3 es el socket de escucha y el 4 el del cliente. Los descriptores 0 a 2 son la
entrada y las salidas que dio el script (en una terminal serían `/dev/pts/N`). El
CSV no está abierto mientras el hilo espera. `timer:(keepalive,…)` muestra el
temporizador de keepalive en ambos extremos.

Tres clientes conectados a la vez:

```text
$ ps -o nlwp= -p 136554
   4

$ ps -L -o pid,tid,stat,wchan:24,cmd -p 136554
    PID     TID STAT WCHAN                    CMD
 136554  136554 S<l  inet_csk_accept          ./servidor 5024 datos.csv
 136554  136559 S<l  wait_woken               ./servidor 5024 datos.csv
 136554  136560 S<l  wait_woken               ./servidor 5024 datos.csv
 136554  136561 S<l  wait_woken               ./servidor 5024 datos.csv

$ ss -tanpo | grep ':5024'
LISTEN   0   16   0.0.0.0:5024   0.0.0.0:*   users:(("servidor",pid=136554,fd=3))
ESTAB   0   0   127.0.0.1:5024   127.0.0.1:52662 users:(("servidor",pid=136554,fd=6)) timer:(keepalive,28sec,0)
ESTAB   0   0   127.0.0.1:5024   127.0.0.1:52658 users:(("servidor",pid=136554,fd=5)) timer:(keepalive,28sec,0)
ESTAB   0   0   127.0.0.1:5024   127.0.0.1:52650 users:(("servidor",pid=136554,fd=4)) timer:(keepalive,28sec,0)
ESTAB   0   0   127.0.0.1:52650   127.0.0.1:5024  users:(("cliente",pid=136556,fd=3)) timer:(keepalive,28sec,0)
ESTAB   0   0   127.0.0.1:52658   127.0.0.1:5024  users:(("cliente",pid=136557,fd=3)) timer:(keepalive,28sec,0)
ESTAB   0   0   127.0.0.1:52662   127.0.0.1:5024  users:(("cliente",pid=136558,fd=3)) timer:(keepalive,28sec,0)
```

`NLWP = 1 + 3`: un hilo principal y uno por cliente. El socket de escucha sigue
en `LISTEN` y hay una conexión por cliente (cada una aparece desde sus dos
extremos).

Durante tres consultas simultáneas:

```text
$ ps -L -o pid,tid,stat,pcpu,wchan:24 -p 136554
    PID     TID STAT %CPU WCHAN
 136554  136554 S<l   0.0 inet_csk_accept
 136554  136559 R<l  23.3 -
 136554  136560 R<l  23.5 -
 136554  136561 R<l  22.8 -

$ lsof -nP -a -p 136554 -d 0-99
COMMAND     PID  USER   FD   TYPE             DEVICE  SIZE/OFF    NODE NAME
servidor 136554 gguio    0u  unix 0x0000000000000000       0t0  437677 type=STREAM (CONNECTED)
servidor 136554 gguio    1w   REG              259,5       317 6170043 …/srv_5024.log
servidor 136554 gguio    2w   REG              259,5       317 6170043 …/srv_5024.log
servidor 136554 gguio    3u  IPv4             432924       0t0     TCP *:5024 (LISTEN)
servidor 136554 gguio    4u  IPv4             432925       0t0     TCP 127.0.0.1:5024->127.0.0.1:52650 (ESTABLISHED)
servidor 136554 gguio    5u  IPv4             432926       0t0     TCP 127.0.0.1:5024->127.0.0.1:52658 (ESTABLISHED)
servidor 136554 gguio    6u  IPv4             432927       0t0     TCP 127.0.0.1:5024->127.0.0.1:52662 (ESTABLISHED)
servidor 136554 gguio    8r   REG              259,5 536871155 6833257 …/practica01/Tasas_…_part_000.csv
servidor 136554 gguio    9r   REG              259,5 536871155 6833257 …/practica01/Tasas_…_part_000.csv
servidor 136554 gguio   10r   REG              259,5 536871155 6833257 …/practica01/Tasas_…_part_000.csv

$ grep -E '^(Threads|VmRSS)' /proc/136554/status
VmRSS:	    1792 kB
Threads:	4
```

```text
$ top -H -b -d 0.3 -n 2 -p 136554 | awk '/^top -/{i++} i==2'
Threads:   4 total,   3 running,   1 sleeping,   0 stopped,   0 zombie
    PID USER      PR  NI    VIRT    RES    SHR S  %CPU  %MEM     TIME+ COMMAND
 136559 gguio     17  -3  223920   1804   1588 R  99.9   0.0   0:01.43 servidor
 136560 gguio     17  -3  223920   1804   1588 R  99.9   0.0   0:01.43 servidor
 136561 gguio     17  -3  223920   1804   1588 R  99.9   0.0   0:01.43 servidor
 136554 gguio     17  -3  223920   1804   1588 S   0.0   0.0   0:00.00 servidor
```

Los tres hilos de atención están en `R` y el principal sigue en `accept()`.
`lsof` muestra **tres descriptores distintos (8, 9 y 10) sobre el mismo CSV**,
uno por cada `fopen()`. La memoria residente se mantiene en torno a 1,8 MB
frente a un archivo de 512 MiB. El `%CPU` de `ps` es un promedio de la vida del
hilo; `top` muestra el uso reciente. `VIRT` es mucho mayor que `RES` porque
cuenta espacio de direcciones reservado, no memoria residente.

Veinte ciclos de conectar, consultar y terminar:

```text
inicio: fds=4 hilos=1
$ grep -E 'VmRSS|VmHWM' /proc/136410/status
VmHWM:	    1992 kB
VmRSS:	    1992 kB
ciclos ok=20
fin: fds=4 hilos=1
$ grep -E 'VmRSS|VmHWM' /proc/136410/status
VmHWM:	    1992 kB
VmRSS:	    1992 kB
rc servidor: 0
```

Los descriptores y los hilos vuelven al valor inicial y `VmRSS` no crece.

### 9.4 `ipcs` no aplica

Con un servidor y un cliente activos:

```text
$ ipcs -a

------ Message Queues --------
key        msqid      owner      perms      used-bytes   messages

------ Shared Memory Segments --------
key        shmid      owner      perms      bytes      nattch     status

------ Semaphore Arrays --------
key        semid      owner      perms      nsems

$ ipcs -m -p

------ Shared Memory Creator/Last-op PIDs --------
shmid      owner      cpid       lpid
```

La práctica 2 usa sockets TCP y `pthread`; no hay memoria compartida, colas ni
semáforos System V, y por eso `ipcs` no muestra objetos. Los sockets se observan
con `ss`, `lsof` y `/proc`.

### 9.5 Page cache: matiz importante

El programa **nunca** carga los 512 MiB en memoria. Sin embargo, después de la
primera consulta el kernel puede conservar el archivo en la **page cache**; las
consultas siguientes pueden servirse desde RAM sin leer el disco físico. Eso no
es memoria del proceso: `VmRSS` sigue en ~1,8 MB.

Para no confundir ambos conceptos, la evidencia correcta es:

- `VmRSS` constante en `/proc/<PID>/status`;
- `strace` mostrando `openat` + lecturas de 4 KiB + `close` en **cada** consulta;
- si se tiene root y se quiere forzar lectura física:
  `echo 3 > /proc/sys/vm/drop_caches` antes de una consulta.

No se presentan tiempos inventados ni se afirma que cada consulta lea del disco
físico.

### 9.6 Prueba en dos computadores

| | Cliente | Servidor |
|---|---|---|
| Equipo | laptop `pop-os` (Lenovo IdeaPad) | `pve`, máquina física (`systemd-detect-virt` = `none`) |
| Sistema | Pop!_OS 24.04, x86-64 | Proxmox VE (Debian, glibc 2.41), x86-64 |
| Programa | `./cliente`, compilado con `make` | `servidor`, ver abajo |

- `pve` no tiene `make` y no se instaló nada en él. El servidor se compiló en la
  laptop, desde el commit `d63adca`, con
  `gcc -Wall -Wextra -O2 -static servidor.c -o servidor -pthread`. La suma
  SHA-256 del binario y la del CSV coincidían en ambos equipos.
- El servidor se ejecutó **sin privilegios**, como `nobody`
  (`setpriv --reuid=nobody --regid=nogroup --clear-groups`).
- Se lanzó dentro de `script`, que le da una terminal virtual: un binario
  estático ignora `stdbuf`, y así el registro se escribe línea a línea.
- Los varios clientes fueron **varios procesos en la misma laptop**, controlados
  por un script. El cable lo desconectó una persona.
- Al terminar se eliminaron de `pve` el binario, el CSV y los registros.

**Ruta de red.** Ambos equipos están en la misma red doméstica, pero Tailscale
estaba activo en la laptop y la conexión **no fue directa**: la laptop sale por
`tailscale0` y `pve` ve como origen `192.168.10.105`, un tercer equipo de la red
que actúa como enrutador de subred de Tailscale. El puerto de origen es el mismo
en ambos extremos.

En los bloques se redujeron espacios, se abreviaron las llamadas `clone3`, se
omitieron cabeceras de memoria de `top` y una línea `TIME-WAIT` de la
comprobación previa del puerto. El prefijo `pve$` o `laptop$` indica dónde se
ejecutó cada comando; `$SP` es el PID del servidor.

#### Resultados

| # | Prueba | Resultado |
|---|---|---|
| D1 | Seis consultas en una conexión | Mismos totales que en local: `7`: 529 532; `99999`: 0; (`7`, `25/09/2026`, `11001`): 2 570; `1`: 465 798; fecha: 120 423; municipio: 188 933 |
| D2 | Sockets en ambos equipos | `LISTEN` en `pve` y una conexión establecida vista desde cada extremo, con keepalive |
| D3 | Tres clientes callados | `NLWP = 4` |
| D4 | Tres consultas simultáneas y `strace -f -p` | Tres hilos en `R`, tres descriptores sobre el CSV, `VmRSS` por debajo de 1 MB. En la traza de una consulta a la entidad `7`: 131 072 lecturas de 4096 B, una de 243, una de 0 y 21 `sendto` |
| D5 | `kill -9` inactivo y durante una búsqueda | En ambos el servidor registró `Cliente desconectado` (`recv() == 0`), liberó el hilo y siguió atendiendo. En local, el segundo caso dio `Broken pipe`: depende del momento |
| D6 | Cable de la laptop desconectado con un cliente callado | `recv: Connection timed out` 33 s después de desconectar; el hilo terminó y el servidor siguió |
| D7 | `SIGINT` al servidor con tres clientes | Tres cierres, «Servidor terminado.», código 0 y puerto libre |

#### D2: la conexión vista desde ambos equipos

```text
laptop$ ip route get 192.168.10.100 | head -1
192.168.10.100 dev tailscale0 table 52 src 100.69.237.24 uid 1000

pve$ ss -tanpo '( sport = :5000 )'
State  Recv-Q Send-Q  Local Address:Port   Peer Address:Port Process
LISTEN 0   16   0.0.0.0:5000   0.0.0.0:*   users:(("servidor",pid=3171850,fd=3))
ESTAB  0   0   192.168.10.100:5000 192.168.10.105:55034 users:(("servidor",pid=3171850,fd=5)) timer:(keepalive,26sec,0)

laptop$ ss -tanpo '( dport = :5000 )'
State   Recv-Q Send-Q Local Address:Port   Peer Address:PortProcess
ESTAB   0   0   100.69.237.24:55034 192.168.10.100:5000 users:(("cliente",pid=137650,fd=3)) timer:(keepalive,26sec,0)
```

#### D3 y D4: hilos y descriptores

```text
pve$ ps -L -o pid,tid,user,stat,wchan:24,cmd -p $SP
    PID     TID USER     STAT WCHAN                    CMD
3171850 3171850 nobody   Ssl+ inet_csk_accept          ./servidor 5000 datos.csv
3171850 3172198 nobody   Ssl+ wait_woken               ./servidor 5000 datos.csv
3171850 3172200 nobody   Ssl+ wait_woken               ./servidor 5000 datos.csv
3171850 3172201 nobody   Ssl+ wait_woken               ./servidor 5000 datos.csv

pve$ pstree -p $SP
servidor(3171850)-+-{servidor}(3172198)
                  |-{servidor}(3172200)
                  `-{servidor}(3172201)

pve$ ss -tanpo '( sport = :5000 )'
State  Recv-Q Send-Q  Local Address:Port   Peer Address:Port Process
LISTEN 0   16   0.0.0.0:5000   0.0.0.0:*   users:(("servidor",pid=3171850,fd=3))
ESTAB  0   0   192.168.10.100:5000 192.168.10.105:50412 users:(("servidor",pid=3171850,fd=6)) timer:(keepalive,27sec,0)
ESTAB  0   0   192.168.10.100:5000 192.168.10.105:50402 users:(("servidor",pid=3171850,fd=4)) timer:(keepalive,26sec,0)
ESTAB  0   0   192.168.10.100:5000 192.168.10.105:50406 users:(("servidor",pid=3171850,fd=5)) timer:(keepalive,26sec,0)
```

Durante tres consultas simultáneas:

```text
pve$ ps -L -o pid,tid,stat,pcpu,wchan:24 -p $SP; lsof -nP -a -p $SP -d 0-99; grep -E '^(Threads|VmRSS)' /proc/$SP/status
    PID     TID STAT %CPU WCHAN
3171850 3171850 Ssl+  0.0 inet_csk_accept
3171850 3172198 Rsl+  4.7 -
3171850 3172200 Rsl+  4.8 -
3171850 3172201 Rsl+  4.9 -
COMMAND      PID   USER FD   TYPE    DEVICE  SIZE/OFF    NODE NAME
servidor 3171850 nobody  0u   CHR     136,0       0t0       3 /dev/pts/0
servidor 3171850 nobody  1u   CHR     136,0       0t0       3 /dev/pts/0
servidor 3171850 nobody  2u   CHR     136,0       0t0       3 /dev/pts/0
servidor 3171850 nobody  3u  IPv4 186828090       0t0     TCP *:5000 (LISTEN)
servidor 3171850 nobody  4u  IPv4 186826583       0t0     TCP 192.168.10.100:5000->192.168.10.105:50402 (ESTABLISHED)
servidor 3171850 nobody  5u  IPv4 186834614       0t0     TCP 192.168.10.100:5000->192.168.10.105:50406 (ESTABLISHED)
servidor 3171850 nobody  6u  IPv4 186834616       0t0     TCP 192.168.10.100:5000->192.168.10.105:50412 (ESTABLISHED)
servidor 3171850 nobody  8r   REG     252,1 536871155 1974968 /var/tmp/so-practica2/datos.csv
servidor 3171850 nobody  9r   REG     252,1 536871155 1974968 /var/tmp/so-practica2/datos.csv
servidor 3171850 nobody 10r   REG     252,1 536871155 1974968 /var/tmp/so-practica2/datos.csv
VmRSS:	     948 kB
Threads:	4
```

```text
pve$ top -H -b -d 0.2 -n 2 -p $SP | awk '/^top -/{i++} i==2'
Threads:   4 total,   3 running,   1 sleeping,   0 stopped,   0 zombie
    PID USER      PR  NI    VIRT    RES    SHR S  %CPU  %MEM     TIME+ COMMAND
3172200 nobody    20   0  222340    956    808 R  95.2   0.0   0:01.84 servidor
3172201 nobody    20   0  222340    956    808 R  90.5   0.0   0:01.84 servidor
3172198 nobody    20   0  222340    956    808 R  85.7   0.0   0:01.86 servidor
3171850 nobody    20   0  222340    956    808 S   0.0   0.0   0:00.00 servidor
```

#### D6: corte de red

Estado del cable anotado en la laptop (`carrier=0` es desconectado; estuvo así
2 min 15 s). Los relojes de ambos equipos coincidían al segundo:

```text
21:15:21 carrier=1
21:19:00 carrier=0
21:21:15 carrier=1
```

Registro tomado cada segundo en `pve` con `ss -o` (líneas seleccionadas). El
último número del temporizador cuenta las sondas **sin respuesta**:

```text
21:18:59 hilos=2 ESTAB 192.168.10.100:5000 192.168.10.105:46090 timer:(keepalive,18sec,0)
21:19:00 hilos=2 ESTAB 192.168.10.100:5000 192.168.10.105:46090 timer:(keepalive,17sec,0)
21:19:17 hilos=2 ESTAB 192.168.10.100:5000 192.168.10.105:46090 timer:(keepalive,139ms,0)
21:19:18 hilos=2 ESTAB 192.168.10.100:5000 192.168.10.105:46090 timer:(keepalive,4.330sec,1)
21:19:23 hilos=2 ESTAB 192.168.10.100:5000 192.168.10.105:46090 timer:(keepalive,4.366sec,2)
21:19:28 hilos=2 ESTAB 192.168.10.100:5000 192.168.10.105:46090 timer:(keepalive,4.403sec,3)
21:19:32 hilos=2 ESTAB 192.168.10.100:5000 192.168.10.105:46090 timer:(keepalive,335ms,3)
21:19:33 hilos=1
21:19:33 LOG: recv: Connection timed out
21:19:33 LOG: Cliente (fd 4) desconectado por error de red.
```

Traza simultánea (`strace -f -tt`):

```text
3171850 21:15:15.317111 accept(3, NULL, NULL) = 4
3171850 21:15:16.325140 clone3(…)
3173696 21:15:16.325308 recvfrom(4,  <unfinished ...>
3171850 21:15:16.325320 accept(3, NULL, NULL <unfinished ...>
3173696 21:19:33.195382 <... recvfrom resumed>0x77c02ad62790, 52, 0, NULL, NULL) = -1 ETIMEDOUT (Connection timed out)
3173696 21:19:33.195741 close(6)        = 0
3173696 21:19:33.195823 close(4)        = 0
3173696 21:19:33.195941 +++ exited with 0 +++
```

El cliente estaba callado, así que no había datos en vuelo. Tras el corte, tres
sondas quedaron sin respuesta y `recv()` retornó `ETIMEDOUT` a las 21:19:33. El
plazo de 45 s se cuenta desde la **última respuesta recibida**, anterior al
corte, no desde que se desconecta el cable; por eso aquí pasaron 33 s. La
detección funcionó también a través del equipo intermedio.

El `close(6)` anterior al `close(4)` es de `perror()`: glibc duplica la salida de
errores con `dup(2)`, escribe el mensaje y cierra la copia (comprobado con una
traza local que incluye `dup`). El número 5 no estaba disponible, aunque no
aparece en `/proc/<PID>/fd`: es coherente con que Linux reserva el descriptor
siguiente mientras el `accept()` del hilo principal está esperando.

#### D7: apagado con tres clientes conectados

Registro del servidor:

```text
Cliente conectado (fd 5).
Cliente conectado (fd 4).
Cliente conectado (fd 6).
Conexión cerrada por el apagado del servidor (fd 6).
Conexión cerrada por el apagado del servidor (fd 4).
Conexión cerrada por el apagado del servidor (fd 5).
Servidor terminado.

Script done on 2026-11-29 21:23:13-05:00 [COMMAND_EXIT_CODE="0"]
```

Traza:

```text
3171850 21:23:13.091646 <... accept resumed>) = ? ERESTARTSYS (To be restarted if SA_RESTART is set)
3171850 21:23:13.091812 --- SIGINT {si_signo=SIGINT, si_code=SI_USER, si_pid=3184631, si_uid=0} ---
3171850 21:23:13.091845 shutdown(3, SHUT_RDWR) = 0
3171850 21:23:13.092155 close(3)        = 0
3171850 21:23:13.092189 shutdown(6, SHUT_RDWR) = 0
3184597 21:23:13.092251 <... recvfrom resumed>"", 52, 0, NULL, NULL) = 0
3171850 21:23:13.092295 shutdown(4, SHUT_RDWR <unfinished ...>
3184596 21:23:13.092334 <... recvfrom resumed>"", 52, 0, NULL, NULL) = 0
3171850 21:23:13.092353 <... shutdown resumed>) = 0
3171850 21:23:13.092372 shutdown(5, SHUT_RDWR) = 0
3184595 21:23:13.092432 <... recvfrom resumed>"", 52, 0, NULL, NULL) = 0
3184595 21:23:13.092497 close(5)        = 0
3184596 21:23:13.092567 close(4)        = 0
3184597 21:23:13.092618 close(6)        = 0
3184595 21:23:13.092670 +++ exited with 0 +++
3184596 21:23:13.092706 +++ exited with 0 +++
3184597 21:23:13.092825 +++ exited with 0 +++
3171850 21:23:13.092832 +++ exited with 0 +++
```

El manejador corta la escucha; el principal la cierra y hace `shutdown()` de
cada cliente; cada `recvfrom` retorna 0, cada hilo cierra su descriptor y
termina, y al final sale el proceso. En la laptop, el cliente que después
intentó consultar mostró `El servidor terminó inesperadamente.` y salió con
código 1.

#### Cómo repetirla en la sustentación

1. En PC-A: `hostname -I` para conocer su IP; `make` y `./servidor 5000`.
2. En PC-B: `ping <IP-A>`; `./cliente <IP-A> 5000`.
3. `ss -tanpo | grep 5000` en ambos. Anotar la IP de origen que ve PC-A.
4. Conectar dos o más clientes y mostrar `ps -L -p <PID-servidor>`.
5. `kill -9` a un cliente y comprobar que el servidor sigue atendiendo.
6. Con un cliente callado, cortar la red de PC-B durante más de un minuto
   (cable y Wi-Fi). En PC-A debe aparecer un error de red y desaparecer el hilo.
7. `Ctrl+C` en el servidor: un cierre por cliente y «Servidor terminado.».

Ambos computadores deben ser Linux x86-64 y usar el **mismo commit**. Si no
conecta, revisar que estén en la misma red, el firewall y que el servidor
escuche en `0.0.0.0`.

## 10. Uso de herramientas de IA

Se utilizó un asistente de IA (opencode) de forma significativa como apoyo para
el diseño, la escritura del código, las pruebas y la redacción de este
documento. Después se usó otro (Claude Code), también de forma significativa:
revisó la entrega, escribió los cambios de keepalive, apagado ordenado, señales
y validación de entradas, ejecutó las pruebas de la sección 8, obtuvo las
capturas de la sección 9 y actualizó la documentación. La prueba en dos
computadores también la condujo Claude Code (desplegó el servidor por SSH, lanzó
los clientes y recogió la evidencia); un integrante eligió el servidor y
desconectó el cable. Cada integrante debe revisar, poder explicar y poder
modificar todo el código; la sustentación es individual.

## 11. Guía de estudio para la sustentación y el parcial

### Sockets y TCP

- **Socket y descriptor**: `socket()` devuelve un `int`, igual que `open()`. Es
  una entrada en la tabla de descriptores del proceso; en `/proc/<PID>/fd`
  aparece como `socket:[inode]`. Por eso `recv`, `send` y `close` funcionan
  sobre él.
- **`socket` → `bind` → `listen` → `accept`**: `socket` crea el extremo;
  `bind` fija IP y puerto; `listen` crea la cola de conexiones pendientes;
  `accept` bloquea hasta que llega una y devuelve **otro** descriptor para ese
  cliente. `fd_escucha` no se cierra al atender a un cliente.
- **`connect`**: el cliente no hace `bind`; el kernel le asigna un puerto
  efímero. `connect` inicia la conexión TCP.
- **`INADDR_ANY` vs `127.0.0.1`**: `0.0.0.0` escucha en todas las interfaces;
  `127.0.0.1` solo admite conexiones locales. La práctica exige dos
  computadores, por eso se usa `INADDR_ANY`.
- **`accept()` bloqueante**: si no hay conexiones en la cola, el hilo principal
  duerme (`State: S`, `wchan: inet_csk_accept`). No consume CPU y no impide que
  los hilos de atención trabajen.
- **`recv()` sin datos**: el hilo de atención duerme (`wait_woken`), sin CPU.
  Si el cliente queda en silencio, solo se bloquea ese hilo.
- **Menos bytes de los pedidos**: TCP entrega un flujo, no mensajes. `recv`
  puede devolver un fragmento; `recibir_todo` acumula hasta completar el
  tamaño fijo. `send` también puede escribir parcialmente; `enviar_todo`
  repite.
- **Fin de respuesta**: el cliente sabe que terminó porque recibe `FIN` (o
  `ERROR`), no porque se cierre el socket. La conexión se reutiliza para más
  consultas.
- **Cerrar `fd_cliente` vs `fd_escucha`**: cerrar el primero termina una
  conversación; cerrar el segundo dejaría de aceptar clientes nuevos.

### Hilos y concurrencia

- **Un hilo por cliente**: si el principal recorriera el CSV, dejaría de hacer
  `accept()` y un cliente lento frenaría a todos. Cada hilo aísla la espera de
  su `recv()` y su búsqueda.
- **Proceso vs hilo**: los hilos comparten código, datos globales, heap y
  descriptores; tienen pila, TID y estado de bloqueo propios.
- **Compartido/privado**: ver tabla de la sección 6. El CSV es de solo lectura;
  cada hilo tiene su `fd`, su `res`, su `FILE*` y su buffer de `getline()`.
- **`join` vs `detach`**: `join` espera y recoge el estado; `detach` hace que
  glibc/NPTL recupere pila y estructuras al terminar el hilo. Hacer `join` en el
  ciclo de `accept()` bloquearía la aceptación. Aquí se usa `detach`.
- **Condiciones de carrera evitadas**: pasar `&fd_cliente` local (se usa
  `malloc`), `static struct resultado` (se usa automática) y un `FILE*` global
  con cursor compartido (cada hilo abre su propio archivo). Por eso el CSV no
  necesita mutex.
- **Dónde sí hay mutex**: en la lista de clientes activos, que modifican varios
  hilos. La variable de condición permite al principal esperar, al apagar, a que
  quede vacía.
- **Señales y herencia de la máscara**: una señal de proceso va a cualquier
  hilo que no la bloquee, no siempre al principal. La máscara se hereda en
  `pthread_create()`, así que el principal bloquea `SIGINT`/`SIGTERM` **antes**
  de crear el hilo y las desbloquea después: el hilo nace bloqueado y el
  manejador corre siempre en el principal (no se usa `SA_RESTART`). Bloquearlas
  dentro del hilo dejaría una ventana; este orden la elimina.
- **`shutdown()` en el manejador**: hace fallar el `accept()` aunque la señal
  llegue justo antes de la llamada. Después, el principal usa `shutdown()` en
  cada cliente para despertar a los hilos bloqueados.

### Conexiones, errores y recursos

- **`recv() == 0`**: llegó el FIN del otro extremo. Es la desconexión remota. No
  prueba que el programa cliente saliera bien: tras un `kill -9`, el FIN lo envía
  su kernel.
- **Desconexión normal**: llega `TERMINAR`. **Remota**: `recv() == 0`.
  **Inesperada**: `recv`/`send` devuelve `-1` con `ECONNRESET`, `EPIPE` o
  `ETIMEDOUT`.
- **Sin red**: no llega nada; el keepalive es lo que convierte ese silencio en
  `ETIMEDOUT`. Un cliente callado pero con red sigue conectado.
- **`SIGPIPE`**: si no se ignorara, un `send()` a un cliente caído mataría todo
  el proceso servidor. Con `SIG_IGN`, el error es local (`EPIPE`) y termina solo
  ese hilo.
- **Liberación**: `retirar_cliente()` (`close` y `free`) en la salida única del
  hilo; `fclose`/`free(linea)` en `buscar`; `freeaddrinfo` y `close` en el
  cliente; `close(fd_escucha)` al salir y espera de los hilos activos; pilas por
  `detach`.
- **Prueba de no fuga**: `/proc/<PID>/fd` y `ps -L` se mantienen en 4 fds y 1
  hilo tras 20 ciclos.

### Linux y observación

- `ps`/`pstree`: PID, PPID, estado, hilos.
- `/proc/<PID>/fd`: descriptores y sockets; `/proc/<PID>/task/<TID>/wchan`:
  dónde duerme cada hilo; `/proc/<PID>/status`: `State`, `Threads`, `VmRSS`.
- `lsof -nP -p <PID>`: descriptores y conexiones TCP.
- `strace -f`: llamadas al sistema; `-f` sigue los hilos (`clone3`).
- `ss -tanp`: `LISTEN`, `ESTABLISHED`, `TIME-WAIT`.
- `top -H -p <PID>`: CPU por hilo; un servidor ocioso está ~0 %.
- `ipcs`: no aplica a sockets/pthread.
- **Page cache**: el kernel puede cachear el CSV; no es memoria del proceso.
  La evidencia de que el programa no lo carga es `VmRSS` bajo + `openat/read/
  close` por consulta.

## 12. Preguntas posibles del docente

| Pregunta | Respuesta breve |
|---|---|
| ¿Qué es un socket en Linux? | Un descriptor más (`int`) que apunta a una estructura de socket del kernel; se usa con `send`/`recv`/`close`. |
| ¿Qué hace `accept()`? | Espera una conexión en la cola de `listen()` y devuelve un descriptor nuevo para ese cliente; `fd_escucha` sigue libre. |
| ¿Por qué `INADDR_ANY`? | Para escuchar en todas las interfaces y permitir conexiones de otro computador; `127.0.0.1` solo sirve en local. |
| ¿Por qué el cliente no hace `bind()`? | El kernel le asigna un puerto efímero al conectar; solo el servidor necesita un puerto conocido. |
| ¿Por qué `accept()` bloquea y no es problema? | Bloquea si no hay conexiones; al llegar una crea un hilo y vuelve a `accept()`. El trabajo lo hace otro hilo. |
| ¿Qué pasa si `recv()` no tiene datos? | El hilo duerme en el kernel (`S`, `wait_woken`), sin CPU; los demás hilos siguen. |
| ¿Por qué `recv()` puede devolver menos bytes? | TCP es un flujo de bytes; el kernel entrega lo disponible. Por eso `recibir_todo` completa el tamaño fijo. |
| ¿Un `send()` equivale a un `recv()`? | No. Ambos pueden ser parciales; por eso hay bucles en los dos sentidos. |
| ¿Cómo sabe el cliente que terminó la respuesta? | Por el mensaje `FIN` (o `ERROR`), no por el cierre del socket. |
| ¿Qué significa `recv() == 0`? | Llegó el FIN: el otro extremo cerró su socket, él mismo o su kernel al morir el proceso. |
| ¿Cómo distingue las tres desconexiones? | Normal: `TERMINAR`; remota: `recv()==0`; inesperada: `-1` con `ECONNRESET`/`EPIPE`/`ETIMEDOUT`. |
| Si hago `kill -9` al cliente, ¿por qué dice «Cliente desconectado»? | Su kernel cierra el socket y, si no quedaban datos pendientes, envía un FIN: `recv()==0`. Si el servidor aún le estaba enviando, puede aparecer `EPIPE` o `ECONNRESET`. |
| ¿Y si desconecto el cable? | No llega FIN ni RST. El keepalive deja de recibir respuesta y `recv()` falla con `ETIMEDOUT` en unas decenas de segundos. |
| ¿El keepalive expulsa a un cliente que no consulta? | No: su kernel contesta las sondas. Solo cae si no responde. |
| ¿Qué pasaría sin ignorar `SIGPIPE`? | Un `send` a un cliente caído terminaría todo el proceso servidor. |
| ¿Por qué se bloquean las señales **antes** de `pthread_create()` y no dentro del hilo? | Porque la máscara se hereda en el momento de crear el hilo. Si el hilo las bloqueara al empezar a ejecutarse, existiría una ventana en la que un `Ctrl+C` caería en su `recv()`; el `accept()` del principal no recibiría `EINTR` y el servidor parecería colgado hasta el siguiente cliente. |
| ¿Un `Ctrl+C` interrumpe el `recv()` de los hilos de atención? | La señal no: nacen con `SIGINT`/`SIGTERM` bloqueadas. Los despierta después el `shutdown()` que el principal hace sobre cada socket; luego espera a que todos liberen. |
| ¿Por qué `shutdown()` dentro del manejador? | Si la señal llegara entre `while (!terminar)` y `accept()`, solo con la bandera el `accept()` se dormiría. Con el socket cortado, falla igualmente (comportamiento de Linux). |
| ¿Por qué `atomic_int` y no `volatile sig_atomic_t`? | Los hilos también leen la bandera; `volatile` no evita una carrera entre hilos. El atómico *lock-free* sirve entre hilos y en el manejador. |
| ¿Por qué `shutdown()` y no `close()` para los clientes? | `shutdown()` despierta al hilo bloqueado y no libera el número de descriptor; el `close()` lo sigue haciendo su dueño. |
| ¿Para qué la variable de condición? | Para que el principal duerma, sin gastar CPU, hasta que la lista quede vacía. `pthread_cond_wait()` suelta el mutex mientras espera y se revisa en un `while`. |
| ¿Por qué el validador de puerto está en `comun.h`? | Es la única regla para ambos extremos: si cliente y servidor aceptaran puertos distintos, `bind()`/`htons()` y `getaddrinfo()`/`connect()` no coincidirían. |
| ¿Por qué no hay mutex en el CSV? | Cada hilo hace su propio `fopen`: el kernel le da un offset independiente; el archivo es de solo lectura. |
| ¿Por qué `detach` y no `join`? | `join` en el ciclo de `accept()` bloquearía la aceptación; con `detach`, glibc/NPTL recupera los recursos del hilo al terminar. |
| ¿Qué se comparte y qué es privado? | Comparten CSV de solo lectura, constantes, `ruta`, `terminar` y la lista de clientes (con mutex); cada hilo tiene su fd, `res`, `FILE*` y pila. |
| ¿Cómo se liberan los recursos? | `close`/`free` en `retirar_cliente()`, `fclose`/`free` en `buscar`, `freeaddrinfo` en el cliente; al salir se cierra la escucha y se espera a los hilos. |
| ¿Qué es el page cache? | Caché del kernel para archivos; no es memoria del proceso. `VmRSS` sigue bajo. |
| Si cambio `MAX_RESULTADOS`, ¿qué cambia? | Solo el comportamiento del servidor: el cliente lee hasta `FIN` (`make` recompila ambos porque comparten `comun.h`). Cuidado: `struct resultado` vive en la pila del hilo y ocupa unos N × 512 bytes; con una pila de 8 MiB, cerca de 16 000 líneas la desbordaría. |
| ¿Cómo agrego un cuarto criterio? | Nueva constante `COL_*`; campo en `struct solicitud`; actualizar su `_Static_assert` (52 → 68) o no compila; añadirlo en `coincide()` (también el `i < 3`); pedirlo en `leer_criterios()`; en el servidor, forzar su `'\0'` y mostrarlo en el registro. Cambia el formato: hay que recompilar en **los dos** computadores. |
| Si cambio el protocolo a texto, ¿qué cambia? | Habría que sustituir `enviar_todo`/`recibir_todo` por lectura hasta `\n` y revisar que las líneas CSV no contengan saltos; el CSV verificado no los contiene. |
