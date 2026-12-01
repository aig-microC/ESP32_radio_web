# Radio ESP32-S3 - Controlada con Interfaz web por wifi en la red local

[![Licencia: MIT](https://img.shields.io/badge/licencia-MIT-blue.svg)](./LICENSE)

**Autor**: Angel de la Iglesia Gonzalo

**Versión/rev**: 1/1

**Fecha**: 20261201

**Summary:** This project implements an internet radio receiver using an ESP32-S3-WROOM-1-N16R8 microcontroller. The receiver is controllable via a local Wi-Fi network from a personal computer or mobile device through an HTML interface. The hardware components employed include: ESP32-S3-WROOM-1-N16R8 microcontroller, PCM5102A DAC and a PAM8403 Amplifier Module (without potentiometer).


**Resumen**: En este proyecto se realiza un receptor de emisoras de radio por internet usando un ESP32-S3-WROOM-1-N16R8. El receptor se puede controlar desde una red wifi local con un ordenador personal o un móvil mediante una interfaz HTML. El hardware empleado es: ESP32-S3-WROOM-1-N16R8, DAC PCM5102A y un módulo amplificador (sin potenciómetro) PAM8403.

**Licencia**: Este proyecto está bajo la Licencia [*MIT*](https://es.wikipedia.org/wiki/Licencia_MIT) - Ver el fichero [*LICENSE.txt*](./LICENSE.txt).

Este proyecto se ha generado con la ayuda de varias [*IA*](https://es.wikipedia.org/wiki/Inteligencia_artificial), con [*OpenCode*](https://opencode.ai/) y [*Big Pickle(\*)*](https://opencode.ai/docs/zen/) y con [*Google*](https://www.google.com/).

> **(\*) Nota**: *Big Pickle* es un modelo *stealt* (identidad de *IA* ocultada) que proporciona *opencode* gratuitamente durante un periodo indeterminado de tiempo (según indican sirve para el entrenamiento de la *IA* y su sistema). Los datos que maneja pueden ser transferidos fuera de la máquina por lo que no se debe permitir que maneje información personal o confidencial. La IA en *Big Pickle* puede cambiar de tiempo en tiempo (y lo puedes observar por el cambio de comportamiento cuando lleves unas cuantas sesiones con una *IA* y notes que las respuestas empiezan a tener un *aire* diferente).

> **NOTA**: Es necesario utilizar las versiones de placas y bibliotecas descritas en el código. Versiones más recientes pueden no funcionar o funcionar de manera diferente a la esperada.

---

## 1. Introducción

La radio recibe emisoras de internet mediante streaming y las reproduce a través de un DAC **PCM5102A** (interfaz I²S) y un amplificador **PAM8403**. El control se realiza desde cualquier navegador en la red WiFi local mediante una interfaz web alojada en el propio ESP32. El dispositivo no lleva credenciales WiFi en el código: la primera vez crea su propio punto de acceso (AP - *Access Point*) y un *portal cautivo* donde se introducen el nombre de la red y la contraseña (`12345678`, que se puede cambiar en el código). A partir de entonces se accede a la radio por el nombre mDNS `http://Radio_ESP32.local`.

Funciones disponibles:

- Lista de emisoras guardada en la memoria permanente, editable desde la web (añadir y borrar). Se selecciona pulsando sobre el nombre.
- Control deslizante de volumen (0–21) del DAC.
- Modo "Noticias" automático cada hora (los seis primeros minutos, 00:00–05:59) con emisora configurable, que solo se aplica si la radio está encendida.
- Dos alarmas despertador (L-V y S-D) con hora y emisora configurables.
- Temporizador de sueño (Dormir) de 90,80…10,5,1 minutos de espera hasta apagar.
- Botón de encendido/apagado de la radio (ON/OFF).
- Botón físico (GPIO14) que borra la WiFi y reinicia en modo de configuración para la red wifi.
- *Mute* del DAC (XSMT) con una resistencia de pull-down, para que el amplificador no amplifique nada ni al arrancar ni al apagar. El amplificador no tiene línea de control.
- **Zona horaria configurable en una sola línea del código** (`ZONA_HORARIA`), para que las noticias y las alarmas suenen a la hora local correcta.
- **Vigilancia de la red**: si el WiFi se cae, el ESP32 lo recupera solo y vuelve a anunciar el nombre mDNS.
- **Vigilancia de la emisión**: si la radio está encendida pero ha dejado de sonar (se cayó la emisora o se fue internet), la vuelve a arrancar sola con esperas crecientes y avisa en la web, para que no haya que estar pendiente de reiniciarla a mano.


![Control de la radio desde el *pc* o el *móvil*](./assets/radio_esp32_local.png)

---

## 2. Condiciones de diseño

### 2.1 Condiciones de hardware

- **Módulo**: ESP32-S3-WROOM-1-N16R8, con arquitectura híbrida:
    - Flash interna: **16 MB en Quad SPI** (4 hilos). *No configurar en OPI*. PSRAM externa: **8 MB en Octal SPI** (8 hilos). Configurar "OPI PSRAM".
- **DAC**: PCM5102A en modo I²S estándar (BCK / LRCK / DIN).
- **Amplificador**: PAM8403. No se controla: su patilla 12 (SHDN) va soldada a Vcc dentro del propio módulo, así que está siempre habilitado y el silencio lo hace el *mute* del DAC.
- **Alimentación**: 5 V. Cada bloque (ESP32 y PAM8403) dispone de desacoplo con **1000 µF y 100 nF en paralelo** sobre la línea de alimentación.
- **Antena WiFi** integrada en el módulo.
- **Cuatro pulsadores**, todos con el mismo montaje: una patilla a GND y el pull-up interno del ESP32, sin resistencia externa.

  | Pulsador | GPIO | Función |
  |----------|------|---------|
  | ON/OFF | 4 | Enciende o apaga la radio |
  | Siguiente | 5 | Emisora siguiente, con vuelta a la primera |
  | Anterior | 6 | Emisora anterior, con vuelta a la última |
  | WiFi | 14 | Mantener >1 s borra la red y reinicia en modo AP |

  Los GPIO 4, 5 y 6 están libres en este módulo y no condicionan el arranque, a diferencia de otros: 0, 3, 45 y 46 son pines de strapping (pueden reiniciar el chip al arrancar), 19 y 20 son el USB nativo y 26-32 y 33-37 los usa la PSRAM Octal.

### 2.2 Condiciones de software

- Framework Arduino en el núcleo `esp32:esp32` (versión 3.3.12).
- No hay credenciales WiFi en el código; se almacenan en la Flash (Preferences) tras la configuración por portal cautivo.
- Partición del programa: 3 MB APP / 9.9 MB FATFS (obligatoria por el tamaño del sketch). La partición FATFS guarda la lista de emisoras en `/emisoras.txt`.
- Arranque de la radio siempre en **OFF**: nunca suena tras un corte de alimentación; el usuario debe pulsar el botón ON/OFF de la página web o el botón físico, indistintamente.

- Hay que configurar en el código el país para que la hora sea la correcta para las noticias y los despertadores. Se hace en la constante `ZONA_HORARIA` (una única línea, con el formato POSIX de zona horaria, con el signo del desplazamiento **invertido**).
  La explicación, los ejemplos de cada país y la referencia del formato están en el apartado que trata sobre la [Zona horaria](#zona-horaria).

---

## 3. Biblioteca(s) y versiones

Las versiones de las bibliotecas utilizadas se muestran en la tabla siguiente. Son las mismas con las que se ha compilado el firmware; otras más modernas podrán funcionar o no, dependiendo de las modificaciones que pueda hacer el autor de la biblioteca.

| Componente                                            | Versión |
|-------------------------------------------------------|---------|
| Núcleo ESP32 Arduino (`esp32:esp32`)                  | 3.3.12  |
| └ incluye `WiFi`, `Preferences`, `DNSServer`, `ESPmDNS`, `FFat` | — |
| ESP32-audioI2S-master (`Audio.h`)                     | 4.0.0   |
| ESP Async WebServer (ESP32Async)                      | 3.12.1  |
| Async TCP (ESP32Async)                                | 3.5.0   |

> Los paquetes `ESP Async WebServer` y `Async TCP` son los *forks* de **ESP32Async**. En el índice de Arduino conviven con `ESPAsyncWebServer` (de lacamera) y `AsyncTCP` (de dvarrel), de nombre casi idéntico y versión distinta: al instalar hay que usar los nombres exactos de §10.1, o la compilación fallará o usará otra versión. Las tres versiones de la tabla están fijadas en `sketch.yaml`; ver §10.6.

---

## 4. Estructura del programa (`ESP32_radio_web.ino`)

Un único sketch Arduino, organizado en bloques:

| Bloque | Contenido |
|--------|-----------|
| Cabecera | Documentación del proyecto, pines, bibliotecas y conexiones |
| Configuración WiFi y modo AP | Nombres AP/portal cautivo, variables de credenciales |
| Zona horaria | Constante `ZONA_HORARIA` (una línea) con el formato POSIX; `configTzTime()` en `setup()`. |
| Pines de hardware | I²S (17/18/19), *mute* del DAC XSMT (15), botón WiFi (14), botones 4/5/6. |
| Datos de emisoras | Estructura `Emisora`, vector `listaEmisoras`, `cargarEmisorasPersistidas()` |
| Importación y exportación | •`exportarEmisorasM3U()` •`cargarEmisorasDesdeM3U()` •`limpiarTextoImportado()` •`urlImportable()` |
| Metadatos de la emisión | Estructura `InfoEmisora`, `alRecibirInfoAudio()` (callback de la biblioteca de audio), `instantaneaInfoEmisora()`, `limpiarInfoEmisora()` |
| Estado persistente | Ajustes (Preferences `radio_settings`) y lista de emisoras (`/emisoras.txt` en FATFS) |
| Ayudantes de persistencia | `guardarAjusteInt/Bool/Texto()` y `borrarAjuste()`: toda escritura en la Flash pasa por aquí y avisa si falla. `guardarAlarmasEnFlash()` guarda las seis claves de las alarmas abriendo el espacio de nombres una sola vez |
| Comprobaciones de índices | `indiceValido()`, `bytesListaEmisoras()` |
| `setup()` | Inicialización hardware, lectura de Flash, conexión WiFi o modo AP, servidor web |
| `loop()` | Botón WiFi, portal DNS, `audio.loop()`, noticias/alarmas/dormir + vigilancia de red y de audio (cada 1 s) |
| Control de audio | •`iniciarStreaming()` •`prepararStreaming()` •`reproducirSiEncendida()` •`solicitarSiEncendida()` •`detenerRadio()` •*mute* del DAC `controlarDAC()` |
| Automatismos | `•gestionarNoticias()`  •`gestionarAlarmas()` •`gestionarDormir()` |
| Vigilancia |  •`gestionarWiFi()` (recupera la red y renueva el mDNS) •`gestionarAudio()` (reejecuta la emisión si se ha caído) |
| Botón físico | •`gestionarBotonWiFi()` (pulsación >1 s) •`gestionarBotonesMando()` (encendido y cambio de emisora) |
| Servidor web | Rutas de la interfaz principal y de configuración |
| HTML embebidos | Página principal, página de configuración, portal cautivo |

### 4.0 Robustez: las reglas que sostienen el programa

1. **Un único punto de arranque y otro de parada.** Poner audio en marcha pasa siempre por `iniciarStreaming()` (arranque inmediato, para los automatismos de `loop()`) o por el arranque en dos fases de §4.8: `prepararStreaming()` en las rutas del servidor y `solicitarSiEncendida()` cuando la ruta solo debe encender si la radio ya estaba encendida. Parar pasa siempre por `detenerRadio()` (con la parada diferida de `prepararParada()` cuando la pide una ruta). La parada limpia además el temporizador de sueño y el estado del periodo de noticias, de modo que nunca queda estado a medias.
2. **Ningún acceso a la lista sin comprobar.** Toda lectura de `listaEmisoras[]` pasa por `indiceValido()`, porque una referencia guardada por índice puede quedar fuera de rango si el usuario borra emisoras. `/status` devolvería JSON inválido en vez de leer fuera de rango.
3. **Ninguna escritura en la Flash en silencio.** Si Preferences no responde, el ajuste no se guarda y se avisa por el terminal serie, en vez de perder el valor sin que nadie se entere. Y la lista de emisoras se escribe de forma atómica.

> **NOTA**: atómica, significa que ocurre como una única unidad indivisible: o se hace por completo o no se hace nada en absoluto.

4. **Vigilancia de lo que puede caerse solo.** En uso diario se caen la red y la emisión sin que nadie toque el aparato: el router se reinicia, el punto de acceso se apaga un rato, la emisora cierra la conexión o reinicia. Por eso `loop()` repasa cada segundo `gestionarWiFi()` y `gestionarAudio()`: el estado real de la radio se mantiene coherente con el que espera el usuario, sin depender de que nadie pulse OFF y ON.

5. **Ninguna ruta del servidor web bloquea.** Las rutas se atienden en un hilo distinto del de `loop()`, así que llamar desde ellas a algo que bloquee (conectar con una emisora, parar el audio) congela **toda** la web, no solo esa petición.
6. **El JSON se construye y se *escapa* siempre igual.** Todo texto que venga del usuario (el nombre de una emisora, los metadatos ICy) pasa por `escaparJson()` antes de meterse entre comillas. Un solo carácter que se salga de la regla produce un JSON inválido que rompe la web entera.

### 4.1 Flujo de arranque

1. Arranque del puerto serie (para comunicación con el pc para depuración), silenciado del audio *muteando* el DAC, y **después** la espera de un segundo para el monitor. El orden importa: el silenciado va antes de la espera para no dejar el amplificador amplificando un segundo entero. Aquí el amplificador ya está habilitado desde el primer instante, porque su pin 12 va soldado a Vcc dentro del módulo y el firmware no lo controla; lo que lo mantiene callado es el *mute* del DAC, y ese lo hace el resistor de 10 kΩ de `XSMT` a masa **desde el instante del reset**, antes incluso de que corra este código.

2. Inicialización de la PSRAM (búfer de streaming).
3. Carga de emisoras y de todos los valores guardados en Flash.
4. Lectura de credenciales WiFi en Flash:
   - Si existen → intenta conectar (15 s). Si falla, entra en modo AP.
   - Si no existen → entra en modo AP (portal cautivo).
5. En modo AP: servidor de configuración en `http://192.168.4.1`.
6. Zona horaria: se aplica `ZONA_HORARIA` con `configTzTime()` y se sincroniza la hora por NTP (si la zona está vacía, se usa la hora universal, UTC).
7. En modo radio: inicio de mDNS y del servidor web con todas las rutas.
8. `loop()`: mantiene el audio, el botón, las funciones automáticas y la vigilancia.

### 4.2 Rutas del servidor web (modo radio)

| Ruta | Función |
|------------|---------------|
| `/` y `/Radio_ESP32` | Interfaz principal de la radio |
| `/status` | Estado en JSON (emisora, volumen, noticias, alarmas, dormir, encendido, metadatos, `horaOk` y `error`). Es la única fuente de estado de la web: si devuelve un JSON inválido, la página se queda a medias |
| `/emisoras` | Lista de emisoras en JSON |
| `/seleccionar?idx=N` | Cambia a la emisora N (enciende la radio) |
| `/cambiar?dir=sig\|ant` | Emisora siguiente / anterior (solo API, sin botón en la interfaz) |
| `/volumen?val=V` | Ajusta el volumen |
| `/noticias?val=0/1` | Activa/desactiva las noticias automáticas |
| `/alarmas?...` | Configura alarmas L-V / S-D y horas |
| `/dormir?min=M` | Temporizador de sueño. Con la radio apagada se rechaza y devuelve `0` (**no** cambia el estado de encendido) |
| `/encender` | Enciende la radio |
| `/apagar` | Apaga la radio |
| `/config` | Página de configuración de emisoras |
| `/config_data` | Datos actuales (emisoras + selecciones) en JSON |
| `/config_save?noticias=N&lv=L&sd=S` | Guarda las emisoras de noticias y alarmas (las tres admiten `-1` = la que esté sonando) |
| `/config_add` (POST) | Añade una emisora (`name`, `url`) y vuelve a `/config` |
| `/config_del` (POST) | Borra la emisora `idx` y vuelve a `/config` |
| `/config_export` | Descarga la lista actual como fichero `.m3u` |
| `/config_import` (POST) | Sustituye la lista actual por la del `.m3u` recibido en `contenido` |
| `/reconfigurar` | Borra WiFi y reinicia en modo AP |

> **Invariante de encendido** (regla central de robustez del programa): el estado de la radio (`radioApagada`) solo cambia por estas vías explícitas:
>
> - **Encienden**: `/encender`, `/seleccionar`, `/cambiar`, el pulsador de encendido (GPIO 4) y las alarmas del despertador.
> - **Apagan**: `/apagar`, el pulsador de encendido (GPIO 4) y la caducidad del temporizador de sueño.
>
> Ningún otro camino altera ese estado. En particular, ni el periodo de noticias, ni `/dormir`, ni `/alarmas`, ni el reindexado que se dispara al borrar una emisora pueden encender una radio apagada: para eso los automatismos de `loop()` usan `reproducirSiEncendida()` y las rutas del servidor `solicitarSiEncendida()`, que no hacen nada si `radioApagada` es cierto. La vigilancia de la emisión tampoco lo altera: solo se ejecuta con la radio ya encendida.
>
> La regla se aplica **en el servidor**, no solo en el navegador, de modo que la API HTTP tampoco puede encender la radio por sorpresa. Por simetría, `/dormir` se rechaza cuando la radio está apagada: no hay nada que temporizar y un temporizador armado así caducaría sin haber sonado nada. Si no hay hora NTP sincronizada, el temporizador no se programa, porque no existe un instante absoluto de corte válido.
>
> Toda parada pasa por `detenerRadio()`, que además limpia el temporizador de sueño y el estado del periodo de noticias. Así, al volver a encender la radio no arranca a mitad de hora de noticias ni con un temporizador ya caducado.
>
> Los dos pulsadores de cambio de emisora (GPIO 5 y GPIO 6) **no encienden** la radio: con `radioApagada` no hacen nada. Es deliberado y es lo contrario de lo que hace `/cambiar` a propósito. Así el aparato no empieza a sonar solo porque alguien roce un botón al pasar por delante, y el mando físico respeta la misma regla que los automatismos.

### 4.3 Rutas del servidor web (modo AP / portal cautivo)

| Ruta | Función |
|------|---------|
| `/` | Página de configuración WiFi |
| `/scan` | Escaneo de redes disponibles (JSON). Los nombres de red se *escapan* antes de meterlos en el JSON, porque los pone quien emite la red y pueden traer comillas o barras |
| `/save?ssid=S&pass=P` | Guarda credenciales, conecta y reinicia |
| `onNotFound` | Redirige cualquier petición a `/` (portal cautivo) |

### 4.4 Variables persistentes (espacio `radio_settings` de Preferences)

| Clave | Significado |
|-------|-------------|
| `last_station` | Última emisora |
| `last_volume` | Último volumen |
| `news_auto` | Noticias automáticas ON/OFF |
| `alarma_lv`, `alarma_finde` | Alarmas L-V y S-D activadas |
| `alarma_lv_h/m`, `alarma_finde_h/m` | Horas de las alarmas |
| `wifi_ssid`, `wifi_pass` | Credenciales WiFi |
| `emis_noticias` | Emisora de noticias (−1 = la que esté sonando) |
| `emis_alarma_lv`, `emis_alarma_sd` | Emisoras de alarma (−1 = la que esté sonando) |
| `emis_lista_ok` | Aviso: la lista de emisoras se ha guardado alguna vez |

> Las cuatro claves de emisoras (`last_station`, `emis_noticias`, `emis_alarma_lv` y `emis_alarma_sd`) guardan un **índice**, no el nombre. Por eso, al borrar una emisora hay que reindexarlas o acabarían apuntando a la vecina.
>
> **Las tres referencias de noticias y alarmas admiten además el −1**, que significa «la que esté sonando»:
>
> | Clave | −1 significa | Efecto |
> |-------|--------------|--------|
> | `emis_noticias` | No cambiar de emisora durante el periodo de noticias | Se sigue escuchando lo mismo, sin cortar el audio cada hora |
> | `emis_alarma_lv` | La alarma L-V usa la emisora del momento | — |
> | `emis_alarma_sd` | La alarma S-D usa la emisora del momento | — |
>
> Es el valor inicial de las dos alarmas, así que una radio recién estrenada no cambia de emisora al sonar el despertador. Si una referencia guardada apunta a una emisora que ya no existe (el usuario la ha borrado o ha cargado un `.m3u` nuevo), al arrancar se sustituye por un valor válido: el −1 en las alarmas y la emisora de noticias por defecto en las noticias. Si lo que no existe es la emisora de noticias y el modo automático está activo, el propio `gestionarNoticias()` lo desactiva y lo avisa por el terminal serie, porque si no cortaría la escucha cada hora con una emisión inexistente.

### 4.5 Lista de emisoras (archivo `/emisoras.txt` en la partición FATFS)

La lista de emisoras que se ve en el interfaz web **no está en el código**: se guarda en un archivo de la partición FATFS de 9,9 MB y se gestiona desde `/config`. La lista que está en el código fuente del programa (`cargarEmisorasEstaticas()`) solo se usa como **semilla de emisoras**, la primera vez.

Formato: una línea por emisora, `nombre|url`.

**La semilla tiene ocho emisoras**: las dos de RNE, cuatro de noticias internacionales en inglés y francés, y dos de música.

| Nº | Emisora |
|----|---------|
| 1 | RNE - R1 |
| 2 | RNE - R5 |
| 3 | BBC World Service |
| 4 | NPR 24 Hour Program Stream |
| 5 | RFI Monde |
| 6 | France Info |
| 7 | Public Domain Jazz |
| 8 | Smooth Jazz Worldwide Radio |

Y estas son sus direcciones, en el mismo orden:

```
1  https://rtvelivestream.rtve.es/rtvesec/rne/rne_r1_main.m3u8
2  https://dispatcher.rndfnk.com/crtve/rne5/mad/mp3/high
3  http://stream.live.vc.bbcmedia.co.uk/bbc_world_service
4  http://npr-ice.streamguys1.com/live.mp3
5  http://live02.rfi.fr/rfimonde-96k.mp3
6  http://icecast.radiofrance.fr/franceinfo-midfi.mp3
7  http://relay.publicdomainradio.org:80/jazz_swing.aac
8  http://streaming501.radionomy.com:80/smooth-jazz-worldwide-radio
```

<!-- Comentario para depuración
 Las URLs van aparte de la tabla a propósito: una URL no tiene por dónde partirse, así que dentro de una celda se sale del margen al imprimir. Aquí se leen enteras y se pueden copiar y pegar. Los números son los de la tabla de arriba. -->

Estas ocho emisoras **no se vuelven a instalar nunca** en una radio ya en uso: ni aunque se borre `emisoras.txt`, ni aunque se cargue un `.m3u`. Para cambiar el punto de partida de una instalación nueva hay que editar `cargarEmisorasEstaticas()`; para cambiar las emisoras de una radio que ya está en uso, la página `/config`, que es la vía normal y la que no obliga a tocar el código.

> La de noticias por defecto (`INDICE_NOTICIAS`) es la **nº 1, RNE - R1**, porque es la primera de la lista y en una radio recién estrenada es la que se está emitiendo. Al ser un número y no un nombre, si algún día se cambiara el orden de la semilla habría que cambiar también ese valor.

Detalles de diseño:

- **Montaje con formateo automático** (`FFat.begin(true)`), una sola vez por sesión. La partición estaba sin usar, así que el primer arranque la formatea.
- **Dos topes**: `LIMITE_EMISORAS` = 200 emisoras como máximo, y **no se puede borrar la última** que quede en la lista (haría que la radio no tuviera nada que reproducir).
  El primero limita por memoria RAM y tamaño del archivo; el segundo garantiza que siempre haya alguna emisora disponible.
- Al releer `emisoras.txt` se aplican los mismos topes: las líneas corruptas y las que excedan el máximo se descartan, y el terminal serie informa de cuántas se han perdido.
- **`\|` y los saltos de línea no pueden aparecer** en el nombre ni en la URL, porque son el separador y el fin de línea del archivo.
- **Escritura atómica mediante un archivo temporal**: la lista no se escribe directamente sobre `emisoras.txt`, sino que se escribe entera en `/emisoras.tmp`, se comprueba que el archivo tiene exactamente el tamaño esperado (`bytesListaEmisoras()`) y solo entonces se renombra sobre el bueno. Si se perdiera la alimentación (un corte de luz) a mitad de la escritura, sobre el archivo de siempre quedaría una lista truncada y al reiniciar se perderían todas las emisoras del usuario; con este procedimiento sigue estando la anterior. Como `FFat.rename()` no sustituye un archivo que ya existe, se borra el anterior antes de renombrar, y si ese renombrado fallara el temporal se devuelve a su nombre bueno, de modo que la partición nunca se queda sin archivo de emisoras.
- **Limpieza del temporal sobrante**: si al realizar un guardado de datos este se interrumpió, al arrancar se encuentra `/emisoras.tmp` y se borra, para que no se coma espacio de la partición. La lista buena está a salvo, así que no hay nada que recuperar.
- **Recuperación ante archivo vacío o ilegible:** si al arrancar el archivo no contiene ninguna línea válida, se vuelve a sembrar con la lista de fábrica.
- **Indicador de verificación (o Bandera de control)** en `radio_settings`: si al arrancar el archivo ya no existe pero este indicador estaba activo, se avisa por el terminal serie de depuración en el pc de que la lista se ha perdido en lugar de re-sembrar las emisoras sin advertirlo. El aviso sale también en el otro caso en que se puede perder la lista del usuario: cuando el archivo existe pero está vacío o es ilegible.
- **En el nombre y la URL se eliminan los espacios en blanco innecesarios al principio y al final** antes de validarlos.
- **El fallo de escritura se comprueba y la operación se revierte, tanto al añadir como al borrar**: si la lista no se ha podido guardar en la Flash, el cambio se deshace y se avisa en la página. Así la lista que hay en memoria y la que hay en la Flash nunca se separan, y no puede ocurrir que una emisora se borre en la web pero reaparezca al reiniciar sin avisar.
- **Si la partición FATFS no está disponible, no se admiten cambios**: `/config_add` rechaza la emisión con un aviso, y `/config_del` rechaza el borrado por el mismo motivo. Es preferible avisar de que no se puede guardar a aceptar un cambio que se perdería en el siguiente reinicio.

### 4.5.1 Salvar y cargar la lista en formato M3U

La lista de emisoras se puede descargar y volver a cargar como fichero **`.m3u`**, el formato de listas de reproducción de texto plano que entienden casi todos los reproductores.

**Salvar Emisoras** (`/config_export`) escribe la lista actual así:

```
#EXTM3U
#EXTINF:-1,Nombre de la emisora 1
https://dirección_de_la_emisora_1
#EXTINF:-1,Nombre de la emisora 2
https://dirección_de_la_emisora_2
```

**Cargar Emisoras** (`/config_import`) **sustituye la lista entera** por la del fichero. Los dos formatos habituales se explican más abajo (ver la tabla de formatos).

#### Cómo hacerlo desde el PC y desde el móvil

La página `/config` ofrece las dos formas, y hacen exactamente lo mismo. Elígela según la que te resulte más cómoda:

| | Cómo | Notas |
|---|------|-------|
| **Desde un PC** | Pulsar el botón de selección de fichero y elegir el `.m3u`. El contenido se vuelca solo en el recuadro de texto. | Es la forma cómoda. Antes de enviar sale un aviso de confirmación. |
| **Desde el móvil** | **Opción A:** el botón de selección, si el sistema muestra los `.m3u` (búscalos en *Descargas* o en *Archivos*). | En muchos Android el selector **no** muestra los `.m3u`. |
| | **Opción B:** abrir el `.m3u` con un editor de texto (o cualquier app que lo abra), copiar todo su contenido y **pegarlo en el recuadro**. | Es la forma fiable en móvil, y la única si el selector no muestra el fichero. |
| **Cualquiera** | Revisar el recuadro (ahí queda el texto exacto que se va a enviar), pulsar **Cargar Emisoras** y confirmar. | Se puede corregir el texto antes de enviarlo. |

Detalles de por qué está así:

- El `<input type="file">` va **deliberadamente sin atributo `accept`**. Los ficheros `.m3u` no tienen tipo MIME registrado, así que en Android e iOS un filtro de tipos los deja fuera y el selector no muestra ningún fichero. Sin filtro se ve todo, y el servidor ya descarta por su cuenta las líneas que no sean URLs válidas.
- El texto viaja en un `<textarea>` y se envía como un **POST normal `application/x-www-form-urlencoded`**, no como subida `multipart`. El servidor así no tiene que analizar un fichero binario, que es donde ESPAsyncWebServer suele fallar. Además el recuadro deja ver y corregir lo que se va a mandar.

> **NOTA**: [POST normal (o petición POST estándar)](https://en.wikipedia.org/wiki/POST_(HTTP)) es un método que utiliza el protocolo HTTP para enviar datos desde tu navegador o aplicación hacia un servidor para que este los procese o los guarde

- El navegador **pide confirmación** antes de enviar, porque la operación es destructiva: sustituye la lista entera. La página avisa **antes de enviar** si el texto está vacío, si no contiene ninguna URL, o si supera el tope de 128 KB, en lugar de dejar que la carga falle sin explicación.
- También vale una lista **pegada a mano** sin ningún fichero intermedio: el recuadro acepta directamente el texto, una URL por línea.

Lee los dos formatos habituales:

| Formato | Ejemplo | Resultado |
|---------|---------|-----------|
| Extendido | `#EXTINF:-1,Nombre` seguido de la URL | Usa el nombre de la línea `#EXTINF` |
| Simple | Una URL por línea | Deduces el nombre del último tramo de la URL |
| Con `#EXTM3U` y comentarios | `#EXTM3U`, `# cualquier cosa` | Se ignoran |

Reglas de importación:

- Solo se aceptan URLs que empiezan por `http://` o `https://`. El resto de líneas se ignoran y se cuentan.
- Una URL con `|` o con caracteres de control se **descarta**: no se puede guardar sin corromperla y daría una dirección que no sonaría nunca.
- Las URLs repetidas (sin distinguir mayúsculas) se descartan.
- El nombre se recorta a 48 caracteres y la URL a 300, igual que al añadir a mano. Si el `.m3u` no trae nombre y tampoco se puede deducir uno, se pone `Emisora N`.
- Se respeta `LIMITE_EMISORAS`: las que excedan se descartan y se cuentan.
- Si la lista no contiene ninguna URL válida, o no se ha podido guardar en la Flash, la importación se rechaza y **se conserva la lista anterior**.

> ⚠️ **Al cargar emisoras no se reasignan los índices de noticias ni de las alarmas.**
>
> Es una diferencia deliberada respecto a borrar una emisora: al borrar, las referencias se renumeran para que sigan apuntando a la misma; al cargar una lista nueva, **no se tocan**. `emis_noticias`, `emis_alarma_lv` y `emis_alarma_sd` conservan el número que tenían, que puede haber apuntado a una emisora distinta o no existir ya.
>
> **El usuario debe revisar las emisoras de NOTICIAS y de las dos ALARMAS después de cada carga y volver a fijarlas.** La página lo recuerda de tres formas: un aviso fijo junto al botón, el mensaje de resultado tras importar, y una opción de aviso «⚠ apuntaba a la nº N, ya no existe» en los desplegables de las emisoras que han quedado sin correspondencia. Basta con elegir la nueva en el desplegable y pulsar «Guardar configuración».
>
> Lo único que sí se recorta es la emisora que estaba sonando, y solo si su número se ha quedado fuera de rango: en ese caso pasa a la nº 1, porque si no la radio no podría ni encenderse ni mostrar su nombre. No se reasigna, se acota.


### 4.5.2 ¿Dónde encontrar la dirección de internet de las emisoras?

Para crear o modificar tus ficheros *.m3u* puedes utilizar numerosas páginas *web* que proporcionan direcciones (*URL*) de las emisoras. Las siguientes páginas *web* son un ejemplo:

* [radio-browser](https://www.radio-browser.info/)
* [Radio stream](https://streamurl.link/)
* [fmstream.org](https://fmstream.org)
* [Internet-Radio.com](https://Internet-Radio.com)

Si estás oyendo una emisora en su *web* y no te da el *link* a la emisora fácilmente, abre la consola de desarrollador en tu navegador *(F12)*, ve a la pestaña *Red (Network)* y filtra por *Media* o *XHR* mientras reproduces la radio. Deberías ver aparecer la *URL* del flujo de audio.

### 4.6 Metadatos de la emisión (bloques ICy)

Bajo el nombre de la emisora, la página principal muestra lo que la emisora está transmitiendo en ese momento: el tema (`StreamTitle`), el nombre con el que se identifica (`icy-name`), la descripción, el género, el bitrate y la web.

**Cómo los obtiene la biblioteca.** `ESP32-audioI2S` 4.0.0 no expone los metadatos con funciones sueltas del tipo `ICYtitle()`: los lee de la respuesta HTTP y de los bloques ICy del propio flujo, los **encola** y los entrega uno a uno en `Audio::audio_info_callback` cada vez que `audio.loop()` vacía esa cola. Por eso:

- El callback (`alRecibirInfoAudio`) se registra en `setup()` **antes** de conectar con ninguna emisora. Mientras no exista, la biblioteca no encola nada y no se recibe ningún metadato.
- No hace falta ninguna llamada adicional: `audio.loop()`, que ya se invoca en `loop()`, es la que drena la cola y dispara el callback. Se ejecuta en el **mismo hilo** que el resto del sketch.
- El callback solo copia texto. No puede llamar a funciones de la biblioteca porque `get_info()` mantiene bloqueada su cola mientras lo invoca.

**Eventos usados** (`Audio::msg_t`, campo `e`):

| Evento | Campo de la estructura `InfoEmisora` | Contenido |
|-------------------|---------------------------|-----------------------|
| `evt_streamtitle` | `titulo` | Artista - canción |
| `evt_name` | `nombreIcy` | Nombre con el que se identifica la emisión |
| `evt_icydescription` | `descripcion` | Descripción de la emisora |
| `evt_genre` | `genero` | Género musical |
| `evt_icyurl` | `urlIcy` | Web indicada en la cabecera |
| `evt_bitrate` | `bitrate` | Bitrate en bits/s (llega ya como número, en `arg1`) |

Detalles de diseño:

- **Buffers de tamaño fijo** (`titulo` 144 bytes, `nombreIcy` 80, `descripcion` 112, `urlIcy` 112, `genero` 56) en lugar de `String`: no hay asignaciones de memoria ni fragmentación por cada canción que llega. `copiarInfoCampo()` sustituye los caracteres de control por espacios y recorta lo que no cabe **sin partir un carácter UTF-8** por la mitad, para no dejar un byte suelto que rompa la cadena en el navegador.
- **Acceso protegido con `portMUX_TYPE`**: los metadatos se escriben en el hilo de `loop()` y se leen en el hilo del servidor web al atender `/status`, así que la copia (`instantaneaInfoEmisora()`) se hace con `portENTER_CRITICAL` (un `memcpy` de unos 500 bytes).
- **Se vacían al cambiar de emisora o al parar** (`limpiarInfoEmisora()` en `iniciarStreaming()`, `/apagar` y el temporizador de sueño) para no dejar en la web los datos de la emisión anterior.
- **El título solo llega cuando cambia**: la biblioteca no vuelve a emitir `evt_streamtitle` si el texto es idéntico al anterior, así que ni la RAM ni el tráfico de la web se ven afectados por títulos repetidos.
- **No todas las emisoras los envían.** Solo las que responden con `icy-metaint` en sus cabeceras; el resto muestra "Esta emisora no envía metadatos". Cada bloque recibido se escribe también por serial como `[META] streamtitle: ...` para poder diagnosticarlo.

### 4.7 Vigilancia de la red y de la reproducción

Lo que puede caerse solo en uso diario son dos cosas: **la red** (el router se reinicia, cambia de canal o de IP, el punto de acceso se apaga un rato, se pierde el enlace más de lo que la pila espera) y **la emisión** (la emisora reinicia su servidor, cierra la conexión, se cae internet). Sin vigilancia, la radio se quedaría «encendida» y muda hasta que el usuario se diera cuenta y pulsara OFF y ON a mano.

`loop()` repasa, en el mismo bloque de un segundo en el que ya gestionan las noticias y las alarmas, dos funciones más:

#### `gestionarWiFi()` — recupera la conexión

| Situación | Qué hace |
|-----------|------------------------|
| Hay IP | No hace nada. Al recuperar la conexión tras una caída, vuelve a anunciar el nombre mDNS (`MDNS.end()` + `MDNS.begin()`), porque con la IP cambiada `Radio_ESP32.local` podría dejar de resolverse |
| No hay IP | Cada **30 s** llama a `WiFi.reconnect()`, que no bloquea, y avisa por el terminal serie la primera vez, diciendo si falta la asociación o solo la dirección |

La clave de que no cueste nada en el caso normal es que solo hace trabajo cuando hay algo que recuperar: mientras la red está bien, la función es un `WiFi.STA.hasIP()` y un `return`.

> #### La pregunta es «¿tengo IP?», no «¿el estado es `WL_CONNECTED`?»
>
> Es la diferencia entre una caída por DHCP y una caída de red, y no son lo mismo ni se arreglan igual. El core marca `WL_IDLE_STATUS` en **dos** situaciones distintas del núcleo ESP32 3.3.x:
>
> | Evento | Estado | Qué significa de verdad |
> |--------------------------------|---------------|--------------------|
> | `WIFI_EVENT_STA_CONNECTED` | `WL_IDLE_STATUS` | Asociada al router, **todavía sin dirección** |
> | `ARDUINO_EVENT_WIFI_STA_LOST_IP` | `WL_IDLE_STATUS` | **Perdió la IP** por DHCP |
> | `ARDUINO_EVENT_WIFI_STA_GOT_IP` | `WL_CONNECTED` | Asociada **y con dirección** |
>
> Es decir: `WL_IDLE_STATUS` es «hay interfaz pero no hay IP». En ese estado el servidor web no responde en **ninguna** dirección, ni por IP ni por mDNS, y la web pinta «Sin conexión con la radio» aunque la placa esté perfectamente sana. Por eso la pregunta que decide es `WiFi.STA.hasIP()`, que el core ya expone y el programa usaba como `WiFi.status() == WL_CONNECTED`. El aviso distingue los dos motivos porque se diagnostican distinto: si la placa está asociada y solo le falta la IP, el culpable es el cliente y no el router.
>
> `WiFi.reconnect()` solo lanza `esp_wifi_connect()`: dice si la **orden** se aceptó, no si la conexión se consiguió. Se registra el resultado, porque uno de los rechazos (`ESP_ERR_WIFI_CONN`) llega justamente cuando el propio núcleo ya está reconectando por su cuenta (`_autoReconnect` está activo por defecto y su manejador de eventos también llama a `disconnect()` + `connect()`).

#### El módem WiFi no debe dormir: `WiFi.setSleep(false)`

Este es el ajuste que hace que la radio no pierda la red al apagarse por el temporizador de sueño, y **no es opcional**.

El núcleo ESP32 arranca el ahorro de energía del módem **activo** para el ESP32-S3 (`WIFI_PS_MIN_MODEM`, en `WiFiGeneric.cpp`) y lo vuelve a aplicar en cada arranque de la estación (`esp_wifi_set_ps()`, en `STA.cpp`). Con `MIN_MODEM` el módem duerme entre beacons y solo se despierta en la ventana DTIM.

Eso no se nota mientras la radio suena, porque hay tráfico continuo en ambos sentidos. Pero en cuanto el temporizador de sueño corta la emisión, la red se queda en silencio, el módem se duerme y la asociación con el router se vuelve frágil. La web sigue lanzando peticiones (`/status` cada 4 s), pero cada una tiene que salir por la ventana de beacon, y el router puede desasociar al cliente por inactividad. Resultado: **la radio se apaga sola y la web no responde**, que es justo la incidencia que se quería evitar.

Por eso `setup()` y la ruta `/save` llaman a `WiFi.setSleep(false)` **antes** de `WiFi.mode(WIFI_STA)`. Es el único sitio donde vale la pena hacerlo: si se llama después, el núcleo lo vuelve a imponer en el siguiente arranque de la estación.

No tiene coste relevante: la radio va alimentada por la red, no por batería.

#### Cómo se comprueba que sigue bien

Con la radio apagada y en reposo, `/status` debe seguir respondiendo con prontitud y **sin que la latencia crezca**. Un módem dormido delata la pista en el tiempo de respuesta, que sube a decenas o cientos de milisegundos:

```bash
for i in $(seq 1 20); do
  curl -s -m 6 -o /dev/null -w "HTTP %{http_code} \
     %{time_total}s\n" http://<IP>/status
  sleep 9
done
```

Con `WiFi.setSleep(false)` la respuesta se mantiene estable entre 8 y 30 ms.

Y la comprobación directa de que la solución es correcta, que es más concluyente que la latencia: `WiFi.getSleep()` debe devolver `WIFI_PS_NONE` (0). Si algún día devuelve `WIFI_PS_MIN_MODEM` (1), la solución se ha perdido — el sketch llama a `WiFi.setSleep(false)` antes de `WiFi.mode(WIFI_STA)` y eso tiene que seguir ahí.

> Para verlo sin tocar el firmware, la forma más directa es un terminal serie con unas pocas líneas de las que ya emite el programa (`[WIFI]`, `[STREAM]`, `[HORA]`), haciendo que se repitan: apagar y encender la radio, o pulsar el botón WiFi.

#### `gestionarAudio()` — recupera la emisión

| Situación | Qué hace |
|-----------|----------|
| La radio está apagada | No hace nada (`detenerRadio()` ya ha limpiado el estado del reintento) |
| `audio.isRunning()` es cierto | No hace nada, y si venía de un aviso lo borra (`[STREAM] Recuperado...`) |
| `audio.isRunning()` es falso y la radio debería sonar | Vuelve a pedir **la misma** emisión con esperas crecientes: 15 s, 30 s, 60 s y a partir de ahí **cada 5 minutos** |

`audio.isRunning()` es el indicador fiable: la biblioteca lo pone a falso cuando la emisora no responde, se pierde la red o el servidor cierra la conexión, y **no** lo pone mientras ella misma reintenta por su cuenta. Por eso el programa puede distinguir «no está sonando» de «está reintentando», y por eso no hace falta ningún temporizador aparte: la espera se cuenta con `millis()` y no depende de `audio.loop()`, que sí depende del stream.

Dos decisiones de diseño:

- **Reintentar pronto y luego despacio.** 15 s es imperceptible para un corte corto, y el tope de 5 minutos evita martillear el servidor de una emisora caída durante horas. En medio se queda a medias, pero es el compromiso razonable entre los dos casos.
- **El reintento no cambia el encendido.** Llama a `iniciarStreaming()`, que solo arranca audio: no enciende una radio que el usuario haya apagado. Como solo se ejecuta con `radioApagada`
  falso, la llamada solo ocurre con la radio ya encendida.

Mientras la emisión está caída, el terminal serie lo avisa y la **página principal lo muestra en rojo**: `/status` lleva un campo `error` (cadena vacía si no hay incidencia) y la web lo pinta en un aviso sobre la lista de emisoras. El motivo es que, sin ese aviso, «no suena» es indistinguible de «el amplificador está roto», y la reacción natural del usuario es reiniciar la radio o tocar el amplificador, cuando lo único que hace falta es esperar. El aviso desaparece solo en cuanto el audio vuelve.

### 4.8 El servidor web no bloquea: arranque de emisión en dos fases

ESPAsyncWebServer atiende cada ruta en **su propio hilo**, separado del de `loop()`. Eso tiene una consecuencia que no es evidente: si una ruta llama a algo bloqueante, no se cuelga solo esa petición, se cuelga **todo el servidor**, y con él la web entera.

Y el arranque de una emisión es justamente bloqueante. En `Audio.cpp`, `connecttohost()` resuelve el nombre, abre el socket y, si la URL es `https://`, negocia el TLS: puede tardar varios segundos. `audio.stopSong()` también puede esperar hasta un segundo por un semáforo de la propia biblioteca.

Si `/seleccionar` llamara a `iniciarStreaming()` directamente, durante esos segundos `/status` no respondería. La web, que refresca cada 4 s, se quedaría congelada en «Sincronizando...» y sin metadatos, y al volver lo haría con datos viejos. El síntoma es desconcertante porque **el audio sí suena** y el cambio de emisora **sí funciona**: lo que falla es solo la lectura del estado.

La solución es partir el arranque en dos fases, de forma que la ruta solo toque RAM:

- **Fase rápida — `prepararStreaming()`**, ejecutada por la ruta web o por `loop()`.
  Valida el índice, pone `radioApagada = false`, abre el DAC (`controlarDAC(true)`), prepara el reintento y **anota** la petición. Nada de red.
- **Fase lenta — `ejecutarStreamingPendiente()`**, ejecutada **solo** por `loop()`.
  Llama a `audio.stopSong()` y a `audio.connecttohost()`, en ese orden.

Lo mismo con la parada: `detenerRadio()` pone el estado a cero de inmediato, pero el `audio.stopSong()` real queda anotado para `prepararParada()` y lo hace `loop()`.

Muchas de las rutas que antes arrancaban o paraban la emisión directamente pasaron a la forma
diferida:

- `/seleccionar`, `/cambiar` y `/encender`: `prepararStreaming()`.
- `/noticias`, `/config_del` y `/config_import`: `solicitarSiEncendida()`.
- `/apagar`: estado a cero con la parada diferida.

Con `solicitarSiEncendida()` la conexión la hace `loop()` en el siguiente ciclo. En el caso de la importación no se pierde nada: al detectar una URL nueva el stream se va a reconectar igualmente, así que pedirlo aquí solo adelanta un ciclo.

`iniciarStreaming()` **se conserva** para los automatismos que ya corren en el hilo de `loop()` (`gestionarNoticias()`, `gestionarAlarmas()`, `gestionarAudio()`, `gestionarDormir()`), que no compiten con el hilo del servidor y no necesitan partirse.

Tres detalles que hay que respetar al tocar esto:

- **El intercambio de datos va con `portENTER_CRITICAL`**, sobre el *mutex* `muxPeticionStream`. La ruta escribe los flags y el índice pendiente, y `loop()` los lee. Es una sección crítica de unos pocos bytes.
- **El orden es parada antes que conexión.** `ejecutarStreamingPendiente()` mira primero `flagParadaPendiente` y luego `flagStreamPendiente`, para que si el usuario apaga y enciende muy rápido se corte la emisión anterior antes de intentar la nueva y no se mezclen dos conexiones.
- **`esReintento` no pisa la vigilancia.** Un arranque pedido por el usuario reinicia la espera y borra el aviso; el reintento que hace la propia vigilancia no toca nada, porque si lo hiciera borraría justo lo que se ha calculado: la espera creciente y el aviso de incidencia.
- **Lo que se escribe entre hilos va con candado, o no va.** El intercambio de las banderas de stream usa `muxPeticionStream` y los metadatos usan `muxInfoEmisora`.


> **NOTA**: lo que se escribe entre hilos y va con "candado" significa que cuando dos o más hilos de ejecución (threads) intentan modificar o escribir en el mismo dato o zona de memoria al mismo tiempo, se utiliza un mecanismo de sincronización —llamado candado o *lock*— para que solo un hilo pueda hacerlo a la vez, evitando que los datos se corrompan. Está relacionado con la operación *atómica* que vimos anteriormente.


El temporizador de sueño usa `muxDormir`, con dos ayudantes:

  | Ayudante | Qué garantiza |
  |------------|-------------|
  | `leerTemporizadorDormir(int& minutos, time_t& hasta)` | Lee los dos valores **juntos**, bajo el mismo candado |
  | `fijarTemporizadorDormir(minutos, hasta)` | Escribe los dos valores **juntos**, bajo el mismo candado |

  No es purismo. `dormirHasta` es un `time_t` de 64 bits y en Xtensa se escribe en dos `STORE` de 32: una lectura simultánea puede devolver un valor partido. Y leer por separado los dos campos que `/status` pone en la misma respuesta (`dormir` y `dormirSet`) podía devolver minutos nuevos junto a un instante viejo, o al revés, si el usuario pulsaba el temporizador justo mientras se pintaba la respuesta.


  > **NOTA**: Xtensa es una arquitectura de procesador de 32 bits de tipo RISC que utiliza el ESP32.

  `radioApagada` es un caso distinto y más ligero: lleva `volatile` y no un candado. Es un único byte alineado, y una lectura o escritura de un byte **sí** es atómica en el *ISA* (*Instruction Set Architecture* (Arquitectura de Conjunto de Instrucciones)); lo que faltaba era `volatile`, para que el compilador no lo dejara cacheado en un registro entre llamadas y el hilo del servidor y `loop()` llevaran viendo valores distintos.

  Un detalle que sale del camino cuando se toca esto: **el tipo propio no puede aparecer en la firma de una función**. Arduino inserta automáticamente los prototipos que detecta al principio del fichero, antes de la declaración de cualquier `struct` propio, así que `EstadoDormir leerTemporizadorDormir()` no compila. De ahí que los ayudantes usen parámetros de referencia, como un `InfoEmisora&`, en vez de devolver esa estructura.

Comprobado en la placa: con 60 peticiones a `/status` seguidas durante un cambio de emisora, las 60 responden `200` (máximo 0,82 s, que es el propio handshake del WiFi, no un cuelgue) y el cambio se aplica sin que la web se entere.

### 4.9 Cómo se construye el JSON de `/status` (y por qué importa tanto)

`/status` es la única fuente de estado de la web: de él salen la incidencia actual, el nombre de la emisora, el resaltado de la lista y todos los metadatos. **Si `/status` devuelve algo que no es JSON válido, la página se queda a medias**: ni metadatos, ni «EMISORA ACTUAL», ni «Sincronizando...», y un banner rojo de «Sin conexión con la radio» aunque la radio esté perfectamente conectada. Todos esos síntomas son el mismo fallo.

El JSON se monta concatenando literales. La regla es elemental pero fácil de incumplir por un solo carácter: **el literal que abre un campo nuevo tiene que empezar por la comilla *escapada* `\"`**, porque esa comilla es la que cierra el valor del campo anterior.

```cpp
      ",\"error\":\"" + escaparJson(mensaje) +
      "\",\"meta\":{\"titulo\":\"" + escaparJson(meta.titulo) +
```

La segunda línea empieza por `\"`, no por `,`. Si se escribiera `,"meta":{...` (sin la
`\` inicial), el resultado sería:

```
..."radioOff":false,"error":","meta":{"titulo":...
```

Un JSON con el valor de `error` sin cerrar. El servidor responde **200 OK** con un `Content-Length` correcto, así que `curl` lo muestra sin quejarse y parece que todo va bien; el fallo solo aparece al [*parsearlo*](https://www.linguee.es/ingles-espanol/traduccion/parsing.html), y el navegador se queda mudo sin explicar por qué.

**Cómo se comprueba que un cambio de este tipo está bien** (es rápido y evita horas de búsqueda):

```bash
curl -s http://Radio_ESP32.local/status | python3 -m json.tool
```

Si no imprime el JSON formateado, dice exactamente en qué **columna** falla. Y para ver los caracteres tal cual, incluidos los que no se ven:

```bash
curl -s http://Radio_ESP32.local/status | cat -A
```

`cat -A` marca con `$` el final de línea y con `^I` los tabuladores, así que un salto de línea perdido o un carácter sobrante dentro del JSON se ven a simple vista.

> Las otras dos rutas con JSON (`/emisoras` y `/config_data`) construyen la lista abriendo y cerrando cada elemento por separado (`json += ","` y `json += "\"" + escaparJson(nombre) + "\""`), así que no pueden sufrir este fallo. Si se añade una tercera ruta con JSON, conviene hacerlo con ese estilo.

Sobre el *escapado* de caracteres: todo texto que venga del usuario o de la emisora (nombres de emisoras, metadatos ICy) pasa por `escaparJson()`, que convierte `"` y `\` y los caracteres de control. Sin eso, una emisora llamada `Radio "peña"` rompería el JSON y con él la página entera.

---

### 4.10 Por qué el audio está *muteado* antes de que corra el firmware

El ruido de arranque tiene una causa que **no** es del firmware, y conviene entenderla antes de tocar este trozo.

**La asimetría: al apagar manda el firmware, al arrancar manda el hardware.**

| Momento | Quién manda | Resultado |
|---|---|---|
| Al arrancar la placa | El hardware. GPIO15 está **suelto** hasta que se ejecuta `pinMode()`, y en ese primer tramo no hay código corriendo | Aquí decide el resistor de 10 kΩ, que ya tiene *muteado* el DAC |
| Al apagar la radio | Solo el firmware: `controlarDAC(false)` *mutea* el DAC | El DAC se silencia y ya está. Sin transitorio y nada flotando |

El pin 12 del PAM8403 es `/SHDN`, activo a nivel bajo, y **el módulo lo lleva soldado a Vcc en su propia placa**: no hay forma de desactivarlo desde fuera. El amplificador está, por tanto, habilitado desde el primer instante en que hay 5 V, y sus entradas vienen de un PCM5102A que en ese momento todavía está arrancando. Suena, poco o mucho, hasta que algo *mutea* el DAC.

El PCM5102A sí tiene un recurso de sobra: su pin `XSMT` es una entrada LVCMOS con trigger de Schmitt *failsafe*, así que flotando resuelve a mudo. Y su polaridad (`XSMT`: soft *mute* a nivel bajo, soft *un-mute* a nivel alto) es la que tiene el proyecto.

**El *pull-down*: el cierre de verdad.**

El Schmitt *failsafe* cubre el caso de «el pin está suelto». No cubre el otro, que es el que importa: hay **~0,45 s entre que sale la alimentación y que corre el firmware**, y en ese tramo el bootloader de la ROM todavía no ha ejecutado ni una línea. El 10 kΩ de `XSMT` a masa es lo que cubre ese tramo. Con él, el DAC está *muteado* desde el instante del reset, sin que el firmware participe.

| Estado | Nivel en `XSMT` (1 kΩ serie + 10 kΩ a masa) |
|---|---|
| Antes de que corra el firmware | 0 V → *mute*, que es lo que se quiere |
| GPIO15 en bajo (apagando) | 0 V → *mute* |
| GPIO15 en alto (sonando) | 3,0 V → play |

Ojo con ese 3,0 V: es un **divisor**, no un nivel directo. 3,3 V del GPIO repartidos entre 1 kΩ y 10 kΩ dan 3,3 × 10/11 = 3,0 V en el pin. Está por encima del umbral de una entrada CMOS de 3,3 V —y el margen es real, no teórico: la radio suena—, pero conviene saber que ese nodo ya no está a 0 V duro. También significa que el firmware tiene que **empujar** el pin arriba para vencer el pull-down: no basta con «dejarlo como esté».

El valor exacto de la resistencia no es crítico (10 kΩ o 47 kΩ valen): los tres casos dan niveles holgados. Lo que sí es crítico es que la resistencia **esté**, porque es lo que sustituye al firmware durante el arranque.

> **No traslades la mitad del problema.** Sacar el 10 kΩ de `XSMT` sin ponerlo en `/SHDN` (que no es posible, va soldado) devuelve el ruido de arranque entero, porque el DAC volvería a estar *desmuteado* desde t=0 mientras el amplificador ya está amplificando.

**La parte que sí es del firmware.**

El `setup()` incluye un `delay(1000)` para que el monitor serie se acople. Ese segundo entero tiene que transcurrir **ya en silencio**, así que el orden del arranque es el que sigue:

```cpp
void setup() {
  Serial.begin(115200);

  // Silenciar el audio ANTES de cualquier espera
  pinMode(PIN_DAC_XSMT, OUTPUT);
  // ya está en bajo por el 10kΩ, esto lo reafirma
  digitalWrite(PIN_DAC_XSMT, LOW);

  delay(1000);   // el respiro para el monitor, ya en silencio
```

`Serial.begin()` va primero a propósito: `Serial` es la UART0 a través del puente CH343, que no tiene enumeración USB que esperar, así que es inmediato y el aviso de `[AMP]` sigue viéndose.

La salida que debe verse en el arranque es el *mute* del DAC **antes** del banner, separados por el segundo del `delay(1000)`:

```
[  0.45s] [AMP] DAC MUTE
[  1.45s] === INICIALIZANDO RADIO WEB ESP32-S3 ===
```

El *mute* se reafirma justo un segundo antes del banner, que es el `delay(1000)`.

---

### 4.11 El chasquido al encender: es la conmutación del amplificador

Un clic corto al encender la radio, y **nada al apagarla**. La causa no es la señal de audio, sino **la conmutación del propio amplificador**: el PAM8403, al salir de *shutdown*, salta en su salida de 0 V a lo que haya en la entrada en el instante de habilitarlo, y ese salto dura lo que tarda su asentamiento interno. No lo esconde ningún retardo: con una pausa se oye lo mismo, solo unos milisegundos más tarde.

La prueba que lo cierra es que **cambiar de emisora no claquea nunca**, aunque también reinicia el I²S y hace el *handshake* TLS con el amplificador ya encendido: lo único que hay en «encender desde apagado» y no hay en «cambiar de emisora» es el flanco de subida del pin que habilitaba el amplificador.

**La solución: no conmutar el amplificador nunca.** Como conmutarlo siempre suena, no se conmuta. El resultado es que la función de control se queda solo con el *mute* del DAC:

```cpp
void controlarDAC(bool sonando) {
  digitalWrite(PIN_DAC_XSMT, sonando ? HIGH : LOW);
  Serial.printf("[AMP] DAC %s\n", sonando ? "PLAY" : "MUTE");
}
```

Consecuencias:

- **El arranque es inmediato.** Desaparecen la pausa de 100 ms y la espera de ajuste, así que el sonido aparece en cuanto llega el audio, sin esperas añadidas. **No queda ni un solo flanco en toda la cadena de audio.** El amplificador está arriba desde que hay 5 V y no se toca; el DAC está *muteado* desde el reset y solo se abre al encender. No hay ningún conmutador al que achacar un clic.
- **El consumo** sube en unos pocos mA: el PAM8403 pasa de estar en shutdown a estar habilitado con la entrada a 0 V. Sin zumbido apreciable. **GPIO16 queda libre.** Ya no hay línea de control del amplificador en el proyecto, y el pin dejó de usarse.

---

### 4.12 El cambio de hardware: el amplificador sin línea de control

En un momento inicial se había resuelto el ruido de arranque poniendo un **pull-down de 10 kΩ en `/SHDN`**, para que el amplificador arrancara apagado. Pero experimentando se llegó a que ese mismo pin no se puede conmutar en silencio (seguía produciendo un ruido al cambiar de estado). Los dos requisitos juntos se resolvieron **cambiando de sitio el resistor**:

| | Antes | Ahora |
|---|---|---|
| `/SHDN` (pin 12 del PAM8403) | GPIO16 vía 1 kΩ, con 10 kΩ a masa | **Soldado a Vcc dentro del módulo**. Sin línea de control |
| `XSMT` (pin 13 del PCM5102A) | GPIO15 vía 1 kΩ, sin más | GPIO15 vía 1 kΩ, **con 10 kΩ a masa** |
| Quién silencia al arrancar | El amplificador (estaba apagado) | **El DAC** (*muteado* por el resistor desde t=0) |
| Quién silencia al apagar la radio | El amplificador | El DAC |
| GPIO16 | Conectado a `/SHDN` | **Libre** |

**Qué se hizo exactamente, y por qué así.**

El pin 12 del PAM8403 **ya viene soldado a Vcc en la propia placa del módulo**. Ese enlace es interno y no se puede quitar sin desoldar el pin, así que el amplificador está habilitado por construcción y no necesita señal de control para nada.

Esto tiene una consecuencia práctica que conviene no perder de vista: **`/SHDN` no es un pin de control, es un pin fijo.** Si algún día hay que apagar el amplificador por software, no es por ahí: hay que hacerlo *muteando* el DAC.

**Por qué funciona.**

Con `/SHDN` fijo en alto, el amplificador sube **con la rampa de la alimentación**. Y con el pull-down en `XSMT`, el DAC está *muteado* desde el primer instante en que hay corriente, así que ese amplificador no tiene nada que amplificar mientras arranca.

Los dos pull-down son de 10 kΩ sobre líneas de 1 kΩ, así que el margen sigue siendo holgado: GPIO15 en alto da 3,0 V en `XSMT` (play) y en bajo da 0 V (mudo). **Los valores no cambiaron, lo que cambió es a qué nodo va el resistor**, más la desaparición del cable de GPIO16.

**Contrapartidas asumidas.**

- **El amplificador nunca se apaga.** Consume en reposo aunque la radio esté apagada. Con batería sería un dato a tener en cuenta; con alimentación de red, irrelevante.
- **La garantía de silencio depende ahora de un solo punto**: que el *mute* del DAC (`XSMT` a bajo) sea de verdad un cero a la entrada del amplificador. Es lo que hace el resistor de 10 kΩ y lo permite el firmware, y está comprobado. Si algún día se oyera un silbido con la radio apagada, el culpable sería ese *mute* y no el amplificador.

---

## 5. Configuración

### 5.1 Configuración de la placa para Arduino IDE

| Opción | Valor |
|--------|-------|
| Placa (Board) | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | 16MB Flash (3MB APP/9.9MB FATFS) |
| Flash Mode | QIO |
| Flash Frequency | 80MHz |
| PSRAM | OPI PSRAM |
| USB CDC On Boot | Disabled |
| Erase All Flash Before... | Enabled (recomendado la primera vez) |

> ⚠️ **Flash Mode OPI**: este módulo tiene la Flash interna en Quad (4 hilos). Configurar
> Opción "OPI" produce un fallo crítico en el bootloader (bucle de reinicios). **Solo la
> PSRAM es Octal**.

### 5.2 Zona horaria

Es **la única línea del programa que hay que tocar para cambiar de país**. Está al principio del `.ino`, en el bloque de configuración de la zona horaria, y se llama `ZONA_HORARIA`:

```cpp
#define ZONA_HORARIA "CET-1CEST,M3.5.0,M10.5.0/3"
```

Con lo que viene puesto, el ejemplo de arriba es el de España. Se aplica en `setup()` con `configTzTime()`, de modo que la hora NTP que se descarga por internet se convierte a hora local, y a partir de ahí las noticias y las alarmas usan la hora local correcta.

#### Cómo sabe el programa que la hora ya es de fiar

Cualquier cosa que programe un instante **absoluto** en el futuro —el temporizador de sueño, las alarmas, las noticias— necesita una hora de verdad. Y comprobarlo «a ojo» no vale:

```cpp
// NO sirve, y lo que parece
if (ahora <= 0) { /* sin hora */ }
if (!getLocalTime(&info, 100)) { /* sin hora */ }
```

Son **la misma comprobación**, y las dos fallan. `time() <= 0` solo distingue un arranque en frío, y tras un reinicio suave devuelve la hora de la ejecución anterior: distinta de cero y desfasada. Y `getLocalTime()` solo mira el año (`esp32-hal-time.c:115`, `if (info->tm_year > (2016 - 1900)) return true;`), o sea únicamente que el reloj no esté a cero, así que una hora desfasada **pero plausible pasa el filtro**.

El resultado del error es concreto: el temporizador se programa sobre una base equivocada y caduca antes de lo pedido, sin previo aviso.

Lo que sí funciona es **enterarse de la sincronización en vez de suponerla**:

```cpp
volatile bool horaNtpSincronizada = false;

void alSincronizarHoraNTP(struct timeval* tv) {
  if (!horaNtpSincronizada)
    Serial.println("[HORA] Hora sincronizada por NTP...");
  horaNtpSincronizada = true;
}

// en setup(), justo antes de configTzTime():
sntp_set_time_sync_notification_cb(alSincronizarHoraNTP);
```

lwIP guarda el puntero a esa función en una variable global y la llama cada vez que fija la hora, así que **no se pierde por mirar tarde**: es un `volatile bool` que se pone a `true` y no se vuelve a mirar. La pregunta útil es «¿ha sincronizado SNTP alguna vez en esta ejecución?», y esa tiene una sola respuesta que cambie.

Dos API descartadas, por si alguien las propone:

| Descartada | Por qué |
|---|---|
| `esp_netif_sntp_sync_wait()` | La core de Arduino llama a `configTime()` → `sntp_init()` **sin** `wait_for_sync`, así que no hay semáforo que esperar |
| `esp_sntp_get_sync_status()` | Su `SNTP_SYNC_STATUS_COMPLETED` es **transitorio**: dura un instante y vuelve a `RESET` a la espera del siguiente ciclo |

> El nombre canónico de la función es `sntp_set_time_sync_notification_cb()`. La cabecera `esp_sntp.h` también acepta la variante con el prefijo `esp_sntp_` como macro de compatibilidad, pero el símbolo real es el primero.

**Nota al medir**: el temporizador de sueño **no se puede armar con la radio apagada**, y esa guarda está en la ruta `/dormir` antes de mirar la hora. Para comprobar el comportamiento hay que encender la radio primero.

#### Los ocho sitios que la usan

Ninguno programa un instante absoluto ni compara contra la hora actual sin pasar por la bandera:

| Sitio | Qué hace mientras no hay hora NTP |
|---|---|
| `/dormir` | No programa el temporizador, lo anula y avisa |
| `encenderRadio()` | No da por caducado el temporizador de sueño (lo hace al revés de lo normal: sin hora, el temporizador no vence) |
| `minutosRestantesDormir()` | Muestra los minutos configurados, no una cuenta atrás inventada sobre una base falsa |
| `gestionarDormir()` | Sale: sin hora no hay un instante de corte válido |
| `gestionarNoticias()` | Sale sin tocar nada, y **no se pierde nada** (§ siguiente) |
| `gestionarAlarmas()` | Espera, y **no da la alarma por perdida** (§ siguiente) |
| `/alarmas` | Rearma con la espera en vez de con `time()` (§ siguiente) |
| `/status` | Publica la bandera como el campo `horaOk`; la web lo lee y avisa (§ siguiente) |

Las noticias son el caso fácil. El periodo dura 6 minutos y `gestionarNoticias()` se llama cada segundo, así que en cuanto hay hora se vuelve a mirar la condición de entrada (`minutos < 6`) y el periodo entra por su cuenta si toca. Lo único que no hay que hacer es **cerrar** el periodo mientras no se sabe la hora, porque entonces sí se perdería; el firmware sale sin tocar nada.

#### La alarma: por qué no basta con esperar

La alarma es el caso difícil, y la diferencia con las noticias es una sola frase: **el instante que decide puede pasar mientras se espera**. Si el firmware limitara a esperar y volver a mirar, la alarma se perdería en silencio, que es el peor final para un despertador. Así que apunta cuándo empezó la espera y **arma la alarma en ese instante, no en el momento en que llega la hora**:

```cpp
esperandoHoraAlarma = true;
// La espera se mide con millis(), NO con time(): mientras no hay
// hora de verdad el reloj no vale ni para comparar ni para armar.
esperaAlarmaDesdeMs = millis();

// Al llegar la hora, el armado se retrasa a cuando empezó la
// espera. La resta va sin signo a proposito: asi ya lleva la
// vuelta de millis() y no hay que mirar cada 49 dias.
unsigned long esperaMs = millis() - esperaAlarmaDesdeMs;
esperandoHoraAlarma = false;
alarmaArmadaDesde = ahora - (time_t)(esperaMs / 1000);
```

Con eso, la regla que ya existía («solo dispara si se armó antes de esa hora de hoy») sigue funcionando sin tocarla, y salen los dos resultados que hacen falta:

- **La hora llegó tarde y la hora de la alarma ya pasó**: dispara igualmente, con un renglón que dice cuántos minutos de retraso lleva. No se pierde.
- **El arranque fue posterior a la hora de la alarma**: no dispara, que es lo que se quería desde el principio (si no, desenchufar y enchufar la radio a las 7:01 dispararía la alarma de las 7:00).

Lo mismo hace la ruta `/alarmas`, que rearma la alarma cada vez que se guarda una hora: si se
guarda antes del primer sincronizado, no se arma con `time()` sino que se apunta la espera y la resuelve `gestionarAlarmas()`.

Y hay un aviso, porque un despertador que no suena por culpa de la red tiene que poder notarse. Estos son los tres renglones, y el prefijo es lo que se busca para saber cuál de los tres casos es el que se está dando:

| Cuándo | Renglón del terminal serie |
|---|---|
| Empieza la espera | `[ALARMA] Sin hora NTP todavia: la alarma no se evalua hasta que la haya. Si su hora pasa mientras tanto, sonara en cuanto se sincronice.` |
| Llega la hora | `[ALARMA] Hora NTP recibida tras 3 s de espera: la alarma se evalua como si se hubiera armado hace 3 s.` |
| Suena con retraso | `[ALARMA] Se dispara con 2 min de retraso (la alarma no llego a tiempo).` |

> **Aviso**: esto ya **no sale solo por el terminal serie**. El campo `horaOk` de `/status`
> lleva la misma bandera a la web, y la página la enseña en un aviso propio. Sin él, con la red
> caída la bandera no llega a ponerse nunca y la alarma no se evalúa en absoluto: no suena con
> una hora falsa (que era lo que hacía antes, y es peor), pero tampoco suena, y sin aviso no hay
> forma de distinguir «la alarma no ha sonado» de «la alarma no ha podido evaluarse».

#### Cómo se ve en la web: el campo `horaOk`

Que la alarma no suene porque no hay red es un fallo que **no se puede ver**: la radio suena con normalidad, los botones funcionan y no hay ni un mensaje. Por eso la bandera sale en `/status` como el campo `horaOk` y la web la enseña en una caja propia:

> Sin hora NTP todavía: las alarmas y las noticias no funcionan hasta que la haya.

Tres detalles que no son de gusto y sí importan:

| Detalle | Por qué |
|---|---|
| Caja y tono **ámbar**, no rojo | No es un fallo del audio: el amplificador y la emisora van bien. Puesto junto al aviso rojo de «sin audio» o de «Sin conexión», diría que lo que falla es el sonido, y el usuario acabaría mirando el amplificador en vez de la red |
| **No depende de `radioApagada`** | Sin hora lo que no funciona son las alarmas y las noticias, y eso se quiere saber también con la radio apagada, que es justo cuando más molesta es no saber si la de la mañana va a sonar |
| Sale solo con un `false` **explícito** | Si el campo no viniera en la respuesta (una página cacheada contra un firmware anterior), **no se enseña nada**: es mejor callar que asegurar que no hay hora sin saberlo |

El aviso desaparece solo, sin recargar, en cuanto `horaOk` pasa a `true`: el `pintarEstado()` de la web lo repinta en cada consulta a `/status`, que es la misma que refresca todo lo demás.

#### De dónde sale la cadena: `TZ.h` del núcleo ESP8266


El formato es el de **zona horaria POSIX**, y la lista completa de países está en el fichero [`TZ.h` del núcleo ESP8266](https://github.com/esp8266/Arduino/blob/master/cores/esp8266/TZ.h) (aunque el proyecto usa el núcleo ESP32, ese fichero es la referencia canónica del formato, y está generado a partir de la base de datos [IANA](https://en.wikipedia.org/wiki/Internet_Assigned_Numbers_Authority) de husos horarios). Está ordenado alfabéticamente, así que la entrada de tu ciudad o país se localiza enseguida y se copia tal cual.

#### Las dos cosas que más sorprenden

1. **El signo va invertido.** En POSIX, el desplazamiento se escribe al revés que en la hora oficial, porque lo que se indica es lo que hay que **restar** al reloj de referencia. España es UTC+1, pero se escribe `CET-1CEST`, no `CET+1CEST`. Y el meridiano de referencia no es `+0` sino `GMT0` (`WET0WEST` para Portugal, `GMT0BST` para el Reino Unido).
2. **Los meses de cambio de horario van al final, después de las comas**, con la forma `M<mes>.<semana>.<día>`. `M3.5.0` significa «el último domingo de marzo», que es cuando empieza el horario de verano en Europa; `M10.5.0/3` significa «el último domingo de octubre, y a las 3:00 se retrasa el reloj una hora» (ese `/3` es la hora local del cambio). `CET-1CEST,M3.5.0,M10.5.0/3` son tres campos separados por comas: la zona con sus dos desplazamientos (el de invierno, `-1`, y el de verano, `CEST`), la regla de entrada en el horario de verano y la de salida.

#### Ejemplos (copiados literalmente de `TZ.h`)

| País / zona | Cadena |
|-------------|--------|
| España, Francia, Alemania, Italia | `CET-1CEST,M3.5.0,M10.5.0/3` |
| Portugal, Canarias | `WET0WEST,M3.5.0/1,M10.5.0` |
| Reino Unido | `GMT0BST,M3.5.0/1,M10.5.0` |
| Irlanda | `IST-1GMT0,M10.5.0,M3.5.0/1` |
| México (Ciudad de México) | `CST6` (ya no hay horario de verano) |
| Argentina, Brasil, Uruguay | `<-03>3` (sin horario de verano) |
| Chile (Santiago) | `<-04>4<-03>,M9.1.6/24,M4.1.6/24` |
| Colombia, Perú | `<-05>5` |
| Estados Unidos (este) | `EST5EDT,M3.2.0,M11.1.0` |
| Estados Unidos (centro) | `CST6CDT,M3.2.0,M11.1.0` |
| Estados Unidos (oeste) | `PST8PDT,M3.2.0,M11.1.0` |
| India | `IST-5:30` |
| Japón | `JST-9` |
| Australia (Sydney) | `AEST-10AEDT,M10.1.0,M4.1.0/3` |
| Sin zona (hora universal) | `""` (cadena vacía) |

> ⚠️ **Las reglas de cambio de horario las fija cada país y cambian con los años.** Si las noticias o las alarmas no suenan a la hora del reloj, lo primero es mirar en `TZ.h` la entrada de tu zona y copiarla tal cual, en vez de escribirla de memoria.

#### Cómo comprobar que ha quedado bien

Al arrancar, el terminal serie imprime la zona con la que ha arrancado:

```
[HORA] Zona horaria: CET-1CEST,M3.5.0,M10.5.0/3
        (cambiable en ZONA_HORARIA, ver README)
[HORA] Sincronización de hora NTP iniciada.
```

Si `ZONA_HORARIA` está vacía, avisa de que se usará la hora universal (UTC). Con eso, la comprobación es comparar la hora del terminal con la del móvil, una vez que haya terminado la sincronización (tarda unos segundos tras arrancar). Si las noticias suenan a la hora equivocada, el culpable casi siempre es la cadena mal escrita (el signo sin invertir) o una regla de horario de verano desactualizada, no el reloj: **el ESP32 mantiene la hora con el circuito encendido, así que el reloj no es lo que se desajusta**.

> Ojo con un detalle que despista: el nombre mDNS `Radio_ESP32.local` no tiene nada que ver con la zona horaria. La hora local solo afecta a las noticias y a las alarmas, que son las dos funciones que dependen de la hora del reloj.

### 5.3 Conexión a la red WiFi (portal cautivo)

1. En el primer arranque (o si no hay credenciales) el ESP32 crea el AP
   **`RadioESP32_Config`** (contraseña **`12345678`**; ambas se pueden cambiar en el código fuente).
2. Conéctate a esa red y accede a `http://192.168.4.1`. En Android y Windows el portal se abre automáticamente; en iPhone hay que escribir la dirección a mano, porque iOS no sigue las redirecciones del portal cautivo.
3. Pulsa "Buscar redes WiFi", elige la red (o escríbela) e introduce la contraseña.
4. Pulsa "Conectar". Si es correcto, el ESP32 guarda las credenciales y reinicia en modo radio. Si falla, **las borra** y reinicia de nuevo en modo AP, para que no quede bloqueado con una contraseña equivocada.

### 5.4 Acceso a la radio

- Por mDNS: **`http://Radio_ESP32.local`**
- Por IP: la imprime el puerto serie al arrancar.

### 5.5 Botones físicos

Los tres pulsadores de mando hacen lo mismo que sus equivalentes en la web, pero sin necesidad de tener el móvil delante:

| Pulsador | GPIO | Efecto |
|----------|------|--------|
| ON/OFF | 4 | Alterna: si la radio está apagada la enciende con la emisora seleccionada; si está sonando la apaga |
| Siguiente | 5 | Emisora siguiente, dando la vuelta por el principio al llegar a la última |
| Anterior | 6 | Emisora anterior, dando la vuelta por el final al llegar a la primera |

Detalles que conviene conocer:

- **El barrido es circular y siempre con el tamaño actual de la lista.** El resultado no depende de cuántas emisoras haya: con 8 o con 200 el cálculo es el mismo, y la última queda enlazada con la primera en los dos sentidos. Si la lista cambia (se importa un `.m3u` nuevo o se borra una emisora) y el índice guardado se queda fuera de rango, el siguiente cambio parte de la primera, en lugar de calcular un índice sin sentido.
- **Con la radio apagada, los pulsadores de emisora no hacen nada.** Es deliberado: no encienden el aparato.
- La emisora seleccionada se guarda en la Flash, igual que cuando se cambia desde la web.
- **Antirrebote de 40 ms.** Un pulsador mecánico genera ruido al cerrarse y abrirse, y sin filtrarlo una sola pulsación de «siguiente» podía avanzar dos o tres emisoras. Solo cuenta la pulsación, nunca el soltar.
- **Un pulsador ya pulsado al alimentar no dispara nada.** El antirrebote arranca con el nivel real de cada pin, no con «suelto».
- Los botones se atienden **solo en modo radio**. En el portal cautivo (modo AP) quedan en pausa: sin red no hay emisión que encender ni cambiar.

### 5.6 Cambio de red WiFi

- Mantener pulsado **>1 s** el botón del GPIO14 borra la WiFi guardada y reinicia en modo AP de configuración.

---

## 6. Modo de empleo (interfaz web)

### Página principal (`/`)

- **Emisora actual**: se indica en la cabecera.
- **Metadatos de la emisión**: línea de texto bajo el nombre de la emisora con lo que esta transmite (tema, nombre ICy, descripción, género, bitrate y web). Va en letra un 40 % más pequeña que el nombre (0,75 ×, un `--tam-emisora` del CSS) y, como no cabe entera en la caja, **se desplaza en horizontal en bucle** para poder leerla toda; si cabe, se queda quieta. El texto íntegro está también en el globo de ayuda de la caja, y con la preferencia del sistema de "reducir movimiento" se muestra en varias líneas y sin desplazamiento. Los datos llegan en `/status` (objeto `meta`) y se refrescan con la misma consulta que el resto del estado.
- **Aviso de incidencia** (barra roja sobre la lista): hay tres mensajes distintos, y distinguirlos es lo que permite saber dónde mirar:

  | Mensaje | Significado |
  |---------|-------------|
  | «sin audio: reintentando» | La radio está encendida pero no suena. El firmware lo reintenta solo; **no hay que hacer nada**. Desaparece en cuanto vuelve el audio. |
  | «Sin conexión con la radio» | El ESP32 **no ha contestado** a `/status`: problema de red o el aparato reiniciándose. La página se recupera sola en el siguiente refresco. |
  | «La radio ha contestado con un error» | El ESP32 **ha respondido**, pero con un error HTTP o con un cuerpo que no es JSON válido. Es un fallo del firmware, no de la red. |
  | «Error al mostrar los datos de la radio» | `/status` llegó bien pero el JavaScript falló al pintarlo. |

  Los cuatro van acompañados de un `console.warn` con el **motivo real** (F12 → Consola). Sin eso, un fallo del firmware se presenta como «Sin conexión» y hace perder el tiempo buscando un problema de red que no existe: por eso un `catch()` que no distinga «no hubo respuesta» de «hubo respuesta mala» es un fallo en sí mismo.
- **Aviso de reloj sin hora** (barra ámbar, justo debajo de la anterior: sale cuando `/status` devuelve `horaOk:false`. La radio suena bien, pero **las alarmas y las noticias no funcionan** hasta que la hora NTP llegue: no es un fallo del audio (por eso va en ámbar y no en rojo) y desaparece solo en cuanto `horaOk` pasa a `true`. Sin este aviso el fallo es invisible, que es lo peor que puede ser un despertador.
- **Lista de emisoras**: pulsar sobre un nombre la selecciona y empieza a sonar. Los nombres se pintan con la API del DOM (`textContent`), no insertando HTML, así que una `&` o un `<` en el nombre de una emisora (puede venir de un `.m3u` cualquiera) se ven tal cual y no rompen la página. La lista solo se reconstruye cuando cambia alguna fila, de modo que no se mueve el elemento que se está pulsando ni salta el scroll.
- **Volumen**: deslizador 0–21.
- **Noticias**: casilla que activa/desactiva el periodo de noticias cada hora (los seis primeros minutos, 00:00–05:59). Solo actúa con la radio encendida: si está apagada, la casilla no enciende la radio. Si se desmarca la casilla **durante** el periodo, la radio no se apaga: vuelve de inmediato a la emisora que sonaba antes de las noticias y sigue reproduciendo. Si la radio estaba apagada, solo se desmarca la casilla. Si la emisora de noticias se borra, el modo se desactiva solo y se avisa por el terminal serie, en vez de cortar la escucha cada hora.
- **Alarmas**: casillas y horas para L-V y S-D (las horas y los minutos son editables pulsando sobre ellas).
- **Dormir**: botón que pulsando repetidamente recorre los minutos (90, 80 … 10, 5, 1, 0). Solo con la radio
  encendida. Con la radio apagada no hace nada, ni en el botón ni llamando a `/dormir` por HTTP: el servidor rechaza la petición y anula cualquier temporizador pendiente.
- **ON/OFF**: botón que apaga (muestra "OFF" en rojo) o enciende (muestra "ON" en verde) la radio. Al encender llama a `/encender`; al apagar, a `/apagar` (que anula además el temporizador de sueño).
- **Configuración**: enlace al final de la página (abre pestaña nueva).

### Página de configuración (`/config`)

- **Emisora de noticias**: la que suena en el periodo automático. Igual que en las alarmas, la primera opción del desplegable es **«La que esté sonando (no cambiar de emisora)»**, que corresponde al valor `−1`: el periodo de noticias se respeta, pero **no se cambia de emisora**, ni al entrar ni al salir, y el audio no se toca. Es la opción útil cuando la propia emisora que se escucha ya tiene noticias, o cuando no se quiere un corte de audio cada hora. No se llama a `iniciarStreaming()` ni al entrar ni al salir, porque reiniciar el stream para reproducir la misma emisora que ya suena solo produce un corte; y si durante el periodo se desmarca la casilla, tampoco se reinicia nada: la radio sigue exactamente igual.
- **Emisora L-V** y **emisora S-D**: qué emisora usan las alarmas. Con la opción "La que esté sonando (sin fijar)" la alarma reproduce la emisora del momento.
- **Añadir una emisora**: campos de nombre y URL, con validación. La URL debe empezar por `http://` o `https://`, no puede estar repetida, y el nombre (48 caracteres) y la URL (300) tienen longitud máxima. Al añadir o borrar, la página se recarga sola (redirección 303) y muestra el resultado o el motivo del rechazo. Como la nueva emisora se añade al final, el mensaje indica en qué **nº** ha quedado y la lista se desplaza hasta ella. Si la memoria permanente no estuviera disponible, la página muestra un aviso en rojo y **rechaza** tanto añadir como borrar, porque el cambio se perdería al reiniciar.
- **Emisoras**: listado con un botón **Borrar** por fila (con confirmación). No se puede borrar la última emisora que quede en la lista. Al borrar se renumeran las referencias, de modo que la emisora de noticias y las de las alarmas siguen apuntando a la misma, y si la borrada era la que sonaba, se reinicia la reproducción con la siguiente (solo si la radio estaba encendida: borrarla no la enciende).
- **Salvar Emisoras**: descarga la lista actual en un fichero `.m3u` llamado `radio_esp32_emisoras.m3u`. Sirve como copia de seguridad y se puede abrir en cualquier reproductor de radio. Los nombres viajan en las líneas `#EXTINF`, así que el fichero se puede volver a cargar sin perderlos.
- **Cargar Emisoras**: elige un fichero `.m3u` y **sustituye todas las emisoras actuales**. Antes de enviarlo, el navegador pide confirmación y recuerda que las emisoras de noticias y de alarmas no se van a reasignar. Si la lista queda vacía o no tiene ninguna URL válida, la importación se rechaza y la lista anterior se conserva.

  > ⚠️ **Después de cargar emisoras, revise las tres de arriba** (NOTICIAS, ALARMA L-V y ALARMA S-D) y vuelva a fijarlas. Sus números se conservan sin cambios y pueden haber dejado de corresponder.

  La casilla de las tres emisoras muestra una opción de aviso amarilla «⚠ apuntaba a la nº N, ya no existe» cuando su número guardado ya no está en la lista. Solo hay que elegir la nueva en el desplegable y pulsar «Guardar configuración».
- Botón **Guardar configuración**.
- Botón **Volver a la página principal**.

---

## 7. Esquema eléctrico

El esquema eléctrico que se presenta a continuación muestra las conexiones entre los distintos módulos que forman el prototipo.

![Esquema eléctrico de receptor](./assets/radio_web-esquema.jpg)

**Notas**:

- Para una explicación detallada de las características y la configuración de los puentes soldados del [PCM5102 ver este enlace](https://github.com/aig-microC/M-dulo_PCM5102A). **NOTA**: Para este proyecto el puente H3L **tiene que estar desoldado** (ver el siguiente punto).

- XSMT: puente H3L desoldado; el pad central se cablea a GPIO15 vía 1 kΩ, **con 10 kΩ (R2) a la masa del módulo en el mismo nodo**. Esa resistencia es lo que *mutea* el DAC desde el instante del reset, antes de que corra el firmware.

- `/SHDN` (pin 12 del PAM8403): **soldado a Vcc dentro del propio módulo**, no es un pin de control. El amplificador está siempre habilitado y el firmware no lo toca).

> **NOTA**: Se puede desoldar el pin 12 del integrado y utilizarlo para controlar el amplificador. Se puede desoldar el pin más fácil de lo que parece a primera vista; con un palillo o la punta de un *cutter* se hace una pequeña palanca (sin hacer mucha fuerza) mientras se aplica calor con un soldador a la patilla. La patilla queda desoldada y es fácil soldarle una resistencia para controlarlo con un GPIO libre (el 16, por ejemplo). En este proyecto el usar este control no mejoró el ruido de conexión y desconexión de alimentación (un pequeño "clap") y por eso se ha dejado sin tocar y soldado a la placa de *CI* tal como viene de fábrica. El controlar el amplificador con este pin permite disminuir el consumo del circuito cuando el amplificador está inactivo, pero el descenso de consumo no es muy significativo. El consumo del circuito encendido o apagado es de alrededor de 1 W a 230 VAC con un volumen razonable.

- Masa común (GND) entre ESP32, DAC y amplificador.

- Para que el pin de 5V del ESP32 S3 proporcione 5V es preciso hacer el puente soldado IN-OUT en la cara frontal del módulo ESP32 cercano al conector USB del lado izquierdo. En la foto del ESP32 S3 que se presenta se puede apreciar el puente soldado IN-OUT, al lado de los pines etiquetados como 11 y 12.


### Montaje

![Fotografía del prototipo](./assets/montaje_radio.jpg)

El puente H3L del PCM5102A desoldado y su pad central cableado a GPIO15, con 10 kΩ de `XSMT` a masa.

---

## 8. Tabla de conexiones eléctricas

| Señal | Pin ESP32-S3 | Componente | Pin / patilla | Observaciones |
|-----------|------------------|----------|-------------|-----------------|
| I²S datos | GPIO 17 (`I2S_DOUT`) | PCM5102A | DIN | |
| I²S bit clock | GPIO 18 (`I2S_BCLK`) | PCM5102A | BCK | |
| I²S word / LRCK | GPIO 19 (`I2S_LRCK`) | PCM5102A | LRCK | |
| *Mute* del DAC | GPIO 15 (`PIN_DAC_XSMT`) | PCM5102A | XSMT | Vía 1 kΩ; **10 kΩ a GND** (R2). HIGH = play, LOW = *mute*; requiere desoldar H3L. **Es el único control de sonido del sistema**: encender y apagar la radio es *mutear* aquí, y el resistor lo *mutea* desde el reset |
| Amplificador | — | PAM8403 | SHDN (pin 12) | **Soldado a Vcc dentro del módulo**, así que está siempre habilitado y el firmware no lo controla.|
| Botón WiFi | GPIO 14 (`PIN_BTN_WIFI`) | pulsador | a GND | Pull-up interno; pulsación >1 s borra la WiFi |
| Botón ON/OFF | GPIO 4 (`PIN_BTN_ENCENDER`) | pulsador | a GND | Pull-up interno; alterna encendido/apagado de la radio |
| Emisora siguiente | GPIO 5 (`PIN_BTN_SIGUIENTE`) | pulsador | a GND | Pull-up interno; barrido circular (+1) con la radio encendida |
| Emisora anterior | GPIO 6 (`PIN_BTN_ANTERIOR`) | pulsador | a GND | Pull-up interno; barrido circular (-1) con la radio encendida |
| Alimentación | VIN / 5V | fuente | 5 V | Desacoplo 1000 µF ∥ 100 nF |
| Alimentación | — | PAM8403 | PVDD | Desacoplo 1000 µF ∥ 100 nF |
| Masa | GND | — | GND | Masa común a todos los bloques |
| Salida audio | — | PAM8403 | OUTL / OUTR | A los altavoces |

> Los valores de los condensadores de desacoplo (1000 µF ∥ 100 nF) se colocan **en paralelo** con la alimentación del ESP32 y del PAM8403, lo más cerca posible de cada componente para minimizar la inductancia del trazado.

---

## 9. Recomendaciones para la implementación práctica

1. **Alimentación**: fuente estable de 5 V con margen suficiente (≥1 A). Los picos de corriente del WiFi y del amplificador son los que pueden originar las caídas de tensión o [*brownouts*](https://es.wikipedia.org/wiki/Baja_de_voltaje_(electricidad)); un desacoplo correcto (1000 µF ∥ 100 nF por bloque) y cables cortos y gruesos lo minimizan.
2. **Cableado**: usar cables cortos y de sección adecuada, sobre todo entre alimentación y masa; el ESP32-S3 exige una masa común sólida.
3. **Silenciar el DAC en hardware, no el amplificador**: el 10 kΩ va de `XSMT` a masa, y el amplificador se deja como viene, con su pin 12 soldado a Vcc.
4. **Mute del DAC (XSMT)**: asegurar que el puente de fábrica está desoldado y el terminal *XSMT* del módulo **PCM5102A** cableado según el esquema.
5. **Amplificador PAM8403**: si se detectan caídas de tensión, zumbidos o acoplo, verificar la posición de la fuente y añadir condensadores de acoplo en las entradas de audio según la hoja de datos del fabricante.
6. **Antena**: mantener la zona de la antena del módulo alejada de masas metálicas y de la placa, para no degradar el alcance WiFi.
7. **Configuración de la placa**: respetar QIO (Flash) + OPI (PSRAM). Un `Flash Mode` equivocado reinicia en bucle.
8. **Primera carga**: usar "Erase All Flash" la primera vez para que el bootloader quede coherente con la nueva configuración.
9. **mDNS**: si el nombre `Radio_ESP32.local` no se resuelve en algún equipo, usar la IP que imprime el puerto serie; guardar la IP en el router (IP fija) si conviene.
10. **Botón GPIO14**: no requiere resistencia externa (pull-up interno). Mantener pulsado >1 s para reconfigurar la red WiFi.
11. **Botones de mando GPIO4/5/6**: mismo montaje que el del GPIO14, pulsador a GND con el pull-up interno, sin resistencia externa.
12. **Zona horaria**: dejar `ZONA_HORARIA` puesta antes de instalar la radio en su sitio definitivo; es lo único que depende del país donde se use.

---

## 10. Software: compilar y subir

El firmware se ha probado con **arduino-cli** y con **Arduino IDE**; las dos vías generan el mismo firmware. Elige la que prefieras:

- **arduino-cli**: §10.1 a §10.6.
- **Arduino IDE**: §10.7.

### 10.1 Preparación (una sola vez)

```bash
# Actualizar el índice e instalar el núcleo ESP32 (versión de §3)
arduino-cli core update-index
arduino-cli core install esp32:esp32@3.3.12

# Bibliotecas (versiones de §3). Nombres EXACTOS: hay otros paquetes
# parecidos (ESPAsyncWebServer, AsyncTCP de otros autores) que NO son
# estos y cuya version no es la de aqui.
arduino-cli lib install "ESP32-audioI2S-master@4.0.0"   # schreibfaul1
arduino-cli lib install "ESP Async WebServer@3.12.1"    # ESP32Async
arduino-cli lib install "Async TCP@3.5.0"               # ESP32Async
```

> Si ya están instaladas, `arduino-cli core install` / `lib install` actualizan a la versión indicada. El núcleo `esp32` incluye `WiFi`, `Preferences`, `DNSServer`, `ESPmDNS` y `FFat`, no hay que instalarlos por separado. Si las bibliotecas se instalaron manualmente, basta con que estén dentro de la carpeta `libraries` que usa arduino-cli (la carpeta puede llamarse como quiera: arduino-cli identifica cada biblioteca por el campo `name` de su `library.properties`, no por el nombre del directorio).

> **NOTA**: se puede probar a compilar con las versiones más recientes de núcleo y bibliotecas. Puede funcionar o no, según los cambios del autor de cada biblioteca. El proyecto incluye un `sketch.yaml` para volver a las versiones de referencia cuando haga falta; ver §10.6.

### 10.2 Compilar

El comando para compilar es:

```bash
arduino-cli compile \
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,\
PartitionScheme=app3M_fat9M_16MB,FlashMode=qio,\
PSRAM=opi,USBMode=hwcdc,CDCOnBoot=default" \
  ESP32_radio_web
```

<!-- Comentario para depuración
El FQBN es largo, así que se parte con `\` para que cada línea quepa en el ancho de la página al imprimir. Es **la misma cadena** que si fuera una sola.
 Las comillas y el `\` al final de línea no son decorativos: la `\` justo antes del salto de línea **continúa la cadena en la línea siguiente**, así que el FQBN que recibe arduino-cli es una única cadena. Sin ellas, el shell cortaría el comando en ese punto y daría un error de sintaxis. -->

### 10.3 Subir el firmware

El comando para subir el programa al ESP32 es:

```bash
# Ver qué puerto tiene el ESP32 conectado
arduino-cli board list

# Subir (ajustar el puerto, p. ej. /dev/ttyUSB0 o /dev/ttyACM0)
arduino-cli upload \
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,\
PartitionScheme=app3M_fat9M_16MB,FlashMode=qio,\
PSRAM=opi,USBMode=hwcdc,CDCOnBoot=default" \
  --port /dev/ttyACM0 \
  ESP32_radio_web
```

> ⚠️ **El puerto es obligatorio**: sin `--port` (o `-p`) el comando aborta con `Failed uploading: no upload port provided`. Con la placa conectada por USB, el puerto suele ser **`/dev/ttyACM0`**, no `/dev/ttyUSB0` (este último es el de los conversores USB-serie UART). `arduino-cli board list` lo indica siempre. Si el permiso se deniega, el usuario tiene que estar en el grupo `dialout` (`sudo usermod -aG dialout nombre_de_usuario`).

### 10.4 Compilar y subir en un solo paso

Para hacer lo anterior en un único paso el comando es:

```bash
arduino-cli compile -u --port /dev/ttyACM0 \
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,\
PartitionScheme=app3M_fat9M_16MB,FlashMode=qio,\
PSRAM=opi,USBMode=hwcdc,CDCOnBoot=default" \
  ESP32_radio_web
```

> La primera vez es recomendable borrar la Flash: subir con "Erase All Flash" activo (en Arduino IDE) o utilizar una carga completa. El puerto serie del sketch es **115200 baudios** y, con la opción USB CDC On Boot = *Disabled* (`CDCOnBoot=default` en el FQBN), la salida queda en la UART0 (pines TX/RX del módulo, no el USB-CDC).

Desde `arduino-cli` **no existe `upload --erase`**: el equivalente de "Erase All Flash" es añadir
`EraseFlash=all` al FQBN, **solo en esa primera carga**:

```bash
arduino-cli upload --port /dev/ttyACM0 \
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,\
PartitionScheme=app3M_fat9M_16MB,FlashMode=qio,\
PSRAM=opi,USBMode=hwcdc,CDCOnBoot=default,EraseFlash=all" \
  ESP32_radio_web
```

Después hay que volver al FQBN de §10.2, **sin** `EraseFlash=all`: si se dejara puesto, borraría
toda la Flash en cada subida, y con ella la lista de emisoras y las credenciales WiFi guardadas.

> Ojo: en el FQBN el valor válido es `CDCOnBoot=default`, que corresponde a "Disabled" en el menú de Arduino IDE. `CDCOnBoot=Disabled` no es un valor aceptado por arduino-cli.

### 10.5 El puerto serie y la trampa de «USB CDC On Boot»

Esta placa lleva un **puente USB-UART externo** (CH343, `lsusb` lo muestra como `1a86:55d3`) cableado a la UART0 del ESP32 (GPIO43 TX / GPIO44 RX). Por eso con `CDCOnBoot=default` —que es como se dice *Disabled* en el menú del IDE— la salida de `Serial` **sí** aparece en `/dev/ttyACM0` y en el monitor del IDE, a 115200 baudios.

Compilar con «USB CDC On Boot: Enabled» manda `Serial` al USB **nativo** del ESP32, que es **otro puerto físico distinto** y no el de este puente: con esa opción `ttyACM0` se queda en silencio. Es tentador activarla para «ver el monitor» y es exactamente lo contrario. Lo mismo con `USBMode=hwcdc`, que es lo correcto para esta placa y no se debe tocar por el mismo motivo.

### 10.6 Compilar con otras versiones (probar las últimas y volver atrás)

Las versiones de §3 están fijadas en `sketch.yaml`, en un perfil llamado **`estable`**. Con ese
perfil, `arduino-cli` usa exactamente esas versiones aunque en el equipo haya otras instaladas:

```bash
arduino-cli compile --profile estable ESP32_radio_web
```

Para probar las **versiones más recientes**, se compila sin `--profile` (usa lo que haya instalado):

```bash
# Actualizar el núcleo y las bibliotecas a lo último que haya
arduino-cli core update-index
arduino-cli core upgrade esp32:esp32
# Sin @version, "lib install" baja la última versión publicada.
# Es más fiable que "lib upgrade" con las instaladas a mano.
arduino-cli lib install "ESP32-audioI2S-master"
arduino-cli lib install "ESP Async WebServer"
arduino-cli lib install "Async TCP"

# Compilar con lo que haya (sin --profile): FQBN de §10.2
arduino-cli compile \
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,\
PartitionScheme=app3M_fat9M_16MB,FlashMode=qio,\
PSRAM=opi,USBMode=hwcdc,CDCOnBoot=default" \
  ESP32_radio_web
```

Si esa compilación falla, o el firmware no se comporta bien, **volver atrás es recompilar con el
perfil**: `--profile estable` deja otra vez las versiones de referencia, sin tener que recordarlas.
Y si se quieren fijar también en el equipo:

```bash
arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install "ESP32-audioI2S-master@4.0.0"
arduino-cli lib install "ESP Async WebServer@3.12.1"
arduino-cli lib install "Async TCP@3.5.0"
```

> `arduino-cli` no tiene un «actualizar y, si falla, deshacer» automático: el perfil es la forma
> de tener siempre a mano la combinación con la que el proyecto se probó.

### 10.7 Compilar y subir con Arduino IDE

1. **Instalar el soporte de ESP32.** En *Archivo → Preferencias*, añade a
   *Gestor de URLs adicionales de tarjetas* la dirección
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`.
   Después, en *Herramientas → Placa → Gestor de placas*, busca **esp32** (de
   *Espressif Systems*) e instala la versión **3.3.12** (§3).

2. **Instalar las tres bibliotecas.** En *Herramientas → Gestionar
   bibliotecas*, instala con los **nombres exactos** y las versiones de §3/§10.1:
   `ESP32-audioI2S-master` (4.0.0), `ESP Async WebServer` (3.12.1) y
   `Async TCP` (3.5.0).

3. **Configurar la placa.** Selecciona *ESP32S3 Dev Module* y deja los ajustes de
   la tabla de §5.1: Flash de 16 MB, partición `app3M_fat9M_16MB`, PSRAM OPI y
   *USB CDC On Boot: Disabled*.

4. **Abrir y compilar.** Abre `ESP32_radio_web.ino` —la carpeta y el fichero se
   llaman igual, como exige Arduino— y pulsa *Verificar*.

5. **Subir.** Conecta la placa, elige el puerto en *Herramientas → Puerto* y
   pulsa *Subir*. La primera vez conviene activar *Erase All Flash Before Sketch
   Upload* (§10.5).

> En el gestor de bibliotecas conviven paquetes casi homónimos
> (`ESPAsyncWebServer`, `AsyncTCP` de otros autores): no son estos y no
> compilan con este firmware.

---

## 11. Trampa al tocar el HTML: no escribas `function nombre() {` en el JavaScript

Las páginas web están dentro de cadenas literales crudas `R"rawliteral( ... )rawliteral"` del `.ino`, pero **Arduino no las trata como cadenas indestructibles**: antes de compilar, el preprocesador pasa *ctags* por el fichero para elevar (*hoistear* en [*espanglish*](https://dle.rae.es/espanglish)) los prototipos de las funciones, y *ctags* no sabe lo que es un literal crudo de C++. Si encuentra una línea con la forma `identificador ( ... ) {`, la da por una función de C++ y genera un prototipo.

> **NOTA**: En un programa en C, "hoistear" un prototipo significa mover la
declaración de una función (o variable) al principio del archivo de
código, antes de su definición. Piensa en ello como "elevar" (*hoist*) esa
declaración a la parte superior del archivo.


La consecuencia es desconcertante: si el JavaScript contiene

```js
        function guardar() {
```

el `.ino` generado llega a contener `function guardar();` en la cabecera, y el compilador falla con `error: 'function' does not name a type`. **No siempre falla**: depende de cómo queden las llaves del HTML/JS que hay por delante, porque *ctags* va saltando de bloque en bloque. Por eso es una bomba de relojería: un retoque inocente del HTML puede romper la compilación, o al revés, romperla mucho después y en un sitio que no parece relacionado.

**Regla: en el JavaScript de este proyecto no se declara ninguna función con
`function`.** Todas se declaran como *arrow function* con `const`:

```js
        const guardar = () => { ... };
        const leerFichero = (input) => { ... };
```

Con esa forma no hay identificador pegado al paréntesis, así que *ctags* no encuentra nada que *hoistear*. Los atributos `onclick="guardar()"` del HTML siguen funcionando sin cambios: los atributos en línea resuelven los nombres por la cadena de ámbito global, que incluye las declaraciones `const` aunque no sean propiedades de `window`.

Los callbacks anónimos (`setTimeout(function () { ... })`, `window.onload = function () { ... }`, `form.onsubmit = function () { ... }`) **no son un problema**: van precedidos de `=`. Ese mismo `=` es lo que permite todo lo que hace la página principal, que **no declara ninguna función con `function`**: cada acción es una *arrow function* con `const`, y los oyentes se enganchan con `addEventListener` sobre nodos creados con la API del DOM (la lista de emisoras) o con atributos `onclick` en línea (los botones). Ninguna de las dos formas tiene un identificador pegado a un paréntesis seguido de llave, así que *ctags* no encuentra nada que *hoistear*.

> Lo mismo vale si alguna vez hace falta una función **con nombre**: declárala igualmente como *arrow function* (`const depurar = () => {}`), nunca con `function depurar() {}`.

> **Cómo se comprueba que no se ha colado ninguno:** tras compilar, se abre el `sketch/ESP32_radio_web.ino.cpp` que genera el preprocesador y se busca cualquier línea `...();` en la cabecera de prototipos que venga de dentro de un `R"rawliteral(`. Si no hay ninguna, el HTML está a salvo. También ayuda pasar el `<script>` por `node --check` para confirmar que el JavaScript es válido.

---

## 12. Bancos de pruebas del firmware

Hay cuatro bancos de pruebas, en `pruebas/`, con un único punto de entrada. No son imprescindibles para usar la radio, pero son los que evitan que un fallo pueda costar horas de depuración.

```bash
cd pruebas
./correr.sh
```

Devuelve `0` solo si han pasado los seis pasos, y se puede usar tal cual en un
`git hook`. Solo necesita `python3`, `g++` y `node`: **no hace falta la placa ni
`arduino-cli`**, así que se puede pasar en cualquier momento.

La guía de uso, con el detalle de cada paso, cómo correrlos sueltos y cuándo hay
que tocar algo, está en **`pruebas/GUIA.md`**. Esta sección explica el porqué.

| Paso | Qué comprueba |
|------|---------------|
| 1 | Que el JSON de `/status` sea válido, compilando la expresión real |
| 2 | El JavaScript de la web ante 9 escenarios distintos |
| 3 | Que ninguna otra ruta del sketch tenga el mismo fallo de JSON |
| 4 | **Que los pasos anteriores detecten el fallo**, no den verde |
| 5 | El barrido circular de emisoras, con listas que cambian de tamaño |
| 6 | Que no se cuele ninguna letra de un alfabeto que no es el del proyecto |

### El banco del JSON: compilar la expresión real, no reimplementarla

La solución es dejar que sea el **compilador de C++** quien resuelva los literales:

1. `gen_test_status.py` extrae del `.ino` la expresión `String json = …` y la función `escaparJson()` **tal cual están escritas**, y genera un `.cpp` autónomo.
2. Se compila con `g++` en el host y se ejecuta con siete escenarios: la respuesta real del dispositivo, radio apagada, error de audio no vacío, nombres de emisora con comillas, acentos, saltos de línea y un NUL embebido, y los tres estados del reloj (temporizador caducado sin hora, con hora, y radio sonando sin hora). 3. `validar_status.py` pasa la salida por `json.loads` y comprueba que están las 16 claves de primer nivel y las 6 de `meta`.

Cada paso por separado, si se prefiere ver la salida sin el resumen:

```bash
python3 gen_test_status.py ../ESP32_radio_web.ino test_status.cpp
g++ -std=c++17 -o test_status test_status.cpp
python3 validar_status.py
```

### El barrido, y por qué el paso 4 es el importante

`barrer.py` busca en **todas** rutas el mismo patrón en `/status`, porque un fallo así suele ser un patrón y no un descuido puntual. La regla que comprueba es sencilla: en una concatenación que construye JSON, **si lo que se acaba de emitir es un valor de texto, el literal siguiente tiene que empezar por la comilla que lo cierra**. Si empieza directamente por la coma, el valor anterior se queda abierto:

```cpp
// bueno:  ... +  "\",\"meta\":{   empieza por la comilla
// roto:   ... +  ,\"meta\":{     empieza por la coma
```

> **Un banco que nunca ha fallado no prueba nada.** Puede estar vigilando de verdad, o puede haberse quedado pasivo por un cambio en la expresión que extrae, y en ese caso daría verde con el firmware roto. La única forma de saber cuál de las dos cosas es romper el firmware a propósito y comprobar que el banco se entera. Eso es el paso 4, y no es opcional. `romper.py` reintroduce un bug en una **copia** del sketch (nunca en el fichero real) y el paso 4 exige que `barrer.py` falle **y que señale la línea correcta**. El número no está escrito a mano: `romper.py` lo calcula sobre el sketch real, así que añadir o quitar líneas no invalida el paso. Si algún día se toca `/status` o `escaparJson()`, hay que actualizar la línea que `romper.py` busca, o abortará diciéndolo en vez de fingir que ha probado algo.

Un aviso sobre `barrer.py`: dentro del contenido de un literal de C++, la comilla *escapada* son **dos** caracteres, barra invertida y comilla. Un patrón `^,"` a secas **no distingue** el caso bueno del roto. Ese fue el falso negativo en una primera versión.

### El barrido de emisoras, y por qué se prueba aparte

El paso 5 nace del empleo de los pulsadores físicos: el cambio de emisora lo comparten los dos pulsadores de la placa y la ruta `/cambiar`, y es la lógica más fácil de romper sin que se note. Con ocho emisoras casi cualquier fórmula parece funcionar; el fallo aparece al cambiar el tamaño de la lista (importar un `.m3u` o borrar una emisora) o al ir hacia atrás, que es donde el módulo de C++ se lleva mal con los negativos:

```cpp
// mal:  (emisoraActual - 1) % total          con actual 0 da -1
// bien: ((emisoraActual - 1) % total + total) % total   da total-1
```

`gen_test_barrido.py` extrae `avanzarEmisoraCircular()` e `indiceValido()` **del propio sketch** y compila un `.cpp` con tres bloques: casos fijos (lista vacía, una sola emisora, saltos por los dos extremos, con 5, 8 y 200 emisoras), una lista que cambia de tamaño por debajo, y la vuelta entera en los dos sentidos. De nuevo manda el compilador de C++: una reimplementación en Python podría equivocarse igual que el firmware y dar verde sobre un barrido roto.

### Lo que no se versiona

`correr.sh` deja seis artefactos en `pruebas/`, y los seis están en `.gitignore`
porque se regeneran solos: `roto.ino`, `test_status.cpp`, `test_status`,
`test_barrido.cpp`, `test_barrido` y `final.js`.


---

## 13. Posibles problemas y soluciones

| Síntoma | Causa probable | Solución |
|---------|----------------|----------|
| La web dice «Sin conexión con la radio» pero **el audio suena** y el cambio de emisora funciona | `/status` devuelve un JSON inválido, o no contesta | Pasar `/status` por `python3 -m json.tool`. Si el JSON es válido, el problema es la red |
| La web se queda en «Sincronizando...» sin metadatos | `/status` no llega a pintar nada | Mismo caso que el anterior: es consecuencia de que el `.then()` nunca se ejecuta, no un fallo propio del pintado |
| «Sin conexión con la radio» aunque la red funciona | El navegador está sirviendo un `/status` viejo de su caché | El JavaScript ya pide `cache:'no-store'`. Si persiste, recargar con Ctrl+F5 |
| La web tarda varios segundos en responder al cambiar de emisora | La ruta está llamando a `connecttohost()`, que bloquea | Corregido con el arranque en dos fases. Si vuelve a pasar, revisar que la ruta use `prepararStreaming()` y no `iniciarStreaming()` |
| Hay que pulsar **dos veces** el botón ON para encender | El estado inicial de la web no cuadra con el rótulo del botón | `let radioOff = true;` en el JavaScript. Con `false`, la primera pulsación cree que ya suena y manda `/apagar` |
| `Failed uploading: no upload port provided` | Falta `--port` | Añadir `-p /dev/ttyACM0` (USB) o `-p /dev/ttyUSB0` (UART). Ver `arduino-cli board list`.|
| `error: 'missing' command` al compilar el FQBN partido en varias líneas | Falta la `\` al final de cada línea, o las comillas | La `\` antes del salto continúa la cadena. Sin ella el shell corta el comando |
| `rst:0xf (BROWNOUT_RST)` al arrancar | Caída de tensión durante el pico de arranque | Fuente ≥1 A, cables cortos, desacoplo 1000 µF ∥ 100 nF por bloque |
| Reinicios en bucle tras configurar OPI | Flash interna en Quad, no OPI | Flash Mode = QIO |
| El log de arranque muestra `mode:DIO` | El bootloader cargó en DIO | Revisar Flash Mode = QIO y "Erase All Flash" |
| La radio no se conecta a la WiFi | Contraseña errónea o señal débil | Reconfigurar desde AP (botón GPIO14 >1 s) o portal `192.168.4.1` |
| `Radio_ESP32.local` no se abre | mDNS no soportado en el equipo | Usar la IP impresa en serie; si conviene, IP fija en el router |
| No suena nada | DAC *muteado* o streaming sin iniciar | Pulsar ON; comprobar XSMT (GPIO15), que es el único control de sonido del sistema. El amplificador no tiene control que comprobar |
| Aparece la barra roja «sin audio: reintentando» | La emisión se ha caído: el servidor de la emisora reinició, cerró la conexión o se fue internet | **No hay que hacer nada**: el firmware la reintenta sola cada 5 minutos. Si el aviso no desaparece, la URL de la emisora está caída: probarla en un lector normal o cambiar de emisora |
| El aviso rojo se queda mucho tiempo | La emisora lleva horas caída | Comprobar la URL en un lector de radio; cambiarla desde `/config`. El reintento es persistente, así que volverá sola cuando la emisora vuelva |
| La web deja de responder y vuelve sola a los pocos segundos | Se ha perdido la conexión WiFi un momento | Es la vigilancia funcionando: el firmware reintenta la red cada 30 s y renueva el mDNS al recuperarla. Si es permanente, reconfigurar la red con el botón GPIO14 |
| `Radio_ESP32.local` deja de resolver tras una caída de red | El mDNS se había anunciado con la IP antigua | El firmware lo renueva solo al recuperar la red; mientras tanto, usar la IP que imprime el terminal serie |
| "Pop" al alimentar o apagar | El DAC sale de *mute* sin control | Montar XSMT (puente H3L) y usar el *mute* del código |
| "El sketch usa X% del espacio…" | Partición por defecto demasiado pequeña | Partition Scheme = 16MB (3MB APP/9.9MB FATFS) |
| Puerta serie con basura | Velocidad incorrecta o CDC habilitado | USB CDC On Boot = Disabled; subir puerto a 115200 |
| Errores de compilación por bibliotecas | bibliotecas no instaladas, o instaladas con el nombre parecido de otro autor | `arduino-cli lib install` con los nombres exactos de §10.1: `"ESP32-audioI2S-master@4.0.0"`, `"ESP Async WebServer@3.12.1"`, `"Async TCP@3.5.0"` |
| Las alarmas no suenan | Hora NTP sin sincronizar: sin red no hay hora de fiar y la alarma no se evalúa (es a propósito, para no sonar a una hora falsa) | En la web, la barra ámbar «Sin hora NTP todavía...». En el terminal sale `[ALARMA] Sin hora NTP todavia...` mientras espera, y `[ALARMA] Hora NTP recibida tras N s de espera` cuando llega. Si la espera se alarga mucho, `[ALARMA] Se dispara con N min de retraso` al sonar |
| Las alarmas y las noticias no funcionan y no hay ningún aviso | Página cacheada contra un firmware anterior, que no manda el campo `horaOk` | Recargar con Ctrl+F5, o abrirla en una ventana privada. El aviso solo se enseña con un `false` explícito, para no asegurar que no hay hora sin saberlo |
| Las noticias o las alarmas suenan con una hora que no es la correcta | `ZONA_HORARIA` mal escrita (el signo va invertido) o una regla de horario de verano desactualizada | Copiar la entrada de tu país de `TZ.h` tal cual y volver a compilar. Ver; el terminal serie imprime la zona con la que ha arrancado |
| El terminal serie dice `[HORA] Sin zona horaria configurada` | `ZONA_HORARIA` está como cadena vacía | Es lo esperado: se usa la hora universal (UTC). Poner la zona de tu país |
| La radio tarda en conectar la emisora | Streaming / red | Comprobar URL de la emisora y conectividad de Internet |
| La línea de metadatos dice "Esta emisora no envía metadatos" | La emisora no responde con la cabecera `icy-metaint` | Es normal: depende del servidor de la emisión, no del firmware. Se distingue en el log: si no aparece ningún `[META]`, la emisora no los manda |
| La radio se enciende sola al pulsar OFF en Noticias | Estado del periodo de noticias a medias al apagar | Corregido: toda parada pasa por `detenerRadio()`, que limpia el periodo de noticias y evita que `/noticias` lo reanude a mitad |
| Las noticias o las alarmas suenan en la emisora equivocada | Se ha cargado un `.m3u` y las referencias no se han reasignado (por diseño) | Revisar y volver a fijar las tres emisoras de `/config`; los desplegables avisan con «⚠ apuntaba a la nº N» |
| Las noticias cortan el audio cada hora | La emisora de noticias está en modo normal y cambia de stream al entrar y al salir del periodo | Elegir «La que esté sonando (no cambiar de emisora)» en `/config` |
| «No se ha podido guardar en la memoria permanente» al cargar un `.m3u` | La partición FATFS no responde | La lista anterior se ha conservado: no se ha perdido nada. Revisar el aviso de FATFS en el terminal serie |
| Al cargar un `.m3u` salen menos emisoras de las que tiene | Se descartan URLs repetidas, no válidas, con `\|` o que excedan el tope | El mensaje tras importar dice cuántas se han descartado y por qué (revise el `.m3u`) |
| El temporizador de sueño no se programa | La radio está apagada, o no hay hora NTP | Es lo esperado en ambos casos; el terminal serie lo indica con `[DORMIR]` |
| `[AJUSTES] Flash no disponible` | La partición nvs está llena o corrupta | Reiniciar tras un "Erase All Flash"; si se repite, la partición está dañada |
| `[EMISORAS] No se pudo abrir emisoras.txt` / lista ilegible | Partición FATFS sin formatear o dañada | El firmware la formatea sola en el primer arranque; si persiste, "Erase All Flash" |
| `[EMISORAS] Escritura incompleta (X de Y bytes)` | Se ha interrumpido el guardado de la lista (normalmente un corte de luz) | La lista anterior está a salvo: el temporal se ha descartado. Volver a guardar desde `/config` |
| `[EMISORAS] Se ha retirado un temporal de un guardado interrumpido` | Quedó un `emisoras.tmp` de un guardado a medias | Es el aviso de la limpieza automática; no hay nada que hacer, la lista buena está intacta |
| `[EMISORAS] AVISO: había una lista de emisoras guardada y el archivo…` | `emisoras.txt` se ha perdido o se ha vuelto ilegible | El firmware ha vuelto a sembrar la lista de fábrica. Si no es lo que querías, recuperar el `.m3u` de la copia de seguridad |
| No se puede añadir ni borrar emisoras | La partición FATFS no está montada | Revisar el aviso en serie; los cambios no se harían cargo, por eso se rechazan |
| El botón Dormir no hace nada | La radio está apagada | Con la radio encendida, el botón recorre 90, 80 … 1, 0 minutos |
| Los pulsadores de siguiente/anterior (GPIO 5 / 6) no hacen nada | La radio está apagada | Es lo esperado: esos dos botones no encienden la radio. Encender antes con el pulsador de GPIO 4 |
| Un pulsador de GPIO 4/5/6 avanza o apaga dos o tres emisoras de golpe | El pulsador no tiene antirrebote, o el cable hace falso contacto | El firmware filtra el rebote (40 ms) y solo actúa al confirmar la pulsación, nunca al soltar. Si ocurre, el problema es la calidad del contacto o del pulsador |
| Al alimentar, un pulsador que estaba pulsado dispara una orden al soltarlo | El antirrebote arrancó asumiendo que los pines estaban sueltos | El firmware arranca el antirrebote con el nivel real de cada pin; si aun así ocurre, revisar que el pin no esté flotante |
| La radio reinicia al pulsar uno de los pulsadores | El pin está en un GPIO de strapping (0, 3, 45, 46) o del USB nativo (19, 20) | Los pulsadores van en GPIO 4, 5 y 6 precisamente para evitarlo. Si se han cableado en otro pin, rehacer la conexión |

---

## 14. Contenido del proyecto

```
ESP32_radio_web/
├── ESP32_radio_web.ino   ← código del firmware (sketch único de Arduino)
├── README.md             ← este documento
├── LICENSE               ← licencia del proyecto (MIT)
├── CHANGELOG.md          ← historial de versiones
├── CONTRIBUTING.md       ← cómo colaborar
├── CODE_OF_CONDUCT.md    ← normas de convivencia
├── sketch.yaml           ← perfil «estable» (versiones fijadas)
├── .gitignore
├── .gitattributes
├── .github/              ← integración continua y plantillas
│   ├── workflows/compile.yml
│   └── ISSUE_TEMPLATE/
├── assets/               ← fotografías y esquema
│   ├── radio_web-esquema.jpg
│   ├── montaje_radio.jpg
│   └── radio_esp32_local.png
└── pruebas/              ← bancos de pruebas del firmware
    ├── GUIA.md             ← guía de uso de los bancos
    ├── correr.sh           ← único punto de entrada
    ├── gen_test_status.py   ← saca el JSON de /status del sketch
    ├── validar_status.py    ← valida ese JSON
    ├── extract.py           ← saca el <script> del sketch
    ├── test_web.js          ← 9 escenarios de la web
    ├── barrer.py            ← busca el fallo de JSON en otras rutas
    ├── romper.py            ← rompe el sketch a propósito, en copia
    ├── gen_test_barrido.py  ← saca el barrido circular de emisoras
    └── barrer_caracteres_raros.py  ← busca letras de otro alfabeto
```

> El esquema eléctrico del circuito es `assets/radio_web-esquema.jpg`; las otras dos imágenes de `assets/` son la foto del montaje y la interfaz web.

> `pruebas/` genera seis ficheros que se ignoran en git porque se reconstruyen solos al correr `./correr.sh`: `roto.ino`, `test_status.cpp`, `test_status`, `test_barrido.cpp`, `test_barrido` y `final.js`.

> Las credenciales WiFi nunca están en el código: se escriben en la Flash (Preferences) al configurar la red desde el portal cautivo. El sketch se puede compartir sin riesgo de filtrar la red del usuario.

> Si se compila con arduino-cli, los artefactos de compilación van a `build/` (o a la carpeta que se indique con `--build-path`) y no forman parte del proyecto.

---

## 15. Licencia y contribución

Este proyecto se publica bajo la licencia **MIT**: se puede usar, modificar y
redistribuir libremente, conservando el aviso de copyright. El texto completo
está en [`LICENSE`](./LICENSE).

Las aportaciones son bienvenidas. Antes de abrir una *issue* o un *pull request*,
echa un vistazo a [`CONTRIBUTING.md`](./CONTRIBUTING.md) y al
[`CODE_OF_CONDUCT.md`](./CODE_OF_CONDUCT.md). Las ideas y tareas abiertas se
siguen en los *issues* del repositorio.

> **Aviso de seguridad:** la contraseña por defecto del punto de acceso
> (`12345678`) es pública. Cámbiala en el código antes de usar la radio en un
> entorno real.
