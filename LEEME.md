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

La prueba física en dos computadores **sigue pendiente** (sección 9.6).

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

A11 y A12 simulan el corte sobre *loopback*; falta repetirlo entre dos equipos.

### 8.2 Con la versión anterior y el dataset real

> **Pendiente de repetir.** Esta tabla se obtuvo antes de añadir keepalive,
> apagado ordenado y validaciones. No describe necesariamente el código actual.

| # | Prueba | Resultado |
|---|---|---|
| T1 | `make clean && make` | `servidor` y `cliente` generados, sin advertencias; `-pthread` en el `Makefile` |
| T2 | Conexión por IP de LAN | Cliente conectado a `192.168.10.50:5020` (interfaz real, no `127.0.0.1`); falta la prueba física en dos PCs |
| T3 | Consulta válida (entidad `7`) | 20 registros mostrados de 529 532 coincidencias |
| T4 | Consulta sin coincidencias (`99999`) | `No se encontraron resultados.`; solo llegó `FIN(total=0)` |
| T5 | Tres consultas en la misma conexión | Tres respuestas correctas; un solo `ESTABLISHED` y un solo hilo de atención |
| T6 | Tres clientes simultáneos | `NLWP = 4` (principal + 3); tres conexiones `ESTABLISHED` |
| T7 | Cliente inactivo no bloquea | Otro cliente consultó con normalidad; el inactivo quedó en `recv()` |
| T8 | Desconexión con `TERMINAR` | El hilo desapareció (`NLWP` volvió a 1); el servidor siguió |
| T9 | `kill -9` a un cliente | El servidor siguió vivo; `NLWP` volvió a 1; un cliente nuevo fue atendido |
| T10 | Reconexión tras desconexión | Nueva conexión aceptada y consulta respondida |
| T11 | 20 ciclos conectar → consultar → terminar | fds = 4 y hilos = 1 al inicio y al final; `VmRSS` ≈ 1,8 MB |
| T12 | Observación con herramientas | `ps`, `ps -L`, `ss`, `lsof`, `/proc` y `strace` (sección 9) |
| T13 | `Ctrl+C` con un cliente conectado pero inactivo | `NLWP = 2` antes de la señal; el servidor salió de inmediato con `rc = 0` y registró «Servidor terminado.». Es la regresión del orden de bloqueo de señales de la sección 6: sin él, `accept()` no recibiría `EINTR` y el servidor quedaría esperando al siguiente cliente |

También se comprobó:

- Cliente sin servidor: `El servidor no está en ejecución.` y código 1.
- CSV inexistente al arrancar: el servidor no arranca.
- CSV borrado después de arrancar: el cliente recibe `ERROR` y puede seguir
  consultando; la conexión no se cierra.
- Host por nombre: `./cliente localhost 5033` funciona.
- Puerto inválido (`0`): se rechaza con mensaje.

## 9. Observaciones con herramientas de Linux

Las salidas siguientes son reales. Los PID y TID cambian en cada ejecución.

> **Pendiente antes de entregar: repetir las capturas con el código actual y el
> dataset real.** Corresponden a una versión anterior. Con la actual habrá
> diferencias, por ejemplo llamadas `setsockopt` tras cada `accept`, temporizadores
> de keepalive en `ss -to` y un `shutdown` al pulsar `Ctrl+C`. Además, el filtro
> `clone,accept4` de la tercera traza de 9.2 no incluye `accept` ni `clone3`,
> que son las llamadas que muestran las otras dos. Para las nuevas trazas usar:
>
> ```sh
> strace -f -o traza.log \
>   -e trace=accept,accept4,clone,clone3,recvfrom,sendto,openat,read,close,shutdown,setsockopt \
>   ./servidor 5000
> ss -tanpo     # -o muestra los temporizadores
> ```

En la columna `STAT` de `ps`, `S` es dormido, `<` indica prioridad alta (valor
*nice* negativo, heredado de la terminal desde la que se lanzó) y `l`,
multihilo.

### 9.1 Bloqueos diferenciados: `accept()` y `recv()`

Con el servidor ocioso, `accept()` duerme al hilo principal:

```text
$ ps -o pid,ppid,stat,wchan:24,nlwp,rss,cmd -p 127139
    PID    PPID STAT WCHAN                    NLWP   RSS CMD
 127139  127136 S<   inet_csk_accept             1  1680 ./servidor 5025 datos.csv

$ grep -E 'State|Threads|VmRSS' /proc/127139/status
State:  S (sleeping)
VmRSS:      1680 kB
Threads:    1
```

Con un cliente conectado pero sin enviar nada, aparece un hilo más. El principal
sigue en `accept()` y el hilo de atención está bloqueado esperando datos:

```text
$ ps -o pid,ppid,stat,wchan:24,nlwp,rss,cmd -p 127139
    PID    PPID STAT WCHAN                    NLWP   RSS CMD
 127139  127136 S<l  inet_csk_accept             2  1696 ./servidor 5025 datos.csv

$ ps -L -o pid,tid,stat,wchan:24,cmd -p 127139
    PID     TID STAT WCHAN                    CMD
 127139  127139 S<l  inet_csk_accept          ./servidor 5025 datos.csv
 127139  127148 S<l  wait_woken               ./servidor 5025 datos.csv

$ for t in /proc/127139/task/*; do echo "$(basename $t): $(cat $t/wchan)"; done
127139: inet_csk_accept
127148: wait_woken
```

`S` significa dormido; `l` indica que el proceso es multihilo. Ninguno de los
dos hilos consume CPU: están bloqueados en el kernel. El cliente inactivo no
impide que otro cliente consulte ni que el principal acepte conexiones.

### 9.2 `strace`: un hilo por conexión y el CSV leído desde disco

Traza de una conexión que solo envía `TERMINAR` (se filtraron las llamadas):

```text
$ strace -f -o obs_conn.log -e trace=clone3,accept,recvfrom,sendto,close ./servidor 5027 datos.csv
127530 accept(3, NULL, NULL)            = 4
127530 clone3({flags=CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|..., ...}, 88) = 127534
127530 accept(3, NULL, NULL <unfinished ...>
127534 recvfrom(4, "\1\0\0\0...", 52, 0, NULL, NULL) = 52
127534 close(4)                         = 0
127534 +++ exited with 0 +++
```

Se ve `accept()` devolviendo el descriptor 4, `clone3` creando el hilo 127534
(`clone3` es la llamada que usa glibc para `pthread_create`), el `recvfrom` de la
solicitud y el `close` del descriptor. Mientras el hilo atiende, el principal
queda de nuevo bloqueado en `accept()`.

Traza de una consulta a la entidad `7` (se filtraron `openat`, `close`, `sendto`
y `recvfrom`; las lecturas se resumen aparte):

```text
$ strace -f -o obs_send.log -e trace=clone3,accept,recvfrom,sendto,openat,close ./servidor 5032 datos.csv
127631 accept(3, NULL, NULL)            = 4
127631 clone3({...})                    = 127637
127637 recvfrom(4, "\0\0\0\0007\0\0\0...", 52, 0, NULL, NULL) = 52
127637 openat(AT_FDCWD, "datos.csv", O_RDONLY) = 6
127637 close(6)                         = 0
127637 sendto(4, "\0\0\0\0...\"1\",\"BC-ESTABLEC"..., 528, 0, NULL, 0) = 528
... 20 mensajes REGISTRO ...
127637 sendto(4, "\1\0\0\0...|\24\10\0...", 528, 0, NULL, 0) = 528   <- FIN
127637 recvfrom(4, "\1\0\0\0...", 52, 0, NULL, NULL) = 52             <- TERMINAR
127637 close(4)                         = 0
```

Se contaron **21 `sendto`**: 20 `REGISTRO` + 1 `FIN`. El total de coincidencias
fue 529 532, pero solo se envían los primeros 20.

La traza completa de lecturas, con el mismo tipo de consulta, muestra el archivo
abierto con `openat` y leído por bloques de 4 KiB:

```text
$ strace -f -o obs_strace.log -e trace=clone,accept4,recvfrom,sendto,openat,read,close,futex ./servidor 5026 datos.csv
127197 openat(AT_FDCWD, "datos.csv", O_RDONLY) = 6
127197 read(6, "\"Tipo_Entidad\",\"Nombre_Tipo_Enti"..., 4096) = 4096
... (131 074 llamadas read; 131 072 devuelven 4096 B) ...
127197 read(6, "ino\",\"No aplica\",\"Consumo\",\"Sin "..., 4096) = 243
127197 read(6, "", 4096)                = 0
127197 close(6)                         = 0
127197 sendto(4, "\1\0\0\0...", 528, 0, NULL, 0) = 528
127197 recvfrom(4, "\1\0\0\0...", 52, 0, NULL, NULL) = 52
127197 close(4)                         = 0
```

El número de llamadas coincide con el tamaño del archivo:
`536 871 155 = 131 072 × 4096 + 243`. Hay 131 072 lecturas completas, una de
243 bytes y una final que devuelve 0. El proceso no tiene el CSV en su memoria:
solo una línea y el buffer de `stdio`.

### 9.3 Conexiones y recursos

Tres clientes conectados a la vez:

```text
$ ps -o nlwp= -p 127055
4

$ ps -L -o pid,tid,stat,wchan:24,cmd -p 127055
    PID     TID STAT WCHAN                    CMD
 127055  127055 S<l  inet_csk_accept          ./servidor 5024 datos.csv
 127055  127061 S<l  wait_woken               ./servidor 5024 datos.csv
 127055  127062 S<l  wait_woken               ./servidor 5024 datos.csv
 127055  127063 S<l  wait_woken               ./servidor 5024 datos.csv

$ ss -tanp | grep 5024
LISTEN   0   16   0.0.0.0:5024       0.0.0.0:*      users:(("servidor",pid=127055,fd=3))
ESTAB    0    0   127.0.0.1:5024     127.0.0.1:53352 users:(("servidor",pid=127055,fd=4))
ESTAB    0    0   127.0.0.1:53354    127.0.0.1:5024  users:(("cliente",pid=127057,fd=3))
ESTAB    0    0   127.0.0.1:5024     127.0.0.1:53354 users:(("servidor",pid=127055,fd=6))
ESTAB    0    0   127.0.0.1:53356    127.0.0.1:5024  users:(("cliente",pid=127058,fd=3))
ESTAB    0    0   127.0.0.1:5024     127.0.0.1:53356 users:(("servidor",pid=127055,fd=5))
```

`NLWP = 1 + 3`: un hilo principal y uno por cliente. El socket de escucha sigue
en `LISTEN` y hay un `ESTABLISHED` por conexión.

Descriptores con un cliente inactivo (`lsof`):

```text
$ lsof -nP -p 127139
COMMAND     PID  USER   FD   TYPE DEVICE SIZE/OFF    NODE NAME
servidor 127139 gguio    3u  IPv4 233223      0t0     TCP *:5025 (LISTEN)
servidor 127139 gguio    4u  IPv4 233224      0t0     TCP 127.0.0.1:5025->127.0.0.1:46220 (ESTABLISHED)
```

El CSV no aparece en `lsof` cuando el hilo está esperando; solo se abre durante
`buscar()` y se cierra al terminar la consulta. En la traza de `strace` se ve
ese intervalo: `openat(...datos.csv...) = 6`, lecturas y `close(6)`.

Veinte ciclos de conectar, consultar y terminar:

```text
inicio: fds=4 hilos=1
ciclos ok=20
fin:    fds=4 hilos=1
VmRSS:  1832 kB
```

Los descriptores y los hilos vuelven al valor inicial. Las conexiones que
aparecen en `TIME-WAIT` durante unos segundos son estado del kernel, no
descriptores del proceso.

### 9.4 `ipcs` no aplica

```text
$ ipcs -a
------ Message Queues --------
key  msqid  owner  perms  used-bytes  messages

------ Shared Memory Segments --------
key  shmid  owner  perms  bytes  nattch  status

------ Semaphore Arrays --------
key  semid  owner  perms  nsems
```

La práctica 2 usa sockets TCP y `pthread`; no hay memoria compartida, FIFO ni
semáforos System V. Por eso `ipcs` no muestra objetos del programa. Se incluye
para dejar constancia de que no se está reutilizando el mecanismo de la
práctica 1.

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

En este equipo se validó la conexión usando la IP de la interfaz de LAN
(`192.168.10.50`), que no es `127.0.0.1`. La prueba física en dos computadores
debe completarse así:

1. En PC-A: `ip addr` o `hostname -I` para conocer su IP; `./servidor 5000`.
2. En PC-B: `ping <IP-A>`; `./cliente <IP-A> 5000`.
3. Verificar en PC-A: `ss -tanp | grep 5000` debe mostrar `LISTEN` en
   `0.0.0.0:5000` y un `ESTABLISHED` con la IP de PC-B.
4. Verificar en PC-B: `ss -tanp | grep 5000` debe mostrar el `ESTABLISHED`
   hacia la IP de PC-A.
5. Si no conecta: comprobar misma red, firewall y que el servidor esté
   escuchando en `0.0.0.0`.
6. Conectar dos o más clientes y mostrar los hilos con
   `ps -L -p <PID-servidor>`.
7. Hacer `kill -9` a un cliente y comprobar que el servidor sigue atendiendo.
8. Con un cliente callado, cortar la red del PC-B (cable o Wi-Fi) durante más de
   un minuto. En PC-A debe aparecer `recv: Connection timed out` (u otro error
   de red) y desaparecer su hilo, tras unos 45 s.
9. Con clientes conectados, pulsar `Ctrl+C` en el servidor: debe registrar un
   cierre por cliente y «Servidor terminado.».

Ambos computadores deben ser Linux x86-64 y compilar el **mismo commit**.

No se incluyen salidas de esta prueba porque no se ejecutó en dos equipos
físicos; las salidas de la sección 9.1–9.3 sí son reales y corresponden a este
equipo.

## 10. Uso de herramientas de IA

Se utilizó un asistente de IA (opencode) de forma significativa como apoyo para
el diseño, la escritura del código, las pruebas y la redacción de este
documento. Después se usó otro (Claude Code), también de forma significativa:
revisó la entrega, escribió los cambios de keepalive, apagado ordenado, señales
y validación de entradas, ejecutó las pruebas de la sección 8.1 y actualizó la
documentación. Cada integrante debe revisar, poder explicar y poder modificar
todo el código; la sustentación es individual.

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
