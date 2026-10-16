# Guía de los bancos de pruebas

Guía de uso de los bancos de pruebas de la radio. Para el contexto de por qué
existen, ver §12 del `README.md` del proyecto.

---

## Lo primero: un solo comando

```bash
cd pruebas
./correr.sh
```

Devuelve `0` si han pasado los seis pasos y `1` en cuanto uno falla, parando
ahí. Se puede usar tal cual en un `git hook` o en un pipeline.

**No hace falta la placa, ni `arduino-cli`, ni que el firmware esté subido.**
Solo `python3`, `g++` y `node`. Se puede pasar en cualquier momento, incluso con
el proyecto recién descargado.

> No toques `ESP32_radio_web.ino` para hacer estas pruebas. Todo lo que hay aquí
> **lee** el sketch, o trabaja sobre una **copia** suya. Los bancos existen
> justamente para no tener que subir nada a la placa para comprobar que el
> firmware está bien.

---

## Qué hace cada paso

| Paso | Qué comprueba | Ficheros que usa |
|------|---------------|------------------|
| 1 | El JSON de `/status` es válido | `gen_test_status.py`, `validar_status.py` |
| 2 | El JavaScript de la web | `extract.py`, `test_web.js` |
| 3 | Que no haya más fallos de JSON | `barrer.py` |
| 4 | **Que los tres anteriores los detecten** | `romper.py`, `barrer.py` |
| 5 | El barrido circular de emisoras | `gen_test_barrido.py` |
| 6 | Que no entren letras de otro alfabeto | `barrer_caracteres_raros.py` |

### Paso 1. El JSON de `/status`, compilado de verdad

Saca del `.ino` la expresión `String json = …` y la función `escaparJson()`
**tal cual están escritas**, las envuelve en un `.cpp` autónomo, lo compila con
`g++` en el host y ejecuta la versión compilada con siete escenarios:

| Escenario | Para qué |
|---|---|
| `real-jazz-lounge` | La respuesta real que devolvió el dispositivo |
| `apagada` | Radio apagada, sin metadatos |
| `sin-audio` | Aviso de audio no vacío, que la web muestra en rojo |
| `adversarial` | Comillas, barras, acentos, salto de línea y un NUL |
| `sin-sincronizar-temporizador-caducado` | Reloj sin validar con el temporizador ya vencido |
| `sincronizado-temporizador-caducado` | El mismo, pero con la hora puesta |
| `encendida-sin-hora` | Radio sonando y **sin** hora NTP: es el caso que pinta el aviso ámbar |

De cada salida comprueba que sea JSON parseable, que estén las **16 claves de
primer nivel** y las **6 de `meta`**, y que `meta` sea un objeto.

Además de los valores de cada escenario, hay dos comprobaciones que cruzan casos:
que `dormir` **cambie** entre el escenario sin hora y el con hora (si no cambia, la
bandera de sincronización no se está mirando) y que `horaOk` también distinga los dos
(que es lo que hace que el aviso de la web aparezca o no; si saliera igual, el aviso
no aparecería nunca o aparecería siempre).

Que se compile el C++ de verdad no es un detalle de forma. Reimplementar la
concatenación en Python fue justo lo que **dio verde sobre un firmware roto**
durante el diagnóstico: la comilla de apertura de un literal de C++ es
delimitador, no contenido, y al copiarla a mano se producía un texto distinto
del que genera el firmware. Ver §4.9 del `README.md`.

### Paso 2. El JavaScript de la web

`extract.py` saca el `<script>` del propio sketch, y `test_web.js` lo ejecuta
contra un DOM simulado en 9 escenarios:

| Caso | Qué simula |
|---|---|
| 1 | Respuesta real del ESP32, radio apagada y sin metadatos |
| 2 | Radio encendida con metadatos ICy completos |
| 3 | La emisora no manda metadatos |
| 4 | `/status` no contesta: fallo de red real |
| 5 | `/status` contesta con HTTP 500, que no es una desconexión |
| 6 | Primera pulsación de ON con `/status` sin respuesta |
| 7 | HTTP 200 con JSON mal formado: fallo del firmware, no de red |
| 8 | Radio sonando pero **sin hora NTP**: el aviso ámbar tiene que salir |
| 9 | Respuesta **sin** el campo `horaOk` (firmware anterior): no se avisa |

El caso 7 es el que importa más: reproduce exactamente el fallo de §4.9, para
que la web no vuelva a diagnosticarlo como «Sin conexión con la radio».

El caso 8 comprueba tres cosas del aviso ámbar: que sale, que dice qué es lo que
deja de funcionar, y que **no** dice «la alarma no suena», porque eso no es cierto
(puede sonar tarde). El caso 9 comprueba lo contrario: sin el campo no se puede
saber, así que no se enseña nada.

Además, los casos 1, 2 y 3 comprueban que con `horaOk:true` el aviso **no** aparece.

El JavaScript se extrae del sketch y no de una copia aparte a propósito. Si se
probara una copia, el banco podría dar verde con la web rota.

### Paso 3. El barrido de las demás rutas

`barrer.py` busca en **todas** las rutas el mismo patrón que falló en
`/status`, porque un fallo así suele ser un patrón y no un descuido puntual.

La regla que comprueba es: en una concatenación que construye JSON, **si lo que
se acaba de emitir es un valor de texto, el literal siguiente tiene que empezar
por la comilla que lo cierra**. Si empieza directamente por la coma, el valor
anterior se queda abierto y el JSON no parsea.

```cpp
// bueno:  ... +  "\",\"meta\":{   empieza por la comilla
// roto:   ... +  ,\"meta\":{     empieza por la coma
```

Lo que emite un valor de texto es una llamada a `escaparJson(...)` o un literal
que ya acaba en comilla. Cualquier otra cosa —un `String(int)`, un `true`, el
`}` de un objeto— no lo es, y ahí una coma inicial es correcta y no se avisa.

### Paso 4. La prueba de la prueba

> **Un banco que nunca ha fallado no prueba nada.** Puede estar vigilando de
> verdad, o puede haberse quedado pasivo por un cambio en la expresión que
> extrae, y en ese caso daría verde con el firmware roto. La única forma de
> saber cuál de las dos cosas es romper el firmware a propósito y comprobar que
> el banco se entera.

`romper.py` reintroduce el bug de §4.9 en una **copia** del sketch
(`pruebas/roto.ino`), nunca en el fichero real. El paso 4 exige que `barrer.py`
**falle** y que además **señale la línea correcta**. El número no está escrito a
mano: `romper.py` lo calcula sobre el sketch real y se lo dice a `correr.sh`, de
modo que añadir o quitar líneas (por ejemplo, al documentar cosas nuevas) no
invalida el paso.

Si `romper.py` no encuentra la línea que busca, **aborta con un aviso en vez de
fingir que ha probado algo**. Ahí está leyendo: o el sketch ya está roto, o la
línea ha cambiado y hay que actualizar `CORRECTA` y `ROTA` en `romper.py`.

### Paso 5. El barrido circular de emisoras

`gen_test_barrido.py` saca del propio sketch la función `avanzarEmisoraCircular()`
(y el `indiceValido()` del que se sirve), y compila un `.cpp` autónomo con casos
límite. Es la lógica que usan a la vez los dos pulsadores de emisora y la ruta
`/cambiar`, y es la más fácil de romper sin que se note: con ocho emisoras
funciona casi cualquier fórmula.

| Bloque | Qué fija |
|---|---|
| Casos fijos | Lista vacía (`-1`), una sola emisora, salto del final al principio y del principio al final, con 5, 8 y 200 emisoras |
| La lista cambia | Un índice guardado que se queda fuera de rango porque se importó un `.m3u` más corto: el barrido debe partir de la primera |
| La vuelta entera | Con 1, 2, 3, 8 y 200 emisoras, dar la vuelta completa (en los dos sentidos) devuelve al punto de partida sin salirse de rango |

El caso «la lista cambia» es el que importa: es el requisito de que el barrido
se calcule siempre con el tamaño del momento. El bloque «la vuelta entera» es el
que caza el error clásico del módulo con negativos, que en C++ da índices
negativos si se escribe con un solo `%`. Para comprobarlo, el paso 5 compila el
**código real** extraído del sketch, no una reimplementación en Python.

---

## Correr un paso suelto

Cuando se está depurando, compensa ver la salida de un paso sin el resumen.

### Solo el JSON

```bash
python3 gen_test_status.py ../ESP32_radio_web.ino test_status.cpp
g++ -std=c++17 -o test_status test_status.cpp
python3 validar_status.py
```

Para ver el JSON crudo que genera el firmware, sin validarlo:

```bash
./test_status 0     # la respuesta real del dispositivo
./test_status 1     # radio apagada
./test_status 2     # error de audio
./test_status 3     # nombres de emisora con comillas y acentos
./test_status 4     # temporizador caducado, reloj SIN sincronizar
./test_status 5     # el mismo, ya sincronizado
./test_status 6     # radio sonando y sin hora: horaOk a false
```

### Solo el JavaScript

```bash
python3 extract.py ../ESP32_radio_web.ino final.js
node test_web.js final.js
```

### Solo el barrido, contra un sketch cualquiera

Útil para comprobar una versión antigua o una variante:

```bash
python3 barrer.py ../ESP32_radio_web.ino
python3 barrer.py otro_sketch.ino
```

`barrer.py` devuelve `0` si no encuentra nada, `1` si encuentra algo, `2` si no
puede leer el fichero.

### Solo el barrido circular de emisoras

```bash
python3 gen_test_barrido.py ../ESP32_radio_web.ino test_barrido.cpp
g++ -std=c++17 -o test_barrido test_barrido.cpp
./test_barrido
```

Devuelve `0` si todas las comprobaciones cuadran y `1` en cuanto una falla. Para
probar contra un sketch mutado a mano, pásale esa copia en lugar de
`../ESP32_radio_web.ino`: es la forma de comprobar que el banco se entera de un barrido
roto.

### Solo las letras raras

```bash
python3 barrer_caracteres_raros.py
python3 barrer_caracteres_raros.py ../README.md
```

Sin argumentos revisa **todo lo que git tiene versionado** (se sube a la raíz del
repositorio por su cuenta, que si no se quedaría en este directorio y se saltaría
el README, que es donde más se cuelan). Con argumentos revisa
solo esos ficheros.

Devuelve `0` si no hay ninguna, `1` si encuentra alguna, y `2` si no puede
localizar la raíz del repositorio. No busca «no-ASCII» sino bloques concretos
(cirílico, hebreo, árabe, devanagari, tailandés, kana, hangul y chino): el proyecto
usa tildes, `°`, `♪`, flechas y emojis a propósito, y esos no son el problema.

---

## Ficheros que genera, y por qué no están en git

`correr.sh` deja seis artefactos en este mismo directorio. Todos se
reconstruyen solos al volver a correrlo, y los seis están en `.gitignore`:

| Fichero | Qué es |
|---|---|
| `roto.ino` | Copia del sketch con el bug reintroducido a propósito |
| `test_status.cpp` | La expresión de `/status`, hecha C++ autocontenido |
| `test_status` | Ese `.cpp` compilado con `g++` en el host |
| `test_barrido.cpp` | La función del barrido circular, hecha C++ autocontenido |
| `test_barrido` | Ese `.cpp` compilado con `g++` en el host |
| `final.js` | El `<script>` de la web, extraído del propio sketch |

Para empezar de cero, basta con borrar los seis y correr `./correr.sh`.

---

## Cuándo hay que tocar algo

### Si se toca `/status` o `escaparJson()`

Correr `./correr.sh`. Es el paso 1, y es el que se entera.

Si además **cambia la forma de esa línea**, hay que actualizar `CORRECTA` y
`ROTA` en `romper.py`, o el paso 4 abortará avisando. Es preferible a que dé
vago: es el aviso de que el paso 4 ya no está probando lo que dice probar.

### Si se toca el HTML o el JavaScript

Correr `./correr.sh`. Es el paso 2.

### Si se toca el HTML pero no el JavaScript

Cuidado con la trampa de §11 del `README.md`: escribir en el sketch
`function nombre() {` produce una página en blanco, porque en el sketch esa
sintaxis es una declaración de función de C++, no un bloque de JavaScript.

### Si se añade una ruta nueva al servidor

Pasar `./correr.sh`, y luego `python3 barrer.py ../ESP32_radio_web.ino` para
comprobar que la ruta nueva construye el JSON bien. El paso 3 la mira, pero solo
dentro de las concatenaciones que empiezan por `json`, `cuerpo` o `respuesta`
seguido de `= "`. Si la nueva se llama de otra manera, `barrer.py` no la verá
y habría que añadir el nombre a la expresión `COMIENZO` de `barrer.py`.

### Si se toca el cambio de emisora (`/cambiar` o los pulsadores)

Correr `./correr.sh`. Es el paso 5, y el que se entera si el barrido deja de ser
circular, falla al ir hacia atrás o no aguanta una lista que cambia de tamaño.

Si se cambia **la forma** de `avanzarEmisoraCircular()` o de `indiceValido()` (por
ejemplo, parten una en varias líneas sin cerrar la llave en la misma línea), el
paso 5 avisa de que no ha podido extraerlas en vez de comprobar una copia vieja.

---

## Ficheros de este directorio

| Fichero | Para qué |
|---|---|
| `correr.sh` | **El punto de entrada.** Los seis pasos. |
| `gen_test_status.py` | Saca la expresión de `/status` y genera un `.cpp` |
| `validar_status.py` | Valida el JSON que produce ese `.cpp` compilado |
| `extract.py` | Saca el `<script>` del HTML que genera el sketch |
| `test_web.js` | 9 escenarios de la web sobre un DOM simulado |
| `barrer.py` | Busca el fallo de construcción de JSON en todas las rutas |
| `romper.py` | Rompe el sketch a propósito, **en una copia** |
| `gen_test_barrido.py` | Saca el barrido circular del sketch y genera un `.cpp` |
| `barrer_caracteres_raros.py` | Busca letras de alfabetos que no tocan en todo el repo |
| `GUIA.md` | Este documento |

### Qué acepta cada uno como argumento

| Fichero | Argumento | Si no se le pasa |
|---|---|---|
| `correr.sh` | ninguno | busca `../ESP32_radio_web.ino` |
| `gen_test_status.py` | sketch y salida `.cpp` | son obligatorios |
| `validar_status.py` | el ejecutable compilado | usa `./test_status` |
| `extract.py` | sketch y salida `.js` | son obligatorios |
| `test_web.js` | el fichero `.js` | es obligatorio |
| `barrer.py` | sketch | usa `../ESP32_radio_web.ino` |
| `romper.py` | sketch | usa `../ESP32_radio_web.ino` |
| `gen_test_barrido.py` | sketch y salida `.cpp` | son obligatorios |
| `barrer_caracteres_raros.py` | ninguno | usa `git ls-files` desde la raíz |

Los que usan `../ESP32_radio_web.ino` por defecto lo hacen **junto al propio script**,
no respecto al directorio de trabajo. Se pueden lanzar desde cualquier sitio.
