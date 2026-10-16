/*
 * =================================================================================
 * PROYECTO: Radio ESP32-S3 - Controlada con Interfaz web por wifi en la red local
 * =================================================================================
 *
 *  Autor: Angel de la Iglesia Gonzalo
 *  Version/rev: 1/0
 *  Licencia: MIT - Ver LICENSE
 *  Fecha: 20261016
 *
 * 📚 BIBLIOTECAS Y VERSIONES (con las que se compila):
 * ---------------------------------------------------------------------------------
 * - Núcleo ESP32 Arduino (esp32:esp32):                3.3.12
 *   (incluye WiFi, Preferences, DNSServer, ESPmDNS y FFat)
 * - ESP32-audioI2S (Audio.h):                          4.0.0
 * - ESPAsyncWebServer (ESP32Async):                    3.12.1
 * - AsyncTCP  (ESP32Async):                            3.5.0
 *
 * ⚙️ INVARIANTE DE ENCENDIDO (regla central de robustez del programa):
 * ---------------------------------------------------------------------------------
 * La radio solo se enciende por vías explícitas del usuario o de la alarma: /encender,
 * /seleccionar, /cambiar, el botón físico de encendido y la alarma del despertador. Ni
 * las noticias, ni el temporizador de sueño, ni el reindexado al borrar una emisora
 * pueden encender una radio que el usuario ha apagado. Los dos pulsadores de cambio de
 * emisora tampoco: con la radio apagada no hacen nada.
 * Para que la regla no dependa del navegador, se aplica en el servidor: los automatismos
 * usan reproducirSiEncendida(), las rutas del servidor solicitarSiEncendida() y todas las
 * paradas pasan por detenerRadio().
 *
 * 🔌 CONEXIONES ELÉCTRICAS:
 * ---------------------------------------------------------------------------------
 * ESP32-S3                              MÓDULO / COMPONENTE
 * GPIO 17 (I2S_DOUT)            →       PCM5102A  DIN
 * GPIO 18 (I2S_BCLK)            →       PCM5102A  BCK
 * GPIO 19 (I2S_LRCK)            →       PCM5102A  LRCK
 * GPIO 15 (PIN_DAC_XSMT)        → 1kΩ → PCM5102A  XSMT   (HIGH=play, LOW=mute)
 *                                       (Requiere desoldar el puente H3L y cablear
 *                                       el pad central a GPIO15 vía 1kΩ)
 *                                       (10kΩ de XSMT a GND: así el DAC está muteado
 *                                       desde el instante del reset, sin que el firmware
 *                                       haya hecho nada todavía. Ver README §4.12)
 *
 * 🔇 EL AMPLIFICADOR NO TIENE LÍNEA DE CONTROL:
 * El pin 12 (SHDN) del módulo PAM8403 va soldado a Vcc en la propia placa del módulo,
 * así que el amplificador está habilitado siempre y el firmware no lo toca nunca.
 * Encender y apagar la radio es, por tanto, solo mute y desmute del DAC, que sí es
 * silencioso. GPIO16 quedó libre al quitar el cable que iba a ese pin 12. Ver §4.12.
 * GPIO 14 (PIN_BTN_WIFI)        →       Pulsador → GND    (pull-up interno;
 *                                       pulsación >1s borra la WiFi y entra en
 *                                       modo AP de configuración)
 * GPIO 4 (PIN_BTN_ENCENDER)      →       Pulsador → GND    (pull-up interno;
 *                                       misma función que el botón ON/OFF de la web)
 * GPIO 5 (PIN_BTN_SIGUIENTE)     →       Pulsador → GND    (pull-up interno;
 *                                       emisora siguiente, barrido circular)
 * GPIO 6 (PIN_BTN_ANTERIOR)      →       Pulsador → GND    (pull-up interno;
 *                                       emisora anterior, barrido circular)
 * 5V / GND                      →       Alimentación común
 *
 * 🌐 CONEXIÓN WIFI (SIN credenciales en el código):
 * ---------------------------------------------------------------------------------
 * - La primera vez (o si falla la red) el ESP32 crea el AP "RadioESP32_Config"
 *   (contraseña "12345678") y abre un portal cautivo en http://192.168.4.1 para
 *   introducir el nombre de red y la contraseña. Las credenciales se guardan en
 *   la Flash permanente (Preferences) y se cargan en cada arranque.
 * - Una vez conectado, se accede a la radio por mDNS sin conocer la IP:
 *   http://Radio_ESP32.local
 *
 * 🕒 ZONA HORARIA (única línea que hay que tocar para poner la hora local correcta):
 * ---------------------------------------------------------------------------------
 * - Se define en ZONA_HORARIA, más abajo, con el formato POSIX de zona horaria
 *   (positivo = oeste de Greenwich, el signo va INVERTIDO respecto a la hora oficial).
 * - Lista completa de países y explicación: §5.2 del README.md
 *   Referencia del formato y de los valores: TZ.h del núcleo ESP8266
 *   https://github.com/esp8266/Arduino/blob/master/cores/esp8266/TZ.h
 *
 * 🛠️ CONFIGURACIÓN DE LA PLACA EN ARDUINO IDE (Herramientas / Tools):
 * ---------------------------------------------------------------------------------
 * - Placa (Board):               "ESP32S3 Dev Module"
 * - Flash Size:                  "16MB (128Mb)"
 * - Partition Scheme:            "16MB Flash (3MB APP/9.9MB FATFS)"
 * - Flash Mode:                  "QIO"             <-- (Obligatorio: La Flash física es Quad de 4 hilos)
 * - Flash Frequency:             "80MHz"           <-- (Frecuencia máxima de operación)
 * - PSRAM:                       "OPI PSRAM"       <-- (Obligatorio: La PSRAM física es Octal de 8 hilos)
 * - USB CDC On Boot:             "Disabled"        <-- (Obligatorio: Redirige la com. serie al puerto UART/COM)
 * - Erase All Flash Before...:   "Enabled"         <-- (Recomendado en la primera carga)
 *
 * 📝 NOTA TÉCNICA DE HARDWARE (Módulo N16R8):
 * ---------------------------------------------------------------------------------
 * Este módulo opera bajo un esquema mixto ("qio_opi"). Configurar 'Flash Mode' en
 * 'OPI' provocará un fallo crítico en el bootloader (bucle de reinicios), ya que el
 * chip de almacenamiento integrado solo cuenta con 4 hilos físicos de datos (Quad).
 * Únicamente la memoria RAM externa (PSRAM) utiliza el bus extendido de 8 hilos (Octal).
 *
 * =================================================================================
 */

#include "Arduino.h"
#include "WiFi.h"
#include "Audio.h"              // Librería: ESP32-audioI2S
#include "ESPAsyncWebServer.h"  // Librería: ESPAsyncWebServer de ESP32Async
#include "Preferences.h"        // Librería nativa para guardar estados en la Flash permanente
#include <FFat.h>               // Partición FATFS de 9,9 MB: guarda la lista de emisoras
#include <DNSServer.h>          // Para el portal cautivo (captive portal)
#include <ESPmDNS.h>            // Permite acceder por nombre: http://Radio_ESP32.local
#include <time.h>               // Librería nativa para gestionar la hora local (NTP)
#include <esp_sntp.h>           // sntp_set_time_sync_notification_cb(): aviso de sincronización

// --- CONFIGURACIÓN WIFI ---
// Modo AP (portal cautivo) para configuración inicial de WiFi
const char* ap_ssid = "RadioESP32_Config";
const char* ap_password = "12345678";

// Nombre de host mDNS para acceder sin IP: http://Radio_ESP32.local
const char* nombreHostMDNS = "Radio_ESP32";

// Variables para la red WiFi configurada por el usuario
String ssidWiFi = "";
String passwordWiFi = "";
bool wifiConfigurado = false;
bool enModoAP = false;

// --- CONFIGURACIÓN DE LA ZONA HORARIA ---
// ÚNICA línea que hay que tocar para que las noticias y las alarmas suenen a la hora
// local correcta. La cadena va en el formato POSIX de zona horaria, el mismo que
// entiende el núcleo ESP32 (configTzTime) y que está documentado, con la lista completa
// de países, en el fichero TZ.h del núcleo ESP8266:
//   https://github.com/esp8266/Arduino/blob/master/cores/esp8266/TZ.h
// Explicación más detallada y ejemplos en §5.2 del README.md.
//
// OJO CON EL SIGNO: va invertido respecto de la hora oficial. España es UTC+1, pero
// POSIX la escribe "CET-1CEST"; y "GMT0BST" es el meridiano de referencia con 0 horas
// de desplazamiento, no "0" como hora local.
// Los meses de cambio de horario van después de cada coma: M3.5.0 = el último domingo
// de marzo. El "/3" final es la hora a la que se adelanta o retrasa la hora oficial.
//
// Algunos ejemplos (copiados del fichero TZ.h del núcleo ESP8266, que a su vez se
// genera a partir de la base de datos IANA de husos horarios):
//   España, Francia, Alemania, Italia  "CET-1CEST,M3.5.0,M10.5.0/3"
//   Portugal, Canarias                  "WET0WEST,M3.5.0/1,M10.5.0"
//   Reino Unido                        "GMT0BST,M3.5.0/1,M10.5.0"
//   Irlanda                            "IST-1GMT0,M10.5.0,M3.5.0/1"
//   México (Ciudad de México)          "CST6"            (ya no hay horario de verano)
//   Argentina, Brasil, Uruguay         "<-03>3"          (sin horario de verano)
//   Chile (Santiago)                   "<-04>4<-03>,M9.1.6/24,M4.1.6/24"
//   Colombia, Perú                     "<-05>5"
//   Estados Unidos (este)              "EST5EDT,M3.2.0,M11.1.0"
//   Estados Unidos (centro)            "CST6CDT,M3.2.0,M11.1.0"
//   Estados Unidos (oeste)             "PST8PDT,M3.2.0,M11.1.0"
//   India                              "IST-5:30"
//   Japón                               "JST-9"
//   Australia (Sydney)                 "AEST-10AEDT,M10.1.0,M4.1.0/3"
//   "" (cadena vacía)                  hora universal (UTC), sin zona local
// Ojo: las reglas de cambio de horario las fija cada país y cambian con los años. Si
// las noticias o las alarmas no suenan a la hora del reloj, lo primero es mirar en
// TZ.h la entrada de su ciudad/país (está ordenada alfabéticamente) y copiarla tal cual.
#define ZONA_HORARIA "CET-1CEST,M3.5.0,M10.5.0/3"

// --- ¿SE PUEDE FIAR LA HORA DEL RELOJ? ---
// Todo lo que programa un instante absoluto en el futuro (el temporizador de sueño, las
// alarmas, las noticias) necesita una hora de verdad, no una que parezca plausible.
//
// Lo que NO vale para comprobarlo es `time(nullptr) <= 0` ni `getLocalTime(&info, 100)`:
// las dos cosas se reducen a lo mismo. getLocalTime() en esp32-hal-time.c:115 solo mira
// `info->tm_year > (2016 - 1900)`, o sea únicamente que el reloj no esté a cero, y
// `time() <= 0` solo es distinto de cero tras un arranque en frío. Una hora desfasada
// pero con el año en este siglo PASA las dos comprobaciones, que es justo el fallo:
// el temporizador se programa sobre una base equivocada y caduca antes de lo pedido.
//
// Lo que sí funciona es enterarse de la sincronización en vez de suponerla. lwIP guarda
// el puntero a la función de aviso en una variable global y la llama cada vez que fija la
// hora, así que no se pierde por mirar tarde. Por eso esto es un `volatile bool` que se
// pone a true y no se vuelve a mirar: la información útil es "SNTP ya ha sincronizado
// alguna vez en esta ejecución", y esa pregunta tiene una sola respuesta que cambia.
volatile bool horaNtpSincronizada = false;

// Aviso de sincronización de SNTP. Solo se marca la primera vez, para que el terminal
// serie diga cuándo pasó sin repetir el mismo renglón en cada resincronización horaria.
void alSincronizarHoraNTP(struct timeval* tv) {
  if (!horaNtpSincronizada) {
    Serial.println("[HORA] Hora sincronizada por NTP: el temporizador de sueño ya es válido.");
  }
  horaNtpSincronizada = true;
}

// --- CONEXIONES HARDWARE PCM5102A ---
#define I2S_DOUT 17
#define I2S_BCLK 18
#define I2S_LRCK 19

// --- CONTROL DAC PCM5102A XSMT (pin 15 XSMT, HIGH=play LOW=mute) ---
// Requiere desoldar puente H3L y cablear pad central a GPIO15 vía 1k.
// Lleva 10kΩ a GND, de modo que el DAC está muteado desde el instante del reset.
#define PIN_DAC_XSMT 15   // GPIO 15 → 1k → XSMT del PCM5102A

// El amplificador PAM8403 no tiene línea de control que usar: su pin 12 (SHDN) va
// soldado a Vcc en la propia placa del módulo y queda habilitado por hardware, sin
// que intervenga el firmware.

// --- BOTÓN WIFI (GPIO14, pulsador a GND, pull-up interno) ---
#define PIN_BTN_WIFI 14   // Pulsación >1s borra las credenciales WiFi y reinicia en modo AP

// --- ESTADO DEL BOTÓN WIFI ---
unsigned long presionBotonInicio = 0;
bool botonPulsado = false;

// --- BOTONES DE MANDO (GPIO4/5/6, pulsadores a GND, pull-up interno) ---
// Los tres hacen lo mismo que sus equivalentes en la web, pero sin necesidad de
// tener el móvil o el portátil delante:
//
//   GPIO4  encendido / apagado      -> alterna, igual que el botón ON/OFF de la web
//   GPIO5  emisora siguiente        -> +1 con vuelta al principio (barrido circular)
//   GPIO6  emisora anterior         -> -1 con vuelta al final
//
// Pines elegidos: 4, 5 y 6 están libres en este módulo y, a diferencia de otros
// (0, 3, 45 y 46 son de strapping y arrancan o reinician el chip; 19 y 20 son el
// USB nativo; 26-32 y 33-37 los usa la PSRAM Octal), no condicionan nada del
// arranque. Los tres van con el pull-up interno del ESP32, así que el pulsador va
// directamente del pin a GND, sin resistencia externa, igual que el botón WiFi.
#define PIN_BTN_ENCENDER  4    // Alterna encendido/apagado de la radio
#define PIN_BTN_SIGUIENTE 5    // Emisora siguiente (barrido circular)
#define PIN_BTN_ANTERIOR  6    // Emisora anterior (barrido circular)

// antirrebote de los pulsadores. Un pulsador mecánico no cambia de nivel una sola
// vez: al cerrarlo y abrirlo genera entre 5 y 50 ms de ruido. Sin filtrarlo, una
// sola pulsación del botón de emisoras puede avanzar dos o tres emisoras. Aquí
// se exige que el nivel lleva un mínimo tiempo estable antes de darlo por bueno.
#define ANTIRREBOTE_MS 40

// Cada botón lleva su propio estado de antirrebote, para que dos pulsadores
// pulsados a la vez no se interfieran. Se guardan tres cosas: el nivel leído tal
// cual en la última vuelta, el nivel ya confirmado, y si hay un cambio pendiente
// de confirmar.
struct Antirrebote {
  uint8_t pin;
  bool nivelAnterior;      // último nivel leído, sin filtrar
  bool nivelFirme;         // nivel confirmado tras el antirrebote
  bool hayCambio;          // el nivel cambió y aún no se ha confirmado
  unsigned long cambioEn;  // cuándo se detectó ese cambio
};

Antirrebote btnEncender  = { PIN_BTN_ENCENDER,  false, false, false, 0 };
Antirrebote btnSiguiente = { PIN_BTN_SIGUIENTE, false, false, false, 0 };
Antirrebote btnAnterior  = { PIN_BTN_ANTERIOR,  false, false, false, 0 };

// Toma el nivel real del pin como nivel ya confirmado, para no inventarse ninguna
// pulsación en el arranque. Si un pulsador llega pulsado en el instante de alimentar,
// arrancar con nivelFirme = false haría que el firmware creyese que acaba de soltarse, y
// la primera pulsación real se perdería. Con el nivel leído de verdad, el que está
// pulsado no hace nada hasta que se suelte y se vuelva a pulsar.
void iniciarBoton(Antirrebote& boton) {
  bool nivel = (digitalRead(boton.pin) == LOW);
  boton.nivelAnterior = nivel;
  boton.nivelFirme = nivel;
  boton.hayCambio = false;
  boton.cambioEn = millis();
}

// --- ESTRUCTURA DE EMISORAS ---
struct Emisora {
  String nombre;
  String url;
};

// --- PERSISTENCIA DE LA LISTA DE EMISORAS ---
// La lista se guarda en un archivo de la partición FATFS (9,9 MB) y no en Preferences.
// Motivo: la partición nvs de este esquema de particiones es de solo 20 KB, y como cada
// añadido o borrado reescribe la lista entera, una lista de ~40 emisoras la agotaba.
// NVS es un log: cada reescritura reserva espacio nuevo hasta que se compacta, así que
// el espacio se dispara en pocos usos.
// Formato: una línea por emisora, "nombre|url". Por eso no se admiten saltos de línea
// ni el carácter '|' ni en el nombre ni en la URL.
#define RUTA_LISTA_EMISORAS "/emisoras.txt"
#define RUTA_LISTA_TEMPORAL "/emisoras.tmp"  // Archivo intermedio al guardar (ver guardarEmisorasEnFlash)
#define LIMITE_EMISORAS 200         // Tope de emisoras (memoria RAM y tamaño del archivo)
#define MAX_NOMBRE_EMISORA 48
#define MAX_URL_EMISORA 300
// Tope del texto .m3u que se acepta al importar, por memoria. Caben de sobra las
// MAX_EMISORAS con su nombre y su URL más largas.
#define TAM_MAX_IMPORT_M3U (128 * 1024)

std::vector<Emisora> listaEmisoras;
int emisoraActual = 0;
int volumenActual = 12;

// --- MODO NOTICIAS AUTOMÁTICAS ---
// Emisora de noticias por defecto si el usuario no fija ninguna: el índice dentro de la
// lista (contando desde 0). Con la lista de fábrica de este sketch (8 emisoras) es la
// nº 1, RNE - R1. Con una lista más larga se puede cambiar aquí el número para que sirva
// de punto de partida, aunque lo normal es elegirla en la página /config, que es lo que
// manda en cuanto se pulse "Guardar configuración".
#define INDICE_NOTICIAS 0      // Posición 1 (empezando a contar en 1) de la lista de emisoras
bool modoNoticias = false;      // Estado de la casilla de verificación (checkbox)
bool enPeriodoNoticias = false; // Indica si el periodo de noticias está activo ahora mismo
bool noticiasSinCambiar = false;// Periodo de noticias en modo "sin cambiar": no se toca el audio
int emisoraAnterior = 0;        // Emisora que sonaba antes del periodo de noticias (para volver a ella)

// --- EMISORAS CONFIGURABLES (noticias y alarmas) ---
// Las tres son configurables desde /config y comparten el mismo valor especial:
//   -1 = "la que esté sonando" (sin fijar). En las alarmas, la del momento; en las
//        noticias, el periodo NO cambia de emisora, de modo que no se le corta la
//        escucha al usuario cada hora.
int indiceEmisoraNoticias = INDICE_NOTICIAS;   // Emisora para el periodo de noticias
int indiceEmisoraAlarmaSemana = -1;            // Emisora para la alarma L-V (-1 = la que esté sonando)
int indiceEmisoraAlarmaFinDeSemana = -1;       // Emisora para la alarma S-D (-1 = la que esté sonando)

// --- ALARMAS DESPERTADOR (L-V y S-D) ---
bool alarmaSemana = false;           // Alarma de lunes a viernes activada
bool alarmaFinDeSemana = false;      // Alarma de sábado y domingo activada
int horaSemana = 6, minSemana = 0;   // Hora L-V (por defecto 6:00)
int horaFinDeSemana = 8, minFinDeSemana = 0; // Hora S-D (por defecto 8:00)
bool alarmaDisparadaHoy = false;     // La alarma de hoy ya ha sonado
time_t alarmaArmadaDesde = 0;        // Instante en que se armó la alarma (para esperar hasta la próxima hora)

// Espera por una hora NTP válida, para gestionarAlarmas() y para la ruta /alarmas.
// Tres variables para tres cosas distintas: si se está esperando (el booleano va aparte del
// instante a propósito, porque `millis()` vale 0 en el primer milisegundo y un 0 de sentinel
// no serviría), cuándo se empezó —que se mide con millis() y no con time(), porque mientras no
// hay hora de verdad el reloj no vale ni para comparar ni para armar— y si ya se avisó por el
// terminal, para no repetir el mismo renglón en cada vuelta del bucle.
bool esperandoHoraAlarma = false;       // Se está esperando una hora NTP válida
unsigned long esperaAlarmaDesdeMs = 0;  // Instante (millis) en que empezó la espera
bool avisoAlarmaSinHora = false;        // Ya se ha avisado de que se espera la hora

// --- TEMPORIZADOR DE SUEÑO (Dormir) ---
// El estado del temporizador lo tocan dos hilos distintos: las rutas /dormir y /status, que
// se atienden en el hilo del servidor web, y gestionarDormir()/detenerRadio(), que corren
// en loop(). Dejarlo a la vista no vale, y no por purismo: dormirHasta es un time_t de 64
// bits y en Xtensa se escribe en dos STORE de 32, así que una lectura simultánea puede
// devolver un valor partido (p.ej. el instante alto ya escrito y el bajo todavía no). Toda
// lectura y toda escritura pasan por los dos ayudantes de más abajo, que mantienen el
// candado durante la operación entera y por eso siempre devuelven un estado que existió.
portMUX_TYPE muxDormir = portMUX_INITIALIZER_UNLOCKED;
int minutosDormir = 0;               // Minutos configurados (0 = anulado)
time_t dormirHasta = 0;              // Instante en que debe detenerse la reproducción

// radioApagada necesita volatile pero no un candado: es un único byte alineado, y una
// lectura o una escritura de un byte sí es atómica en el ISA. Lo que volatile garantiza
// (y es justo lo que faltaba) es que el compilador no lo deje cacheado en un registro
// entre llamadas, que es lo que permitiría que el hilo del servidor y loop() llevaran
// un rato entero viendo valores distintos del mismo estado.
volatile bool radioApagada = true;   // true = radio apagada; arranca en OFF tras corte de alimentación
const int opcionesDormir[] = { 90, 80, 70, 60, 50, 40, 30, 20, 10, 5, 1, 0 };

// Lectura del temporizador de sueño con los dos valores JUNTOS, igual que
// instantaneaInfoEmisora() hace con los metadatos. Leerlos por separado daría una mezcla
// imposible (minutos nuevos junto al instante viejo) si el temporizador se rearma entre una
// lectura y la siguiente, que es justo lo que hace /status, que usa los dos en la misma
// respuesta. Se pasan por referencia y no se devuelve un struct a propósito: Arduino inserta
// los prototipos que detecta al principio del fichero, antes de la declaración de cualquier
// tipo propio, así que un tipo nuevo en la firma no se compila.
void leerTemporizadorDormir(int& minutos, time_t& hasta) {
  portENTER_CRITICAL(&muxDormir);
  minutos = minutosDormir;
  hasta = dormirHasta;
  portEXIT_CRITICAL(&muxDormir);
}

// Fija el temporizador de sueño de una sola vez, con los dos valores bajo el mismo candado,
// así que nunca queda un par incoherente a medias. Anularlo es simplemente fija(0, 0).
void fijarTemporizadorDormir(int minutos, time_t hasta) {
  portENTER_CRITICAL(&muxDormir);
  minutosDormir = minutos;
  dormirHasta = hasta;
  portEXIT_CRITICAL(&muxDormir);
}

// --- METADATOS QUE ENVÍA LA EMISORA (bloques ICy) ---
// La librería ESP32-audioI2S no expone los metadatos con funciones sueltas: los encola y los
// entrega de uno en uno en Audio::audio_info_callback cada vez que audio.loop() vacía esa cola.
// Aquí se copian a un buffer fijo para poder servirlos después en la ruta /status.
struct InfoEmisora {
  char titulo[144];       // StreamTitle: artista - canción
  char nombreIcy[80];     // icy-name: nombre con el que se identifica la emisora
  char descripcion[112];  // icy-description
  char genero[56];        // icy-genre
  char urlIcy[112];       // icy-url
  uint32_t bitrate;       // icy-br, en bits por segundo
};

InfoEmisora infoEmisora;
portMUX_TYPE muxInfoEmisora = portMUX_INITIALIZER_UNLOCKED;

// Copia un texto de la biblioteca a un buffer fijo: sustituye los caracteres de control
// (saltos de línea, tabuladores...) por espacios y, si el texto no cabe entero, lo recorta
// sin dejar a medias un carácter UTF-8 de varios bytes (tildes, emojis, símbolos).
void copiarInfoCampo(char* destino, size_t capacidad, const char* origen) {
  destino[0] = '\0';
  if (!origen) return;
  while (*origen == ' ' || *origen == '\t') origen++;  // Sin espacios al principio
  size_t n = 0;
  while (origen[n] && n < capacidad - 1) n++;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)origen[i];
    destino[i] = (c < 0x20 || c == 0x7F) ? ' ' : (char)c;
  }
  destino[n] = '\0';
  while (n > 0 && destino[n - 1] == ' ') destino[--n] = '\0';
  while (n > 0 && ((unsigned char)destino[n - 1] & 0xC0) == 0x80) destino[--n] = '\0';  // Bytes de continuación sueltos
  if (n > 0 && (unsigned char)destino[n - 1] >= 0xC0) destino[--n] = '\0';               // Byte inicial sin su continuación
}

// Callback de la biblioteca de audio: audio.loop() lo invoca en este mismo hilo con un
// evento por cada bloque ICy recibido. Solo se copia el texto, no se llama a ninguna
// función de audio porque get_info() mantiene bloqueada su cola mientras nos llama.
void alRecibirInfoAudio(Audio::msg_t mensaje) {
  if (!mensaje.msg) return;
  switch (mensaje.e) {
    case Audio::evt_streamtitle:
      portENTER_CRITICAL(&muxInfoEmisora);
      copiarInfoCampo(infoEmisora.titulo, sizeof(infoEmisora.titulo), mensaje.msg);
      portEXIT_CRITICAL(&muxInfoEmisora);
      break;
    case Audio::evt_name:
      portENTER_CRITICAL(&muxInfoEmisora);
      copiarInfoCampo(infoEmisora.nombreIcy, sizeof(infoEmisora.nombreIcy), mensaje.msg);
      portEXIT_CRITICAL(&muxInfoEmisora);
      break;
    case Audio::evt_icydescription:
      portENTER_CRITICAL(&muxInfoEmisora);
      copiarInfoCampo(infoEmisora.descripcion, sizeof(infoEmisora.descripcion), mensaje.msg);
      portEXIT_CRITICAL(&muxInfoEmisora);
      break;
    case Audio::evt_genre:
      portENTER_CRITICAL(&muxInfoEmisora);
      copiarInfoCampo(infoEmisora.genero, sizeof(infoEmisora.genero), mensaje.msg);
      portEXIT_CRITICAL(&muxInfoEmisora);
      break;
    case Audio::evt_icyurl:
      portENTER_CRITICAL(&muxInfoEmisora);
      copiarInfoCampo(infoEmisora.urlIcy, sizeof(infoEmisora.urlIcy), mensaje.msg);
      portEXIT_CRITICAL(&muxInfoEmisora);
      break;
    case Audio::evt_bitrate:
      // Aquí la biblioteca ya envía el número de bits por segundo, no un texto
      portENTER_CRITICAL(&muxInfoEmisora);
      infoEmisora.bitrate = (mensaje.arg1 > 0) ? (uint32_t)mensaje.arg1 : 0;
      portEXIT_CRITICAL(&muxInfoEmisora);
      break;
    default:
      return;  // El resto de eventos (log, VU, espectro...) no se usan aquí
  }
  Serial.printf("[META] %s: %s\n", mensaje.s, mensaje.msg);
}

// Instantánea de los metadatos actuales. /status se atiende en el hilo del servidor web,
// que no es el hilo que los escribe (el de loop()), de ahí la copia protegida.
void instantaneaInfoEmisora(InfoEmisora& destino) {
  portENTER_CRITICAL(&muxInfoEmisora);
  memcpy(&destino, &infoEmisora, sizeof(InfoEmisora));
  portEXIT_CRITICAL(&muxInfoEmisora);
}

// Vacía los metadatos al cambiar de emisora o al parar la radio, para no dejar en la web
// los datos de la emisión anterior.
void limpiarInfoEmisora() {
  portENTER_CRITICAL(&muxInfoEmisora);
  memset(&infoEmisora, 0, sizeof(InfoEmisora));
  portEXIT_CRITICAL(&muxInfoEmisora);
}

// --- MUTE DEL DAC: TODO EL CONTROL DE SONIDO DE LA RADIO ---
// MEDIDO EN HARDWARE: el chasquido al encender era el transitorio del
// propio PAM8403 al conmutar /SHDN. NO era la señal de audio ni el orden de los pines.
// Las pruebas que lo dejaron claro, todas arrancando desde la radio apagada:
//   1. Sin el amplificador -> silencio. El chasquido pasa por /SHDN.
//   2. Con el DAC muteado todo el tiempo -> CLAPEA. No es la señal del DAC.
//   3. Desmuteando el DAC 1,5 s después de conectar -> CLAPEA. No es el desmuteo.
//   4. Con el DAC entregando ceros digitales (0 V en la entrada) -> CLAPEA.
//   Y cambiar de emisora, donde el amplificador ya estaba encendido, NUNCA claquea.
// La salida del amplificador salta de 0 a lo que haya en la entrada en el
// instante de conmutar, y ese salto dura lo que dura el asentamiento interno (ms).
// Ningún retardo lo esconde: se oye igual de fuerte, solo más tarde.
//
// NOTA: Sigue habiendo un "clap" al dar y quitar alimentación al circuito
//       No hay ruido al encender o apagar desde los botones o la página de control
//
// POR ESO EL AMPLIFICADOR NO SE CONMUTA NUNCA. Su pin 12 (SHDN) va soldado a Vcc en
// la placa del propio módulo, o sea que el amplificador está habilitado por hardware y
// el firmware no lo controla. Encender y apagar la radio es, por tanto, solo mute y
// desmute del DAC, que sí es silencioso. Y como ya no hay conmutación, no hace falta
// ningún retardo: el sonido aparece en cuanto llega el audio, sin esperas.
//
void controlarDAC(bool sonando) {
  digitalWrite(PIN_DAC_XSMT, sonando ? HIGH : LOW);
  Serial.printf("[AMP] DAC %s\n", sonando ? "PLAY" : "MUTE");
}

// --- VIGILANCIA DE LA RED Y DE LA REPRODUCCIÓN ---
// En uso diario la red y la emisión se caen solas: el router se reinicia, cambia de
// canal, se va el internet un rato, el servidor de la emisora cierra la conexión o
// reinicia. Sin vigilancia, la radio se quedaría "encendida" y muda hasta que el
// usuario se diera cuenta y pulsara OFF y ON a mano. Estas dos tareas, que se repasan
// cada segundo junto con las noticias y las alarmas, dejan el estado real de la radio
// coherente con el que espera el usuario.
#define ESPERA_RECONEXION_WIFI_MS 30000UL   // Antes de intentar recuperar la conexión
#define ESPERA_1_REINTENTO_MS     15000UL   // Primer reintento de la emisión
#define ESPERA_2_REINTENTO_MS     30000UL
#define ESPERA_3_REINTENTO_MS     60000UL
#define ESPERA_MAX_REINTENTO_MS 300000UL   // Tope: a partir de aquí, cada 5 minutos

unsigned long ultimaComprobacionWifi = 0;
bool wifiCaido = false;             // true entre que se pierde la red y que vuelve

unsigned long ultimoIntentoAudio = 0;
unsigned long esperaReintentoAudio = ESPERA_1_REINTENTO_MS;
bool avisoSinAudio = false;         // true si la emisión se ha perdido y no ha vuelto

// --- INSTANCIAS ---
Audio audio;
AsyncWebServer server(80);
DNSServer dnsServer;         // Redirige cualquier dominio al portal cautivo
Preferences memoriaFlash;  // Instancia para manejar la memoria no volátil
bool almacenamientoEmisorasListo = false;  // true si la partición FATFS está montada

// --- ARRANQUE DE LA EMISIÓN: PARTE RÁPIDA Y PARTE LENTA, SEPARADAS ---
// Audio::connecttohost() NO devuelve hasta que la conexión con la emisora está
// establecida: resuelve el nombre, abre el socket y, si es https, hace el handshake
// TLS. Todo eso es bloqueante y puede tardar varios segundos (o mucho más si la emisora
// no contesta: el TCP reintenta el SYN durante bastante tiempo). Por eso el arranque se
// parte en dos:
//
//   1. La parte rápida (solo RAM: estado de encendido, temporizadores de reintento,
//      amplificador) puede ejecutarse desde cualquier sitio, incluido el hilo del
//      servidor web.
//   2. La parte lenta (stopSong + connecttohost) la ejecuta loop(), nunca una ruta
//      del servidor.
//
// Antes de esta separación, /seleccionar, /cambiar, /encender y /noticias llamaban a
// connecttohost() directamente desde el hilo de AsyncTCP. Mientras ese hilo estaba
// bloqueado en el handshake no podía atender NINGUNA otra petición, así que /status no
// respondía y la web pintaba el aviso "Sin conexión con la radio" mientras el audio sí
// sonaba. Con la separación, esas rutas solo anotan la petición y contestan al instante;
// el servidor queda libre para /status y el audio arranca en el siguiente ciclo de loop().
portMUX_TYPE muxPeticionStream = portMUX_INITIALIZER_UNLOCKED;
int  indiceStreamPendiente = 0;      // Emisora que hay que conectar
bool flagStreamPendiente = false;    // true = hay conexión pendiente de hacer
bool pendienteEsReintento = false;   // true = la vigilancia, no el usuario
bool flagParadaPendiente = false;    // true = hay stopSong() pendiente de hacer

// Anota el arranque de una emisión sin tocar la biblioteca de audio. La ejecuta el
// hilo del servidor web (o el de loop()); devuelve si el índice es válido.
bool prepararStreaming(int index, bool esReintento) {
  if (!indiceValido(index)) {
    Serial.printf("[STREAM] Emisora %d inexistente: no se reproduce nada\n", index);
    return false;
  }
  radioApagada = false;  // Si se inicia una reproducción, la radio ya no está apagada
  controlarDAC(true);    // Abrir el DAC. Es aquí, y solo aquí, donde se abre el sonido.
  // Un arranque pedido por el usuario (o por las alarmas y las noticias) deja la
  // vigilancia del audio como estaba: el primer reintento tiene que contar desde este
  // momento, no desde el conmutador anterior. En cambio, el reintento que hace la propia
  // vigilancia (esReintento = true) NO toca nada, porque si lo hiciera borraría justo lo
  // que se ha calculado: la espera creciente y el aviso de incidencia.
  ultimoIntentoAudio = millis();
  if (!esReintento) {
    esperaReintentoAudio = ESPERA_1_REINTENTO_MS;
    avisoSinAudio = false;
  }

  portENTER_CRITICAL(&muxPeticionStream);
  indiceStreamPendiente = index;
  pendienteEsReintento = esReintento;
  flagStreamPendiente = true;
  portEXIT_CRITICAL(&muxPeticionStream);
  return true;
}

// Anota una parada sin tocar la biblioteca de audio. La ejecuta loop().
void prepararParada() {
  portENTER_CRITICAL(&muxPeticionStream);
  flagParadaPendiente = true;
  portEXIT_CRITICAL(&muxPeticionStream);
}

// Ejecuta las partes lentas pendientes, y en este orden: primero parar, luego conectar.
// Así, si el usuario apaga y enciende muy rápido, se corta la emisión anterior antes
// de intentar la nueva y no se mezclan dos conexiones. La llama loop() y NINGÚN otro
// sitio, porque ambas operaciones bloquean.
void ejecutarStreamingPendiente() {
  int index = 0;
  bool conectar = false;
  bool parar = false;
  bool esReintento = false;

  portENTER_CRITICAL(&muxPeticionStream);
  if (flagParadaPendiente) {
    flagParadaPendiente = false;
    parar = true;
  }
  if (flagStreamPendiente) {
    flagStreamPendiente = false;
    index = indiceStreamPendiente;
    esReintento = pendienteEsReintento;
    conectar = true;
  }
  portEXIT_CRITICAL(&muxPeticionStream);

  if (parar) audio.stopSong();

  if (conectar) {
    Serial.printf("\n[STREAM] %s desde memoria: %s\n",
                  esReintento ? "Reintentando" : "Reproduciendo", listaEmisoras[index].nombre.c_str());
    audio.stopSong();
    limpiarInfoEmisora();  // Los metadatos de la nueva emisión llegarán solos, en cuanto envie
    audio.connecttohost(listaEmisoras[index].url.c_str());
  }
}

// --- ACCESO A LOS AJUSTES PERSISTENTES (Preferences) ---
// Todas las escrituras pasan por estos ayudantes en lugar de abrir el espacio de
// nombres a mano: comprueban que la Flash responde y, si no, avisan por el terminal
// serie en vez de perder el ajuste en silencio. La lectura de los ajustes se hace una
// sola vez, en setup(), con el mismo espacio de nombres ("radio_settings").
bool ajustesBegin(bool soloLectura) { return memoriaFlash.begin("radio_settings", soloLectura); }

bool guardarAjusteInt(const char* clave, int valor) {
  if (!ajustesBegin(false)) {
    Serial.printf("[AJUSTES] Flash no disponible: no se guarda %s\n", clave);
    return false;
  }
  bool ok = memoriaFlash.putInt(clave, valor);
  memoriaFlash.end();
  if (!ok) Serial.printf("[AJUSTES] No se pudo guardar %s\n", clave);
  return ok;
}

bool guardarAjusteBool(const char* clave, bool valor) {
  if (!ajustesBegin(false)) {
    Serial.printf("[AJUSTES] Flash no disponible: no se guarda %s\n", clave);
    return false;
  }
  bool ok = memoriaFlash.putBool(clave, valor);
  memoriaFlash.end();
  if (!ok) Serial.printf("[AJUSTES] No se pudo guardar %s\n", clave);
  return ok;
}

bool guardarAjusteTexto(const char* clave, const String& valor) {
  if (!ajustesBegin(false)) {
    Serial.printf("[AJUSTES] Flash no disponible: no se guarda %s\n", clave);
    return false;
  }
  bool ok = memoriaFlash.putString(clave, valor);
  memoriaFlash.end();
  if (!ok) Serial.printf("[AJUSTES] No se pudo guardar %s\n", clave);
  return ok;
}

bool borrarAjuste(const char* clave) {
  if (!ajustesBegin(false)) {
    Serial.printf("[AJUSTES] Flash no disponible: no se borra %s\n", clave);
    return false;
  }
  bool ok = memoriaFlash.remove(clave);
  memoriaFlash.end();
  if (!ok) Serial.printf("[AJUSTES] No se pudo borrar %s\n", clave);
  return ok;
}

// Las seis claves de las alarmas se guardan juntas, abriendo el espacio de nombres
// una sola vez: cada abrir/cerrar borra la copia en RAM de los ajustes y obliga a la
// Flash a reescribir la página, así que seis llamadas sueltas desgastan la partición
// mucho antes de lo necesario. Se mantiene el aviso por terminal si algo falla.
bool guardarAlarmasEnFlash() {
  if (!ajustesBegin(false)) {
    Serial.println("[AJUSTES] Flash no disponible: no se guarda la configuración de alarmas");
    return false;
  }
  bool ok = true;
  ok &= memoriaFlash.putBool("alarma_lv", alarmaSemana);
  ok &= memoriaFlash.putBool("alarma_finde", alarmaFinDeSemana);
  ok &= memoriaFlash.putInt("alarma_lv_h", horaSemana);
  ok &= memoriaFlash.putInt("alarma_lv_m", minSemana);
  ok &= memoriaFlash.putInt("alarma_finde_h", horaFinDeSemana);
  ok &= memoriaFlash.putInt("alarma_finde_m", minFinDeSemana);
  memoriaFlash.end();
  if (!ok) Serial.println("[AJUSTES] No se pudo guardar la configuración de alarmas");
  return ok;
}

// --- COMPROBACIONES DE ÍNDICE ---
// Cualquier acceso a listaEmisoras[] pasa por aquí: una referencia puede quedar fuera
// de rango si el usuario borra emisoras y el ajuste guardado aún no se ha revalidado.
bool indiceValido(int i) { return i >= 0 && i < (int)listaEmisoras.size(); }

// --- PROTOTIPOS DE FUNCIONES ---
void cargarEmisorasEstaticas();
void cargarEmisorasPersistidas();
void limpiarNamespaceEmisorasAntiguo();
void sembrarEmisorasIniciales();
bool montarAlmacenamientoEmisoras();
bool guardarEmisorasEnFlash();
void reindexarTrasBorrar(int borrado);
String validarEmisoraNueva(const String& nombre, const String& url);
bool cargarEmisorasDesdeM3U(const String& texto, std::vector<Emisora>& destino, int& descartadas, int& ignoradas);
String exportarEmisorasM3U();
String escaparJson(const String& texto);
String urlEncode(const String& texto);
String paramRequest(AsyncWebServerRequest* request, const char* clave);
void iniciarStreaming(int index, bool esReintento = false);
bool prepararStreaming(int index, bool esReintento);
void prepararParada();
void ejecutarStreamingPendiente();
bool reproducirSiEncendida(int index);
void detenerRadio(const char* motivo);
bool encenderRadio(const char* motivo);
void alRecibirInfoAudio(Audio::msg_t mensaje);
void instantaneaInfoEmisora(InfoEmisora& destino);
void limpiarInfoEmisora();
void gestionarNoticias();
void gestionarAlarmas();
void gestionarDormir();
void gestionarWiFi();
void gestionarAudio();
void gestionarBotonWiFi();
void gestionarBotonesMando();
void iniciarBoton(Antirrebote& boton);
bool tomarFlanco(Antirrebote& boton);
void alternarEncendidoPorBoton();
void moverEmisoraPorBoton(int paso);
int avanzarEmisoraCircular(int paso);
int minutosRestantesDormir(int minutos, time_t hasta);
const char* getHTML();
String getHTMLWifiConfig(const String& mensajeError = "");
String getHTMLWifiConfigResultado(bool exito, const String& ssid);
const char* getHTMLConfig();

void setup() {
  Serial.begin(115200);

  // Silenciar el audio ANTES de cualquier espera. Al alimentar, los pines de control
  // están sueltos y manda el hardware: el amplificador ya está habilitado (su pin 12
  // va soldado a Vcc dentro del módulo), así que amplifica desde el primer instante en
  // que hay 5 V la salida de un PCM5102A que todavía está arrancando. Con el delay(1000)
  // que está aquí debajo, ese ruido se oía durante todo ese segundo. Ver README §4.10.
  //
  // Lo que lo tapa es el resistor de 10 kΩ de XSMT a GND, que mantiene el DAC muteado
  // desde el instante del reset, antes incluso de que corra este código. El
  // digitalWrite de aquí solo reaffirma ese estado; el pinMode lo deja además en bajo
  // por su cuenta. Ver controlarDAC() y README §4.12.
  pinMode(PIN_DAC_XSMT, OUTPUT);
  digitalWrite(PIN_DAC_XSMT, LOW);       // DAC muteado: no entra audio

  // El respiro para el monitor serie va DESPUÉS del apagado: el puerto ya está listo
  // (es UART0 por el puente CH343, no hay enumeración USB que esperar), así que el
  // aviso de arriba se sigue viendo, pero ya no suena nada.
  delay(1000);

  Serial.println("\n=== INICIALIZANDO RADIO WEB ESP32-S3 ===");

  // Botón WiFi: pulsador a GND con resistencia pull-up interna activada
  pinMode(PIN_BTN_WIFI, INPUT_PULLUP);

  // Botones de mando (encendido y cambio de emisora): mismo montaje que el botón
  // WiFi, pulsador a GND con el pull-up interno del ESP32.
  pinMode(PIN_BTN_ENCENDER,  INPUT_PULLUP);
  pinMode(PIN_BTN_SIGUIENTE, INPUT_PULLUP);
  pinMode(PIN_BTN_ANTERIOR,  INPUT_PULLUP);

  // El antirrebote arranca con el nivel REAL de cada pin, no con "suelto o sin pulsar" (en reposo): si un
  // pulsador llega pulsado al dar alimentación, no debe interpretarse como una pulsación.
  iniciarBoton(btnEncender);
  iniciarBoton(btnSiguiente);
  iniciarBoton(btnAnterior);

  // Forzar activación de la PSRAM Octal para el búfer de streaming de audio
  if (psramInit()) {
    Serial.printf("PSRAM detectada correctamente. Tamaño total: %u bytes\n", (unsigned)ESP.getPsramSize());
  } else {
    Serial.println("¡ERROR CRÍTICO! PSRAM no detectada.");
  }

  // Cargar la lista de emisoras: la de fábrica solo se usa como semilla la primera
  // vez; a partir de entonces se recupera de la Flash y ya es totalmente editable
  cargarEmisorasPersistidas();

  // --- LEER ÚLTIMO ESTADO GUARDADO ---
  // Abrimos el espacio de almacenamiento permanente llamado "radio_settings" en modo lectura (true)
  memoriaFlash.begin("radio_settings", true);
  // Leemos los valores guardados. Si no existen (primera ejecución), asigna los valores por defecto (0 y 12)
  emisoraActual = memoriaFlash.getInt("last_station", 0);
  volumenActual = memoriaFlash.getInt("last_volume", 12);
  modoNoticias = memoriaFlash.getBool("news_auto", false);
  alarmaSemana = memoriaFlash.getBool("alarma_lv", false);
  alarmaFinDeSemana = memoriaFlash.getBool("alarma_finde", false);
  horaSemana = memoriaFlash.getInt("alarma_lv_h", 6);
  minSemana = memoriaFlash.getInt("alarma_lv_m", 0);
  horaFinDeSemana = memoriaFlash.getInt("alarma_finde_h", 8);
  minFinDeSemana = memoriaFlash.getInt("alarma_finde_m", 0);
  indiceEmisoraNoticias = memoriaFlash.getInt("emis_noticias", INDICE_NOTICIAS);
  indiceEmisoraAlarmaSemana = memoriaFlash.getInt("emis_alarma_lv", -1);
  indiceEmisoraAlarmaFinDeSemana = memoriaFlash.getInt("emis_alarma_sd", -1);
  memoriaFlash.end();  // Cerramos el canal de la memoria

  // Control de desbordamiento de seguridad por si el vector cambió de tamaño
  if (emisoraActual >= listaEmisoras.size() || emisoraActual < 0) {
    emisoraActual = 0;
  }
  if (indiceEmisoraNoticias < -1 || indiceEmisoraNoticias >= (int)listaEmisoras.size()) {
    // Referencia inválida: puede quedar fuera de rango si el usuario ha borrado emisoras
    // o si la lista se ha importado de nuevo. El -1 ("la que esté sonando") sí es válido.
    indiceEmisoraNoticias = (INDICE_NOTICIAS < (int)listaEmisoras.size()) ? INDICE_NOTICIAS : 0;
  }
  if (indiceEmisoraAlarmaSemana < -1 || indiceEmisoraAlarmaSemana >= (int)listaEmisoras.size()) {
    indiceEmisoraAlarmaSemana = -1;
  }
  if (indiceEmisoraAlarmaFinDeSemana < -1 || indiceEmisoraAlarmaFinDeSemana >= (int)listaEmisoras.size()) {
    indiceEmisoraAlarmaFinDeSemana = -1;
  }

  Serial.printf("Estado recuperado de Flash permanente -> Emisora ID: %d, Volumen: %d, Noticias automáticas: %s\n", emisoraActual, volumenActual, modoNoticias ? "ON" : "OFF");

  // ---- CONEXIÓN WIFI ----
  // Lee las credenciales guardadas en la Flash permanente
  memoriaFlash.begin("radio_settings", true);
  ssidWiFi = memoriaFlash.getString("wifi_ssid", "");
  passwordWiFi = memoriaFlash.getString("wifi_pass", "");
  memoriaFlash.end();

  if (ssidWiFi.length() > 0) {
    // Hay credenciales guardadas: intentar conectar a la red del usuario
    Serial.printf("Conectando a Wi-Fi \"%s\"", ssidWiFi.c_str());

    // Desactivar el ahorro de energía del módem ANTES de levantar la estación. El core lo
    // arranca activo para el ESP32-S3 (WIFI_PS_MIN_MODEM) y lo vuelve a aplicar en cada
    // WIFI_EVENT_STA_START, así que si no se desactiva aquí el módem duerme entre beacons
    // en cuanto la red se queda quieta. Con el audio sonando hay tráfico continuo y no se
    // nota; en cuanto el temporizador de sueño corta la emisión la red cae en silencio, el
    // módem se duerme y la asociación con el router se vuelve frágil justo cuando más
    // falta le hace. La radio va alimentada por la red, así que no hay coste que Compense.
    WiFi.setSleep(false);

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssidWiFi.c_str(), passwordWiFi.c_str());

    unsigned long inicio = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - inicio < 15000) {
      delay(500);
      Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
      wifiConfigurado = true;
      Serial.print("Conexión establecida. Dirección IP asignada: http://");
      Serial.println(WiFi.localIP());

      // Registrar el nombre mDNS para acceder sin IP
      if (MDNS.begin(nombreHostMDNS)) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("mDNS iniciado. Acceso por nombre: http://%s.local\n", nombreHostMDNS);
      } else {
        Serial.println("Error al iniciar mDNS. Use la dirección IP.");
      }
    } else {
      // No se pudo conectar: entrar en modo AP para reconfigurar desde el navegador
      Serial.println("¡Fallo de conexión WiFi! Entrando en modo AP de configuración...");
      ssidWiFi = "";
      passwordWiFi = "";
    }
  } else {
    // No hay credenciales guardadas: entrar en modo AP de configuración
    Serial.println("No hay credenciales WiFi guardadas. Entrando en modo AP de configuración...");
  }

  if (WiFi.status() != WL_CONNECTED) {
    // --- MODO AP (PORTAL CAUTIVO) ---
    enModoAP = true;
    WiFi.mode(WIFI_AP);
    WiFi.softAP(ap_ssid, ap_password);
    delay(500);
    Serial.println("AP de configuración creado:");
    Serial.printf("  Red WiFi:  %s\n", ap_ssid);
    Serial.printf("  Contraseña: %s\n", ap_password);
    Serial.printf("  IP AP:     http://%s\n", WiFi.softAPIP().toString().c_str());
    Serial.println("Conéctese a esa red y abra http://192.168.4.1 en su navegador.");
    dnsServer.start(53, "*", WiFi.softAPIP());
  }

  // ===================== ZONA HORARIA =====================
  // No hay nada que seleccionar aquí: la zona la fija la constante ZONA_HORARIA de
  // más arriba, que es la única línea del programa que hay que tocar para cambiar de
  // país. Se deja constancia en el terminal serie para saber con qué zona ha arrancado
  // y poder compararla con la hora del móvil si las alarmas no suenan a su hora.
  // Formato y lista de países: https://github.com/esp8266/Arduino/blob/master/cores/esp8266/TZ.h
  // (explicación en §5.2 del README.md)
  // ===========================================================================

  if (WiFi.status() == WL_CONNECTED && !enModoAP) {
    // Sincronizar la hora local por NTP con el horario de verano/invierno que marque
    // la zona horaria elegida. Sin internet no hay hora: las alarmas y el temporizador
    // de sueño no se programan (lo avisan por el terminal serie).
    //
    // Antes de arrancar NTP se registra el aviso de sincronización. Es lo que permite
    // distinguir "SNTP ya ha fijado la hora" de "el reloj tiene una hora que parece
    // buena": sin esto, el temporizador de sueño se apoya en time() y programa sobre
    // una base desfasada (ver el bloque de horaNtpSincronizada más arriba).
    sntp_set_time_sync_notification_cb(alSincronizarHoraNTP);
    if (ZONA_HORARIA[0] != '\0') {
      configTzTime(ZONA_HORARIA, "pool.ntp.org", "time.nist.gov");
      Serial.printf("[HORA] Zona horaria: %s (cambiable en ZONA_HORARIA, ver README §5.2)\n", ZONA_HORARIA);
    } else {
      // Cadena vacía = hora universal (UTC), sin ajuste de zona local
      configTime(0, 0, "pool.ntp.org", "time.nist.gov");
      Serial.println("[HORA] Sin zona horaria configurada: se usará la hora universal (UTC).");
    }
    Serial.println("[HORA] Sincronización de hora NTP iniciada.");
  }

  // Configurar pines de audio digital I2S hacia el DAC PCM5102A
  audio.setPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  audio.setVolume(volumenActual);

  // Recoger los metadatos que envían las emisoras (StreamTitle, nombre, género, bitrate...).
  // Debe registrarse ANTES de conectar con cualquier emisora: mientras no haya callback
  // la biblioteca no encola nada y no se recibe ningún metadato.
  Audio::audio_info_callback = alRecibirInfoAudio;

  // --- CONFIGURACIÓN DEL SERVIDOR WEB ASÍNCRONO ---

  if (enModoAP) {
    // ===== PORTAL CAUTIVO: PÁGINA DE CONFIGURACIÓN DEL WIFI =====
    server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
      request->send(200, "text/html", getHTMLWifiConfig());
    });

    // Escaneo de redes disponibles
    server.on("/scan", HTTP_GET, [](AsyncWebServerRequest* request) {
      String json = "{\"redes\":[";
      int n = WiFi.scanNetworks();
      bool primera = true;
      for (int i = 0; i < n; i++) {
        if (!primera) json += ",";
        primera = false;
        // El nombre de la red lo pone quien la emite: si trae comillas o barras, sin
        // escapar el JSON quedaría roto y el escaneo no funcionaría en el navegador.
        json += "{\"ssid\":\"" + escaparJson(String(WiFi.SSID(i))) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
      }
      json += "]}";
      request->send(200, "application/json", json);
    });

    // Guardar credenciales, conectar y reiniciar
    server.on("/save", HTTP_GET, [](AsyncWebServerRequest* request) {
      if (!request->hasParam("ssid")) {
        request->send(200, "text/html", getHTMLWifiConfig("No se recibió el nombre de la red WiFi."));
        return;
      }
      String ssidNuevo = request->getParam("ssid")->value();
      String passNuevo = request->hasParam("pass") ? request->getParam("pass")->value() : "";

      ssidNuevo.trim();
      passNuevo.trim();
      if (ssidNuevo.length() == 0) {
        request->send(200, "text/html", getHTMLWifiConfig("Debe indicar el nombre de la red WiFi."));
        return;
      }

      // Guardar en la Flash permanente
      guardarAjusteTexto("wifi_ssid", ssidNuevo);
      guardarAjusteTexto("wifi_pass", passNuevo);

      Serial.printf("[WIFI] Credenciales guardadas. Intentando conectar a \"%s\"...\n", ssidNuevo.c_str());

      // Intentar conectar
      // Mismo motivo que en setup(): el core aplica WIFI_PS_MIN_MODEM en cada arranque de la
      // estación y esta conexión va a sobrevivir a un reinicio. Sin desactivarlo, el módem
      // vuelve a dormirse en cuanto la radio deja de emitir y el problema regresa.
      WiFi.setSleep(false);
      WiFi.mode(WIFI_STA);
      WiFi.begin(ssidNuevo.c_str(), passNuevo.c_str());

      unsigned long inicio = millis();
      bool ok = false;
      while (millis() - inicio < 15000) {
        delay(500);
        if (WiFi.status() == WL_CONNECTED) { ok = true; break; }
      }

      if (ok) {
        Serial.println("[WIFI] ¡Conectado! El sistema se reiniciará en modo RADIO.");
        request->send(200, "text/html", getHTMLWifiConfigResultado(true, ssidNuevo));
        delay(2000);
        ESP.restart();
      } else {
        // Borrar credenciales erróneas para que no se quede bloqueado
        Serial.println("[WIFI] Error: no se pudo conectar con esas credenciales.");
        borrarAjuste("wifi_ssid");
        borrarAjuste("wifi_pass");
        ssidWiFi = "";
        passwordWiFi = "";
        request->send(200, "text/html", getHTMLWifiConfigResultado(false, ssidNuevo));
        delay(3000);
        ESP.restart();  // Reinicia y vuelve a entrar en modo AP
      }
    });

    // Redirigir cualquier otra petición (portal cautivo) a la página de configuración
    server.onNotFound([](AsyncWebServerRequest* request) {
      request->redirect("/");
    });

    server.begin();
    Serial.println("Portal cautivo de configuración activo en http://192.168.4.1");
    return;  // No se configura el servidor de la radio en modo AP
  }

  // ===== MODO RADIO: INTERFAZ EN http://Radio_ESP32.local =====

  // Raíz: sirve directamente la interfaz de la radio (acceso por mDNS sin IP)
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
    request->send(200, "text/html", getHTML());
  });

  // Ruta alternativa por compatibilidad
  server.on("/Radio_ESP32", HTTP_GET, [](AsyncWebServerRequest* request) {
    request->send(200, "text/html", getHTML());
  });

  server.on("/status", HTTP_GET, [](AsyncWebServerRequest* request) {
    // Metadatos que está enviando ahora mismo la emisora (los recibe la biblioteca de audio)
    InfoEmisora meta;
    instantaneaInfoEmisora(meta);

    // indiceValido() en lugar de listaEmisoras[emisoraActual]: si la lista se quedara
    // vacía, /status debe seguir devolviendo JSON válido en vez de leer fuera de rango.
    String nombreActual = indiceValido(emisoraActual) ? listaEmisoras[emisoraActual].nombre : String("");

    // Una sola lectura del temporizador para los dos campos. Leerlos por separado
    // devolvería un "dormir" de un estado y un "dormirSet" de otro si el usuario pulsara
    // el temporizador justo mientras se pinta esta respuesta.
    int    dormirMinutos;
    time_t dormirHastaInstante;
    leerTemporizadorDormir(dormirMinutos, dormirHastaInstante);

    String json = "{\"emisora\":\"" + escaparJson(nombreActual) +
      "\",\"indice\":" + String(emisoraActual) +
      ",\"volumen\":" + String(volumenActual) +
      ",\"noticias\":" + String(modoNoticias ? "true" : "false") +
      ",\"alarmaLv\":" + String(alarmaSemana ? "true" : "false") +
      ",\"alarmaSd\":" + String(alarmaFinDeSemana ? "true" : "false") +
      ",\"hlv\":" + String(horaSemana) + ",\"mlv\":" + String(minSemana) +
      ",\"hfinde\":" + String(horaFinDeSemana) + ",\"mfinde\":" + String(minFinDeSemana) +
      ",\"dormir\":" + String(minutosRestantesDormir(dormirMinutos, dormirHastaInstante)) + ",\"dormirSet\":" + String(dormirMinutos) +
      ",\"radioOff\":" + String(radioApagada ? "true" : "false") +
      // "horaOk" dice si la hora NTP ya es de fiar. Va aparte de "error" porque no es un
      // fallo del audio: sin hora lo que no funciona son las alarmas y las noticias, y eso
      // se quiere saber también con la radio apagada, que es cuando más molesta es no saber
      // si la alarma de la mañana va a sonar. Deliberadamente NO depende de radioApagada.
      ",\"horaOk\":" + String(horaNtpSincronizada ? "true" : "false") +
      // "error" lleva el motivo de la incidencia actual o cadena vacía si todo va bien.
      // La web lo muestra en rojo: así el usuario distingue "no suena" de "el amplificador
      // está roto" y no gasta la batería reiniciando la radio sin motivo.
      ",\"error\":\"" + escaparJson(String(avisoSinAudio ? "sin audio: reintentando" : "")) +
      "\",\"meta\":{\"titulo\":\"" + escaparJson(String(meta.titulo)) +
      "\",\"nombreIcy\":\"" + escaparJson(String(meta.nombreIcy)) +
      "\",\"descripcion\":\"" + escaparJson(String(meta.descripcion)) +
      "\",\"genero\":\"" + escaparJson(String(meta.genero)) +
      "\",\"urlIcy\":\"" + escaparJson(String(meta.urlIcy)) +
      "\",\"bitrate\":" + String(meta.bitrate) + "}}";
    request->send(200, "application/json", json);
  });

  server.on("/emisoras", HTTP_GET, [](AsyncWebServerRequest* request) {
    String json = "{\"emisoras\":[";
    for (size_t i = 0; i < listaEmisoras.size(); i++) {
      if (i > 0) json += ",";
      json += "\"" + escaparJson(listaEmisoras[i].nombre) + "\"";
    }
    json += "]}";
    request->send(200, "application/json", json);
  });

  server.on("/seleccionar", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (request->hasParam("idx")) {
      int idx = request->getParam("idx")->value().toInt();
      if (indiceValido(idx)) {
        emisoraActual = idx;

        // GUARDAR EMISORA SELECCIONADA EN LA FLASH PERMANENTE
        guardarAjusteInt("last_station", emisoraActual);

        // Solo se anota: la conexión la hace loop(). Si se conectara aquí, este hilo
        // se quedaría bloqueado y /status dejaría de responder mientras tanto.
        prepararStreaming(emisoraActual, false);
      } else {
        Serial.printf("[RADIO] /seleccionar: índice %d fuera de rango (%d emisoras)\n", idx, (int)listaEmisoras.size());
      }
    }
    request->send(200, "text/plain", "OK");
  });

  server.on("/cambiar", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (request->hasParam("dir") && listaEmisoras.size() > 0) {
      String dir = request->getParam("dir")->value();
      int paso = 0;
      if (dir == "sig") paso = 1;
      else if (dir == "ant") paso = -1;

      // El mismo barrido circular que usan los pulsadores (avanzarEmisoraCircular):
      // da igual cuántas emisoras haya en la lista, y si la lista ha cambiado y el
      // índice guardado se ha quedado fuera de rango, parte de la primera. Con paso
      // 0 (una "dir" que no es sig/ant) deja la emisora como estaba, como antes.
      int nuevo = avanzarEmisoraCircular(paso);
      if (nuevo >= 0) {
        emisoraActual = nuevo;

        // GUARDAR EMISORA SELECCIONADA EN LA FLASH PERMANENTE
        guardarAjusteInt("last_station", emisoraActual);

        prepararStreaming(emisoraActual, false);  // La conexión la hace loop()
      }
    }
    request->send(200, "text/plain", "OK");
  });

  server.on("/volumen", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (request->hasParam("val")) {
      volumenActual = request->getParam("val")->value().toInt();
      if (volumenActual < 0) volumenActual = 0;
      if (volumenActual > 21) volumenActual = 21;
      audio.setVolume(volumenActual);

      // GUARDAR VOLUMEN EN LA FLASH PERMANENTE
      guardarAjusteInt("last_volume", volumenActual);
    }
    request->send(200, "text/plain", "OK");
  });

  server.on("/noticias", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (request->hasParam("val")) {
      bool nuevoEstado = request->getParam("val")->value() == "1";

      // Si se desactiva la casilla durante el periodo de noticias, volvemos a la emisora
      // anterior. Se usa solicitarSiEncendida() y no iniciarStreaming() a propósito: si
      // el usuario ha apagado la radio, desactivar la casilla NO puede volver a encenderla.
      // (invariante de encendido; ver también /apagar y gestionarNoticias)
      if (!nuevoEstado && enPeriodoNoticias) {
        bool sinCambiar = noticiasSinCambiar;
        enPeriodoNoticias = false;
        noticiasSinCambiar = false;
        if (sinCambiar) {
          // El periodo estaba en modo "la que esté sonando": no hubo conmutación, así que
          // no se reinicia nada. Si no, se cortaría el audio para volver a la misma
          // emisora que ya está sonando.
          Serial.println("[NOTICIAS] Desactivado durante el periodo (sin cambio de emisora): la radio sigue igual");
        } else {
          int vuelta = indiceValido(emisoraAnterior) ? emisoraAnterior : 0;
          emisoraActual = vuelta;
          if (solicitarSiEncendida(vuelta)) {
            Serial.printf("[NOTICIAS] Desactivado durante el periodo -> Volviendo a emisora %d: %s\n", vuelta, listaEmisoras[vuelta].nombre.c_str());
          } else {
            Serial.println("[NOTICIAS] Desactivado durante el periodo -> la radio sigue apagada");
          }
        }
      }

      modoNoticias = nuevoEstado;
      Serial.printf("[NOTICIAS] Casilla de verificación: %s\n", modoNoticias ? "ACTIVADA (ON)" : "DESACTIVADA (OFF)");

      // GUARDAR ESTADO DE LA CASILLA EN LA FLASH PERMANENTE
      guardarAjusteBool("news_auto", modoNoticias);
    }
    request->send(200, "text/plain", "OK");
  });

  server.on("/alarmas", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (request->hasParam("lv")) alarmaSemana = request->getParam("lv")->value() == "1";
    if (request->hasParam("finde")) alarmaFinDeSemana = request->getParam("finde")->value() == "1";
    if (request->hasParam("hlv")) horaSemana = request->getParam("hlv")->value().toInt();
    if (request->hasParam("mlv")) minSemana = request->getParam("mlv")->value().toInt();
    if (request->hasParam("hfinde")) horaFinDeSemana = request->getParam("hfinde")->value().toInt();
    if (request->hasParam("mfinde")) minFinDeSemana = request->getParam("mfinde")->value().toInt();

    if (horaSemana < 0) horaSemana = 0; if (horaSemana > 23) horaSemana = 23;
    if (minSemana < 0) minSemana = 0; if (minSemana > 59) minSemana = 59;
    if (horaFinDeSemana < 0) horaFinDeSemana = 0; if (horaFinDeSemana > 23) horaFinDeSemana = 23;
    if (minFinDeSemana < 0) minFinDeSemana = 0; if (minFinDeSemana > 59) minFinDeSemana = 59;

    // GUARDAR CONFIGURACIÓN DE ALARMAS EN LA FLASH PERMANENTE (las 6 claves, de una vez)
    guardarAlarmasEnFlash();

    // Guardar o cambiar una hora rearma la alarma para el próximo instante válido, pero
    // NO toca el estado de encendido: apagar la radio es cosa de /apagar, del botón
    // ON/OFF o de la caducidad del temporizador de sueño, nunca de /alarmas.
    alarmaDisparadaHoy = false;
    if (horaNtpSincronizada) {
      alarmaArmadaDesde = time(nullptr);
    } else {
      // Sin hora de verdad, el instante de armado no se puede fijar con time(): sería una
      // base desfasada y la alarma de hoy podría quedar bloqueada o dispararse mal. Se
      // apunta la espera y la resuelve gestionarAlarmas() cuando llegue la hora (§5.2).
      esperandoHoraAlarma = true;
      esperaAlarmaDesdeMs = millis();
      Serial.println("[ALARMAS] Sin hora NTP todavía: el armado se hara al sincronizar.");
    }

    Serial.printf("[ALARMAS] L-V:%s %02d:%02d | S-D:%s %02d:%02d\n",
      alarmaSemana ? "ON" : "OFF", horaSemana, minSemana,
      alarmaFinDeSemana ? "ON" : "OFF", horaFinDeSemana, minFinDeSemana);
    request->send(200, "text/plain", "OK");
  });

  server.on("/dormir", HTTP_GET, [](AsyncWebServerRequest* request) {
    // Esta ruta gestiona SOLO el temporizador de sueño: nunca cambia el estado de
    // encendido. Encender la radio es responsabilidad exclusiva de /encender,
    // /seleccionar, /cambiar o de la alarma, de modo que anular o programar el
    // temporizador con la radio apagada no la pone en marcha.
    if (radioApagada) {
      // Sin reproducción no hay nada que temporizar. La regla se aplica AQUÍ, en el
      // servidor, y no solo en el botón del navegador: de lo contrario una llamada
      // suelta a /dormir armaría un temporizador que caducaría sin haber sonado nada.
      fijarTemporizadorDormir(0, 0);
      Serial.println("[DORMIR] Radio apagada: temporizador de sueño anulado.");
      request->send(200, "text/plain", "0");
      return;
    }
    // Todo lo que viene a continuación lee y escribe un valor local (minutos) y solo toca
    // el estado compartido una vez, al final, con fijarTemporizadorDormir(). Así el
    // camino corto no deja el par (minutos, hasta) a medias para el hilo de loop().
    int minutos = 0;
    if (request->hasParam("min")) {
      minutos = request->getParam("min")->value().toInt();
    } else {
      // Ciclo: 90, 80 ... 10, 0 (off), y vuelta a 90
      int numOpciones = sizeof(opcionesDormir) / sizeof(opcionesDormir[0]);
      int actual;
      time_t actualHasta;
      leerTemporizadorDormir(actual, actualHasta);
      int indice = -1;
      for (int i = 0; i < numOpciones; i++) {
        if (opcionesDormir[i] == actual) { indice = i; break; }
      }
      minutos = opcionesDormir[(indice + 1) % numOpciones];
    }
    if (minutos <= 0) {
      fijarTemporizadorDormir(0, 0);
      minutos = 0;
      Serial.println("[DORMIR] Temporizador de sueño anulado.");
    } else {
      time_t ahora = time(nullptr);
      if (!horaNtpSincronizada) {
        // Sin hora NTP no se puede fijar un instante absoluto de corte:
        // no se programa el temporizador (si no, caducaría de inmediato al sincronizar).
        fijarTemporizadorDormir(0, 0);
        minutos = 0;
        Serial.println("[DORMIR] Sin hora NTP sincronizada: temporizador no programado.");
      } else {
        fijarTemporizadorDormir(minutos, ahora + (long)minutos * 60);
        Serial.printf("[DORMIR] Reproducción programada para detenerse en %d min\n", minutos);
      }
    }
    request->send(200, "text/plain", String(minutos));
  });

  // Encender la radio: única vía explícita de encendido tras un corte de alimentación
  server.on("/encender", HTTP_GET, [](AsyncWebServerRequest* request) {
    bool ok = encenderRadio("pulsación del botón ON/OFF de la web");
    request->send(200, "text/plain", ok ? "OK" : "ERROR");
  });

  server.on("/apagar", HTTP_GET, [](AsyncWebServerRequest* request) {
    Serial.println("[RADIO] Apagando por el botón ON/OFF.");
    detenerRadio("pulsación del botón ON/OFF");  // Corta el audio y deja el estado a cero
    request->send(200, "text/plain", "OK");
  });

  // Borrar credenciales WiFi guardadas y reiniciar en modo AP (portal cautivo)
  server.on("/reconfigurar", HTTP_GET, [](AsyncWebServerRequest* request) {
    Serial.println("[WIFI] Solicitada reconfiguración. Borrando credenciales...");
    borrarAjuste("wifi_ssid");
    borrarAjuste("wifi_pass");
    request->send(200, "text/html", "<!DOCTYPE html><html><body><h2 style='font-family:sans-serif'>Reiniciando en modo de configuración WiFi...</h2></body></html>");
    delay(1500);
    ESP.restart();
  });

  // Página de configuración: emisora de noticias y emisoras de las alarmas
  server.on("/config", HTTP_GET, [](AsyncWebServerRequest* request) {
    request->send(200, "text/html", getHTMLConfig());
  });

  // Datos actuales de configuración (lista de emisoras + selecciones)
  server.on("/config_data", HTTP_GET, [](AsyncWebServerRequest* request) {
    String json = "{\"emisoras\":[";
    for (size_t i = 0; i < listaEmisoras.size(); i++) {
      if (i > 0) json += ",";
      json += "\"" + escaparJson(listaEmisoras[i].nombre) + "\"";
    }
    json += "],\"noticias\":" + String(indiceEmisoraNoticias) +
            ",\"lv\":" + String(indiceEmisoraAlarmaSemana) +
            ",\"sd\":" + String(indiceEmisoraAlarmaFinDeSemana) +
            ",\"limite\":" + String(LIMITE_EMISORAS) +
            ",\"guardado\":" + String(almacenamientoEmisorasListo ? "true" : "false") +
            ",\"bytes\":" + String((int)bytesListaEmisoras()) + "}";
    request->send(200, "application/json", json);
  });

  // Guardar la configuración de emisoras (noticias, alarma L-V, alarma S-D)
  server.on("/config_save", HTTP_GET, [](AsyncWebServerRequest* request) {
    bool guardado = false;
    if (request->hasParam("noticias") && request->hasParam("lv") && request->hasParam("sd")) {
      int n = request->getParam("noticias")->value().toInt();
      int lv = request->getParam("lv")->value().toInt();
      int sd = request->getParam("sd")->value().toInt();

      // Validar y aplicar límites. Las tres referencias admiten el -1 ("la que esté
      // sonando"), y cualquier número fuera de la lista (el usuario ha borrado emisoras
      // o ha cargado un .m3u nuevo) se sustituye por un valor sensato: para las noticias
      // la de por defecto, para las alarmas el -1, que es su valor inicial.
      if (n < -1 || n >= (int)listaEmisoras.size())
        n = (INDICE_NOTICIAS < (int)listaEmisoras.size()) ? INDICE_NOTICIAS : 0;
      if (lv < -1 || lv >= (int)listaEmisoras.size()) lv = -1;
      if (sd < -1 || sd >= (int)listaEmisoras.size()) sd = -1;

      indiceEmisoraNoticias = n;
      indiceEmisoraAlarmaSemana = lv;
      indiceEmisoraAlarmaFinDeSemana = sd;

      // Guardar en la Flash permanente
      guardarAjusteInt("emis_noticias", n);
      guardarAjusteInt("emis_alarma_lv", lv);
      guardarAjusteInt("emis_alarma_sd", sd);

      Serial.printf("[CONFIG] Noticias: %s | Alarma L-V: %s | Alarma S-D: %s\n",
        indiceEmisoraNoticias == -1 ? "la que esté sonando" : String(indiceEmisoraNoticias).c_str(),
        indiceEmisoraAlarmaSemana == -1 ? "la que esté sonando" : String(indiceEmisoraAlarmaSemana).c_str(),
        indiceEmisoraAlarmaFinDeSemana == -1 ? "la que esté sonando" : String(indiceEmisoraAlarmaFinDeSemana).c_str());
      guardado = true;
    }
    request->send(200, "text/plain", guardado ? "OK" : "ERROR");
  });

  // Redirección 303 tras un POST: el navegador vuelve a /config con GET y la página
  // vuelve a pedir la lista, sin depender de JavaScript. El resultado viaja en la
  // query (?ok= / ?err=) porque el cuerpo del POST se pierde al redirigir.
  auto redirigir = [](AsyncWebServerRequest* request, const String& destino) {
    request->redirect(destino, 303);  // 303 = ver el resultado con un GET
  };

  // Añadir una emisora (POST). Al terminar redirige a /config para que la página
  // vuelva a pedir la lista a /config_data y se vea el resultado sin JavaScript.
  server.on("/config_add", HTTP_POST, [&](AsyncWebServerRequest* request) {
    String nombre = paramRequest(request, "name");
    String url    = paramRequest(request, "url");
    nombre.trim();
    url.trim();
    if (nombre.length() == 0 && url.length() == 0) {
      Serial.println("[EMISORAS] El POST no traía ningún campo: revisa el formulario");
    }

    String error = validarEmisoraNueva(nombre, url);
    if (error.length() > 0) {
      Serial.printf("[EMISORAS] Añadida rechazada: %s\n", error.c_str());
      redirigir(request, String("/config?err=") + urlEncode(error));
      return;
    }

    listaEmisoras.push_back({ nombre, url });
    if (!guardarEmisorasEnFlash()) {
      listaEmisoras.pop_back();  // no se ha podido guardar: no se queda solo en memoria
      Serial.println("[EMISORAS] Añadida rechazada: fallo al escribir en la Flash");
      redirigir(request, String("/config?err=") + urlEncode("No se ha podido guardar en la memoria permanente"));
      return;
    }
    Serial.printf("[EMISORAS] Añadida: %s -> %s (%d emisoras, %d bytes)\n",
                  nombre.c_str(), url.c_str(), (int)listaEmisoras.size(), (int)bytesListaEmisoras());
    // Se devuelve la posición: la nueva emisora queda al final de una lista larga y, si
    // no se dice, el usuario no la ve aunque se haya guardado bien
    redirigir(request, String("/config?ok=add&n=") + urlEncode(nombre) +
                      "&pos=" + String((int)listaEmisoras.size()));
  });

  // Borrar una emisora (POST) y reindexar las referencias que dependían de su posición
  server.on("/config_del", HTTP_POST, [&](AsyncWebServerRequest* request) {
    String idxTexto = paramRequest(request, "idx");
    if (idxTexto.length() == 0) {
      redirigir(request, String("/config?err=") + urlEncode("No se ha indicado que emisora borrar"));
      return;
    }
    int idx = idxTexto.toInt();
    if (idx < 0 || idx >= (int)listaEmisoras.size()) {
      redirigir(request, String("/config?err=") + urlEncode("La indicacion de la emisora no es valida"));
      return;
    }
    if (listaEmisoras.size() <= 1) {
      redirigir(request, String("/config?err=") + urlEncode("No se puede borrar la ultima emisora"));
      return;
    }

    String nombre = listaEmisoras[idx].nombre;
    String url    = listaEmisoras[idx].url;
    listaEmisoras.erase(listaEmisoras.begin() + idx);
    if (!guardarEmisorasEnFlash()) {
      // No se ha podido persistir: se devuelve la emisora a su sitio. Si se dejara el
      // borrado solo en memoria, la lista de esta sesión y la de la Flash divergirían y
      // la emisora reaparecería al reiniciar, sin avisar. Antes es mejor que no se borre.
      listaEmisoras.insert(listaEmisoras.begin() + idx, { nombre, url });
      Serial.printf("[EMISORAS] Borrada rechazada: %s (no se ha podido guardar en la Flash)\n", nombre.c_str());
      redirigir(request, String("/config?err=") + urlEncode("No se ha podido guardar en la memoria permanente: la emisora no se ha borrado"));
      return;
    }
    reindexarTrasBorrar(idx);
    Serial.printf("[EMISORAS] Borrada: %s (%d emisoras, %d bytes)\n",
                  nombre.c_str(), (int)listaEmisoras.size(), (int)bytesListaEmisoras());
    redirigir(request, String("/config?ok=del&n=") + urlEncode(nombre));
  });

  // Descargar la lista actual de emisoras como fichero .m3u. Es la contraparte de
  // /config_import: lo que se guarda se puede volver a cargar sin perder los nombres.
  server.on("/config_export", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (listaEmisoras.empty()) {
      request->send(200, "text/plain", "No hay emisoras que exportar.");
      return;
    }
    String m3u = exportarEmisorasM3U();
    Serial.printf("[EMISORAS] Lista exportada: %d emisoras, %d bytes\n", (int)listaEmisoras.size(), (int)m3u.length());
    AsyncWebServerResponse* respuesta = request->beginResponse(200, "audio/x-mpegurl", m3u);
    respuesta->addHeader("Content-Disposition", "attachment; filename=\"radio_esp32_emisoras.m3u\"");
    request->send(respuesta);
  });

  // Importar una lista .m3u: SUSTITUYE por completo la lista actual de emisoras.
  // El texto llega en un POST normal (campo "contenido"), no como subida multipart: el
  // navegador vuelca el fichero en un textarea y así el servidor no tiene que analizar
  // ficheros binarios, que es donde estos servidores suelen fallar.
  server.on("/config_import", HTTP_POST, [&](AsyncWebServerRequest* request) {
    String texto = paramRequest(request, "contenido");
    texto.trim();
    if (texto.length() == 0) {
      redirigir(request, String("/config?err=") + urlEncode("No se ha recibido ninguna lista .m3u"));
      return;
    }
    if (texto.length() > TAM_MAX_IMPORT_M3U) {
      redirigir(request, String("/config?err=") + urlEncode("La lista es demasiado grande (max. "
                     + String(TAM_MAX_IMPORT_M3U / 1024) + " KB)"));
      return;
    }

    std::vector<Emisora> nuevas;
    int descartadas = 0, ignoradas = 0;
    if (!cargarEmisorasDesdeM3U(texto, nuevas, descartadas, ignoradas)) {
      Serial.printf("[EMISORAS] Importacion rechazada: sin URLs validas (%d lineas ignoradas)\n", ignoradas);
      redirigir(request, String("/config?err=") + urlEncode("La lista no contiene ninguna URL valida (http:// o https://)"));
      return;
    }

    // Se intercambia la lista entera de golpe (un swap, no una copia de todas las
    // cadenas) y se guarda la anterior por si la escritura en la Flash falla.
    std::vector<Emisora> anteriores;
    anteriores.swap(listaEmisoras);
    listaEmisoras.swap(nuevas);

    if (!guardarEmisorasEnFlash()) {
      listaEmisoras.swap(anteriores);  // no se ha podido guardar: manda la Flash
      Serial.println("[EMISORAS] Importación rechazada: no se ha podido guardar en la Flash");
      redirigir(request, String("/config?err=") + urlEncode("No se ha podido guardar en la memoria permanente: se ha conservado la lista anterior"));
      return;
    }

    // IMPORTANTE: las referencias a emisoras NO se reasignan, a diferencia del borrado.
    // indiceEmisoraNoticias y los de las alarmas se dejan exactamente como estaban, que
    // es lo que el usuario quiere: decide él a qué emisora apuntan. Lo único que se
    // recorta es la emisora que está sonando, porque si se quedara fuera de rango la radio
    // no podría ni encenderse ni mostrar su nombre; y no se reasigna, solo se acota.
    bool actualFueraDeRango = !indiceValido(emisoraActual);
    if (actualFueraDeRango) {
      Serial.printf("[EMISORAS] La emisora en uso (nº %d) ya no existe en la lista: se pasa a la nº 1\n", emisoraActual + 1);
      emisoraActual = 0;
    }
    guardarAjusteInt("last_station", emisoraActual);

    Serial.printf("[EMISORAS] Lista importada: %d emisoras, %d bytes (%d descartadas por el tope, %d lineas ignoradas)\n",
                  (int)listaEmisoras.size(), (int)bytesListaEmisoras(), descartadas, ignoradas);
    // Si la radio estaba sonando se reinicia para que el nombre de la cabecera siga
    // correspondiendo con lo que se oye. Nunca enciende una radio apagada.
    // solicitarSiEncendida(), no reproducirSiEncendida(): esta ruta corre en el hilo de
    // AsyncTCP y connecttohost() bloquearía ese hilo durante el handshake, dejando a
    // /status sin respuesta y la web con el aviso "Sin conexión con la radio". Al detectar
    // una URL nueva el stream se va a reconectar igualmente, así que pedirlo aquí solo
    // adelanta un ciclo de loop(), que es exactamente lo que hace prepararStreaming().
    solicitarSiEncendida(emisoraActual);

    // Se devuelven los avisos por la query porque el cuerpo del POST se pierde al redirigir
    redirigir(request, String("/config?ok=imp&n=") + String((int)listaEmisoras.size()) +
                  "&desc=" + String(descartadas) + "&ign=" + String(ignoradas));
  });

  server.begin();

  // NO arrancar streaming automáticamente: el sistema arranca en modo OFF
  // para evitar que suene tras un corte de alimentación.
  // El usuario debe pulsar "Radio off/on" para encender.
  Serial.println("Sistema listo en modo OFF. Pulse 'Radio off/on' para encender.");
  Serial.printf("Abra la radio en el navegador: http://%s.local  (o http://%s)\n", nombreHostMDNS, WiFi.localIP().toString().c_str());
}

void loop() {
  gestionarBotonWiFi();  // Pulsación >1s en GPIO14: borra la WiFi y reinicia en modo AP

  if (enModoAP) {
    // Portal cautivo: atiende el DNS y no opera la radio. Los pulsadores de mando
    // se quedan en pausa: sin red no hay emisión que encender ni cambiar, y el
    // portal se configura desde el navegador.
    dnsServer.processNextRequest();
    return;
  }

  // Pulsadores de mando (GPIO4 encendido, GPIO5 siguiente, GPIO6 anterior). Se
  // atienden en radio ya en marcha, antes de ejecutar lo pendiente de las rutas
  // del servidor: si el usuario pulsa el botón de emisoras nada más encender, la
  // conexión se hace en esa misma vuelta de loop() y no al segundo siguiente.
  gestionarBotonesMando();

  // Primero las partes lentas que hayan pedido las rutas del servidor web: cortar la
  // emisión anterior y conectar con la nueva. Solo aquí, porque ambas bloquean.
  ejecutarStreamingPendiente();

  audio.loop();
  static unsigned long ultimaRevision = 0;
  unsigned long ahoraMs = millis();
  if (ahoraMs - ultimaRevision >= 1000) {
    ultimaRevision = ahoraMs;
    gestionarNoticias();
    gestionarAlarmas();
    gestionarDormir();
    // La vigilancia va con el resto de tareas de cada segundo: primero se comprueba
    // la red (una caída impide que el reintento de audio sirva de algo) y luego el
    // audio, que reaprovecha la conexión recuperada en el mismo segundo.
    gestionarWiFi();
    gestionarAudio();
  }
}

// --- BOTÓN WIFI (GPIO14): pulsación >1s borra credenciales y entra en modo AP ---
// Para cambiar de red: mantener pulsado >1s → se borra la WiFi guardada y la radio
// se reinicia en modo AP de configuración (portal cautivo) para elegir la nueva red.
// Los primeros 2s tras el arranque se ignoran para no borrar la red si el botón
// se mantiene pulsado durante la alimentación.
void gestionarBotonWiFi() {
  bool pulsado = (digitalRead(PIN_BTN_WIFI) == LOW);

  if (pulsado) {
    if (!botonPulsado && millis() >= 2000) {
      botonPulsado = true;                 // Inicio de la pulsación
      presionBotonInicio = millis();
    } else if (botonPulsado && (millis() - presionBotonInicio) >= 1000) {
      // Pulsación larga (>1s): borrar la WiFi guardada y reiniciar en modo AP
      Serial.println("[BTN] Pulsación larga WiFi (>1s). Borrando credenciales guardadas...");
      borrarAjuste("wifi_ssid");
      borrarAjuste("wifi_pass");
      ssidWiFi = "";
      passwordWiFi = "";
      Serial.println("[BTN] Credenciales borradas. Reiniciando en modo AP de configuración.");
      delay(500);
      ESP.restart();
    }
  } else {
    botonPulsado = false;
    presionBotonInicio = 0;
  }
}


// --- BOTONES DE MANDO (GPIO4/5/6): encendido y cambio de emisora ---
//
// Los tres hacen lo mismo que sus equivalentes en la web, con la diferencia de que
// no dependen del navegador. Se atienden desde loop(), nunca desde una ruta del
// servidor, porque las acciones tocan el estado de la radio y porque así el
// antirrebote se mide con el tiempo real, no con el de una petición.

// Antirrebote. Devuelve true UNA sola vez por pulsación, y solo cuando el nivel lleva
// ANTIRREBOTE_MS estable: los rebotes del pulsador se descartan, de modo que una sola
// pulsación nunca hace avanzar tres emisoras.
//
// El estado tiene dos niveles (leído y confirmado) porque un pulsador no cambia de
// señal una sola vez al pulsarlo: al cerrarlo y abrirlo genera unos pocos milisegundos
// de ruido. Lo que importa no es el instante del cambio, sino que se mantenga.
//
// Solo se actúa al CONFIRMAR una pulsación hacia abajo (nivel LOW), nunca al soltar:
// soltar el botón no dispara ninguna acción.
bool tomarFlanco(Antirrebote& boton) {
  bool leido = (digitalRead(boton.pin) == LOW);
  unsigned long ahora = millis();

  if (leido != boton.nivelAnterior) {
    // El nivel ha cambiado sin filtrar. Todavía no se fía: anota cuándo y espera a
    // ver si se mantiene el tiempo suficiente.
    boton.nivelAnterior = leido;
    boton.hayCambio = true;
    boton.cambioEn = ahora;
    return false;
  }

  if (boton.hayCambio && (ahora - boton.cambioEn) >= ANTIRREBOTE_MS) {
    // El nivel lleva el antirrebote completo sin volver a cambiar: es una pulsación real
    boton.hayCambio = false;
    if (leido == boton.nivelFirme) return false;  // ya estaba en ese nivel: no hay nada nuevo
    boton.nivelFirme = leido;
    return leido;                                  // solo la pulsación (LOW) es una orden
  }
  return false;
}

// El botón de encendido hace lo mismo que el ON/OFF de la web: si la radio está
// apagada la enciende con la emisora seleccionada, y si está sonando la apaga.
// Se apoya en /encender y /apagar (es decir, en prepararStreaming() y
// detenerRadio()) para no tener dos caminos distintos de encendido y parada: si
// mañana cambia algo de esas rutas, el botón hereda el cambio sin tocar nada.
void alternarEncendidoPorBoton() {
  if (radioApagada) {
    Serial.println("[BTN] Pulsación en el botón de encendido (GPIO4).");
    // El encendido lo hace encenderRadio(), el mismo ayudante que usa la ruta
    // /encender de la web. No se llama a la ruta: en el firmware no hay servidor
    // al que llamar, y lo que interesa es compartir el criterio, no el transporte.
    encenderRadio("pulsación del botón de encendido");
  } else {
    Serial.println("[BTN] Pulsación en el botón de encendido (GPIO4): apagando.");
    detenerRadio("pulsación del botón de encendido");
  }
}

// Da el paso de una emisora a la siguiente o a la anterior, dando la vuelta por el
// principio o por el final de la lista. El barrido es circular y el resultado NO
// depende de cuántas emisoras haya: se calcula siempre con el tamaño de la lista
// del momento, así que con 8 emisoras o con 200 el comportamiento es el mismo y
// la última y la primera quedan enlazadas en los dos sentidos.
//
// Devuelve el índice nuevo, o -1 si no se ha podido cambiar (lista vacía).
// Se usa tanto por los pulsadores como por la ruta /cambiar, para que el barrido
// sea el mismo en los dos caminos y no dos implementaciones que acaben divergiendo.
int avanzarEmisoraCircular(int paso) {
  int total = (int)listaEmisoras.size();
  if (total <= 0) return -1;                       // no hay lista: no hay a dónde ir
  if (!indiceValido(emisoraActual)) {
    // El índice guardado puede haber quedado fuera de rango si la lista ha cambiado
    // (importación de un .m3u nuevo o borrado). Se normaliza antes de calcular: con
    // un índice inválido el módulo daría un número sin sentido, y además la web
    // mostraría un nombre que no corresponde a lo que suena.
    Serial.printf("[EMISORAS] La emisora en uso (nº %d) ya no existe: el barrido parte de la nº 1\n",
                  emisoraActual + 1);
    emisoraActual = 0;
  }
  if (total == 1) return 0;                        // una sola emisora: no hay cambio posible
  // El módulo con el tamaño del momento es lo que hace el barrido circular e
  // independiente del número de emisoras: con 8 o con 200 el cálculo es el mismo, y
  // la última enlaza con la primera en los dos sentidos. Se aplica dos veces por si
  // `paso` fuese mayor que el tamaño (con los botones nunca lo es, pero así el
  // aritmético queda a salvo para cualquier uso futuro) y para que un `paso` negativo
  // nunca produzca un índice negativo.
  return ((emisoraActual + paso) % total + total) % total;
}

// Cambio de emisora por pulsador. Con la radio apagada NO hace nada: es el mismo
// criterio que se aplica en la web, donde /cambiar es una vía explícita de
// encendido y el pulsador no lo es. Así el aparato no empieza a sonar solo porque
// alguien roce un botón al pasar por delante, y el invariante de encendido se
// mantiene también para el mando físico.
void moverEmisoraPorBoton(int paso) {
  if (radioApagada) {
    Serial.println("[BTN] Cambio de emisora ignorado: la radio está apagada. Enciéndela con el botón de encendido.");
    return;
  }
  int nuevo = avanzarEmisoraCircular(paso);
  if (nuevo < 0) {
    Serial.println("[BTN] No hay emisoras en la lista: no se puede cambiar.");
    return;
  }
  if (nuevo == emisoraActual) {
    Serial.println("[BTN] Solo hay una emisora: no se puede cambiar.");
    return;
  }
  emisoraActual = nuevo;
  guardarAjusteInt("last_station", emisoraActual);
  // La conexión la hace loop() en ejecutarStreamingPendiente(): aquí no se toca
  // la librería de audio porque conectar bloquea.
  prepararStreaming(emisoraActual, false);
  Serial.printf("[BTN] Emisora %d de %d: %s\n", emisoraActual + 1,
                (int)listaEmisoras.size(), listaEmisoras[emisoraActual].nombre.c_str());
}

// Atiende los tres pulsadores de mando una vez por vuelta de loop().
void gestionarBotonesMando() {
  if (tomarFlanco(btnEncender))  alternarEncendidoPorBoton();
  if (tomarFlanco(btnSiguiente)) moverEmisoraPorBoton(1);
  if (tomarFlanco(btnAnterior))  moverEmisoraPorBoton(-1);
}


// --- GESTIÓN DE LA LISTA DE EMISORAS ---
// Bytes que ocuparía la lista guardada (una línea "nombre|url" por emisora).
size_t bytesListaEmisoras() {
  size_t total = 0;
  for (size_t i = 0; i < listaEmisoras.size(); i++) {
    total += listaEmisoras[i].nombre.length() + listaEmisoras[i].url.length() + 2;
  }
  return total;
}

// Monta la partición FATFS donde vive la lista. Se formatea si hace falta: hasta ahora
// estaba sin usar, así que no se pierde nada. Solo se monta una vez por sesión.
bool montarAlmacenamientoEmisoras() {
  if (almacenamientoEmisorasListo) return true;
  if (!FFat.begin(true)) {
    Serial.println("[EMISORAS] AVISO: no se pudo montar la partición FATFS. La lista de "
                   "emisoras no se podrá guardar y se perderá al reiniciar.");
    return false;
  }
  almacenamientoEmisorasListo = true;
  return true;
}

// Escribe la lista actual en emisoras.txt, sustituuyendo el archivo entero. Son unos pocos
// KB en una sola escritura, sin dejar basura acumulada como hace NVS.
//
// La escritura es "atómica": primero se escribe entera en un archivo temporal y solo
// cuando se ha comprobado que está completo se renombra sobre el bueno. Si se perdiera
// la alimentación (un corte de luz, un reinicio) a mitad de la escritura, sobre el
// archivo de siempre quedaría una lista truncada y al reiniciar se perderían todas las
// emisoras del usuario; con este procedimiento sigue estando la anterior, que es lo que
// se quiere. FFat.rename() no sustituye un archivo que ya existe, de ahí el borrado
// previo: si ese renombrado fallara, se devuelve el temporal a su nombre bueno, de modo
// que la partición nunca se queda sin archivo de emisoras.
bool guardarEmisorasEnFlash() {
  if (!montarAlmacenamientoEmisoras()) return false;

  File temporal = FFat.open(RUTA_LISTA_TEMPORAL, FILE_WRITE);
  if (!temporal) {
    Serial.println("[EMISORAS] No se pudo abrir el archivo temporal para escritura");
    return false;
  }
  for (size_t i = 0; i < listaEmisoras.size(); i++) {
    temporal.print(listaEmisoras[i].nombre);
    temporal.print('|');
    temporal.print(listaEmisoras[i].url);
    temporal.print('\n');
  }
  temporal.close();

  // ¿Se ha escrito todo? El tamaño del archivo tiene que coincidir con lo que debería
  // ocupar la lista. Si no, se desconfía del temporal y se conserva la lista buena.
  File comprobacion = FFat.open(RUTA_LISTA_TEMPORAL, FILE_READ);
  if (!comprobacion) {
    Serial.println("[EMISORAS] No se ha podido leer el archivo recién escrito");
    FFat.remove(RUTA_LISTA_TEMPORAL);
    return false;
  }
  size_t bytesEscritos = comprobacion.size();
  comprobacion.close();
  if (bytesEscritos != bytesListaEmisoras()) {
    Serial.printf("[EMISORAS] Escritura incompleta (%d de %d bytes): no se guarda la lista\n",
                  (int)bytesEscritos, (int)bytesListaEmisoras());
    FFat.remove(RUTA_LISTA_TEMPORAL);
    return false;
  }

  FFat.remove(RUTA_LISTA_EMISORAS);   // el anterior se retira solo si hay alguno
  if (!FFat.rename(RUTA_LISTA_TEMPORAL, RUTA_LISTA_EMISORAS)) {
    Serial.println("[EMISORAS] No se ha podido renombrar el temporal: se recupera como emisoras.txt");
    FFat.rename(RUTA_LISTA_TEMPORAL, RUTA_LISTA_EMISORAS);
    return false;
  }

  Serial.printf("[EMISORAS] Lista guardada en la Flash: %d emisoras (%d bytes)\n",
                (int)listaEmisoras.size(), (int)bytesListaEmisoras());
  return true;
}

// Libera el namespace "radio_stations" que usaba la versión anterior de esta gestión.
// La lista ya no va en NVS, y si llegó a acumular basura puede ocupar los 20 KB de la
// partición nvs, que comparte con "radio_settings" (ahí están el volumen, las alarmas y
// las referencias a emisoras, que sí siguen importando).
void limpiarNamespaceEmisorasAntiguo() {
  Preferences antiguo;
  if (!antiguo.begin("radio_stations", true)) return;  // no existe: nada que liberar
  antiguo.end();
  antiguo.begin("radio_stations", false);
  antiguo.clear();
  antiguo.end();
  Serial.println("[EMISORAS] Espacio de la version anterior (\"radio_stations\" en "
                 "Preferences) liberado.");
}

// Primera ejecución: la lista de fábrica pasa al archivo y a partir de ahí es editable.
void sembrarEmisorasIniciales() {
  cargarEmisorasEstaticas();
  if (guardarEmisorasEnFlash()) {
    // Aviso: avisa en el siguiente arranque si el archivo llegara a desaparecer
    guardarAjusteBool("emis_lista_ok", true);
  } else {
    Serial.println("[EMISORAS] AVISO: la lista inicial no se ha podido guardar; "
                   "las emisoras se perderán al reiniciar.");
  }
}

// Recupera la lista del archivo. Si no existe todavía, se siembra con la de fábrica.
void cargarEmisorasPersistidas() {
  listaEmisoras.clear();
  limpiarNamespaceEmisorasAntiguo();
  if (!montarAlmacenamientoEmisoras()) {
    cargarEmisorasEstaticas();   // sin FATFS solo se puede trabajar en memoria
    return;
  }

  if (!FFat.exists(RUTA_LISTA_EMISORAS)) {
    // Si el Aviso estaba activo, el archivo se ha perdido: hay que avisar
    memoriaFlash.begin("radio_settings", true);
    bool habiaLista = memoriaFlash.getBool("emis_lista_ok", false);
    memoriaFlash.end();
    if (habiaLista) {
      Serial.println("[EMISORAS] AVISO: habia una lista de emisoras guardada y el "
                     "archivo emisoras.txt ya no existe. Se ha perdido.");
    }
    sembrarEmisorasIniciales();
    return;
  }

  File archivo = FFat.open(RUTA_LISTA_EMISORAS, FILE_READ);
  if (archivo) {
    int overflow = 0;
    int corruptas = 0;
    while (archivo.available()) {
      String linea = archivo.readStringUntil('\n');
      linea.trim();
      if (linea.length() == 0) continue;
      int sep = linea.indexOf('|');
      if (sep <= 0) { corruptas++; continue; }  // línea corrupta: se ignora
      // Tope defensivo: el archivo pudo escribirse con otro límite, o quedar truncado
      if ((int)listaEmisoras.size() >= LIMITE_EMISORAS) { overflow++; continue; }
      listaEmisoras.push_back({ linea.substring(0, sep), linea.substring(sep + 1) });
    }
    archivo.close();
    if (corruptas > 0)
      Serial.printf("[EMISORAS] %d lineas de emisoras.txt ignoradas por estar corruptas\n", corruptas);
    if (overflow > 0)
      Serial.printf("[EMISORAS] emisoras.txt tiene %d emisoras de mas: se ignoran (tope %d)\n", overflow, LIMITE_EMISORAS);
  } else {
    Serial.println("[EMISORAS] No se pudo abrir emisoras.txt para lectura");
  }

  if (listaEmisoras.empty()) {
    Serial.println("[EMISORAS] El archivo esta vacío o es ilegible: "
                   "se recupera la lista de fabrica.");
    // Igual que en el caso anterior, si el canario estaba activo la lista del usuario se
    // ha perdido de alguna manera: se avisa, para que no se entere por la diferencia.
    memoriaFlash.begin("radio_settings", true);
    bool habiaLista = memoriaFlash.getBool("emis_lista_ok", false);
    memoriaFlash.end();
    if (habiaLista) {
      Serial.println("[EMISORAS] AVISO: había una lista de emisoras guardada y el "
                     "archivo emisoras.txt se ha perdido o se ha vuelto ilegible.");
    }
    listaEmisoras.clear();
    sembrarEmisorasIniciales();
  } else {
    Serial.printf("[EMISORAS] %d emisoras recuperadas de emisoras.txt\n",
                  (int)listaEmisoras.size());
  }

  // Un temporal a medias solo puede quedar si la alimentación se perdió durante un
  // guardado. La lista buena está a salvo (ver guardarEmisorasEnFlash), así que el
  // temporal sobrante se borra para no comerse espacio de la partición.
  if (FFat.exists(RUTA_LISTA_TEMPORAL)) {
    FFat.remove(RUTA_LISTA_TEMPORAL);
    Serial.println("[EMISORAS] Se ha retirado un temporal de un guardado interrumpido.");
  }
}

// Valida una emisora nueva. Devuelve "" si es correcta, o el texto del error.
String validarEmisoraNueva(const String& nombre, const String& url) {
  if (nombre.length() == 0) return "El nombre de la emisora no puede estar vacio";
  if (url.length() == 0) return "La URL de la emisora no puede estar vacia";
  if (nombre.length() > MAX_NOMBRE_EMISORA)
    return "El nombre es demasiado largo (max. " + String(MAX_NOMBRE_EMISORA) + " caracteres)";
  if (url.length() > MAX_URL_EMISORA)
    return "La URL es demasiado larga (max. " + String(MAX_URL_EMISORA) + " caracteres)";

  // '|' es el separador nombre|url: no puede aparecer en ninguno de los dos campos
  if (nombre.indexOf('|') >= 0 || url.indexOf('|') >= 0)
    return "El caracter '|' no se permite en el nombre ni en la URL";
  if (nombre.indexOf('\n') >= 0 || nombre.indexOf('\r') >= 0 || url.indexOf('\n') >= 0 || url.indexOf('\r') >= 0)
    return "El nombre y la URL no pueden contener saltos de linea";

  if (!url.startsWith("http://") && !url.startsWith("https://"))
    return "La URL debe empezar por http:// o https://";

  for (size_t i = 0; i < listaEmisoras.size(); i++) {
    if (listaEmisoras[i].url.equalsIgnoreCase(url))
      return "Ya existe una emisora con esa URL";
  }
  if (listaEmisoras.size() >= LIMITE_EMISORAS)
    return "No se pueden anadir mas de " + String(LIMITE_EMISORAS) + " emisoras";
  if (!almacenamientoEmisorasListo)
    return "La memoria permanente no esta disponible: las emisoras se perderan al reiniciar";

  return "";
}

// --- SALVAR Y CARGAR LA LISTA DE EMISORAS EN FORMATO M3U ---
// El M3U es un formato de listas de reproducción de texto plano que casi todos los
// reproductores de audio y de radio entienden. Se escribe en su forma extendida:
//
//   #EXTM3U
//   #EXTINF:-1,Nombre de la emisora
//   https://url.de.la/emisora.mp3
//
// Al leer se aceptan las dos variantes: la extendida (con #EXTINF) y la simple (una URL
// por línea, sin nombre). Cuando no hay #EXTINF, el nombre se deduce de la propia URL.
// El tope de tamaño del texto recibido (TAM_MAX_IMPORT_M3U) está definido arriba, junto a
// los demás límites de la lista de emisoras, porque lo usan también las rutas del servidor.

// Limpia un texto recién importado antes de validarlo: sustituye los caracteres de
// control y el separador '|' por espacios (el '|' separa nombre y URL en emisoras.txt y
// un salto de línea acabaría la línea), recorta al máximo permitido sin partir un
// carácter UTF-8 de varios bytes y quita los espacios sobrantes de los extremos.
String limpiarTextoImportado(const String& original, size_t maximo) {
  String limpio;
  limpio.reserve(original.length());
  for (size_t i = 0; i < original.length(); i++) {
    unsigned char c = (unsigned char)original[i];
    limpio += ((c < 0x20 || c == 0x7F || c == '|') ? ' ' : (char)c);
  }
  limpio.trim();
  if (limpio.length() > maximo) {
    limpio = limpio.substring(0, maximo);
    // No dejar a medias un carácter UTF-8 de varios bytes (tildes, emojis, símbolos)
    while (limpio.length() > 0 && ((unsigned char)limpio[limpio.length() - 1] & 0xC0) == 0x80)
      limpio.remove(limpio.length() - 1);
    if (limpio.length() > 0 && (unsigned char)limpio[limpio.length() - 1] >= 0xC0)
      limpio.remove(limpio.length() - 1);
    limpio.trim();
  }
  return limpio;
}

// Deriva un nombre razonable de la URL cuando el .m3u no trae #EXTINF: se queda con el
// último tramo de la ruta, sin parámetros ni extensión.
String nombreEmisoraDesdeUrl(const String& url) {
  String ruta = url;
  int corte = ruta.indexOf('?');
  if (corte > 0) ruta = ruta.substring(0, corte);
  corte = ruta.indexOf('#');
  if (corte > 0) ruta = ruta.substring(0, corte);
  int ultimaBarra = ruta.lastIndexOf('/');
  String base = (ultimaBarra >= 0) ? ruta.substring(ultimaBarra + 1) : ruta;
  int punto = base.lastIndexOf('.');
  if (punto > 0) base = base.substring(0, punto);
  return base;
}

// ¿La línea se puede guardar tal cual como URL? No se admiten caracteres de control ni
// el separador '|': los primeros romperían la línea del fichero, y el segundo, al
// guardarse, dejaría una URL mutilada que no sonaría nunca. Es preferible descartar la
// línea y contarla que guardar una URL que el usuario creería válida.
bool urlImportable(const String& linea) {
  for (size_t i = 0; i < linea.length(); i++) {
    unsigned char c = (unsigned char)linea[i];
    if (c < 0x20 || c == 0x7F || c == '|') return false;
  }
  return true;
}

// Interpreta una lista .m3u y la deja en `destino`. Devuelve false si no encuentra
// ninguna URL utilizable, en cuyo caso `destino` queda vacía. `descartadas` cuenta las
// emisoras que superaban LIMITE_EMISORAS e `ignoradas` las líneas que no eran una URL
// válida o repetían una ya presente.
bool cargarEmisorasDesdeM3U(const String& texto, std::vector<Emisora>& destino, int& descartadas, int& ignoradas) {
  destino.clear();
  descartadas = 0;
  ignoradas = 0;
  String pendiente;  // nombre tomado de la última línea #EXTINF
  size_t inicio = 0;
  while (inicio <= texto.length()) {
    int fin = texto.indexOf('\n', inicio);
    if (fin < 0) fin = texto.length();
    String linea = texto.substring(inicio, fin);
    inicio = (size_t)fin + 1;
    linea.trim();

    if (linea.length() == 0) continue;
    if (linea.startsWith("#EXTINF:")) {
      // Todo lo que venga tras la primera coma es el nombre, comas incluidas
      int coma = linea.indexOf(',');
      pendiente = (coma >= 0) ? limpiarTextoImportado(linea.substring(coma + 1), MAX_NOMBRE_EMISORA) : String("");
      continue;
    }
    if (linea.startsWith("#")) continue;  // #EXTM3U y otros comentarios del formato

    String nombre = pendiente;
    pendiente = "";
    if (!linea.startsWith("http://") && !linea.startsWith("https://")) { ignoradas++; continue; }
    if ((int)destino.size() >= LIMITE_EMISORAS) { descartadas++; continue; }
    if (!urlImportable(linea)) { ignoradas++; continue; }

    String url = limpiarTextoImportado(linea, MAX_URL_EMISORA);
    if (!url.startsWith("http://") && !url.startsWith("https://")) { ignoradas++; continue; }

    bool repetida = false;
    for (size_t i = 0; i < destino.size(); i++) {
      if (destino[i].url.equalsIgnoreCase(url)) { repetida = true; break; }
    }
    if (repetida) { ignoradas++; continue; }

    if (nombre.length() == 0) nombre = limpiarTextoImportado(nombreEmisoraDesdeUrl(url), MAX_NOMBRE_EMISORA);
    // El nombre nunca puede quedar vacío: al releer emisoras.txt, una línea sin nombre
    // delante del '|' se consideraría corrupta y la emisora se perdería al reiniciar.
    if (nombre.length() == 0) nombre = "Emisora " + String((int)destino.size() + 1);
    destino.push_back({ nombre, url });
  }
  return !destino.empty();
}

// Genera la lista actual en M3U. El nombre va en la línea #EXTINF, que es donde lo
// esperaba quien importó la lista; así el fichero se puede recargar sin perder los nombres.
String exportarEmisorasM3U() {
  String m3u = "#EXTM3U\n";
  for (size_t i = 0; i < listaEmisoras.size(); i++) {
    m3u += "#EXTINF:-1," + listaEmisoras[i].nombre + "\n";
    m3u += listaEmisoras[i].url + "\n";
  }
  return m3u;
}

// Ajusta una referencia por indice tras borrar la posicion "borrado".
// El -1 de las alarmas ("la que este sonando") no se toca.
int ajustarIndiceBorrado(int ref, int borrado, int nuevoTamano) {
  if (ref < 0) return ref;                                       // -1 = sin fijar
  if (ref > borrado) return ref - 1;                             // se desplaza
  if (ref == borrado) return (borrado < nuevoTamano) ? borrado : nuevoTamano - 1;
  return ref;
}

// Tras borrar la posición "borrado", todas las referencias guardadas por índice se
// desplazan. Se reindexan aquí para que la emisora de noticias y las de las alarmas
// sigan apuntando a la misma emisora y no a la vecina.
void reindexarTrasBorrar(int borrado) {
  int n = (int)listaEmisoras.size();
  bool eraLaQueSonaba = (emisoraActual == borrado);
  bool estabaEnPeriodo = enPeriodoNoticias;
  int anteriorPrevio = emisoraAnterior;

  emisoraActual = ajustarIndiceBorrado(emisoraActual, borrado, n);
  indiceEmisoraNoticias = ajustarIndiceBorrado(indiceEmisoraNoticias, borrado, n);
  indiceEmisoraAlarmaSemana = ajustarIndiceBorrado(indiceEmisoraAlarmaSemana, borrado, n);
  indiceEmisoraAlarmaFinDeSemana = ajustarIndiceBorrado(indiceEmisoraAlarmaFinDeSemana, borrado, n);
  if (estabaEnPeriodo) {
    enPeriodoNoticias = false;
    emisoraAnterior = ajustarIndiceBorrado(anteriorPrevio, borrado, n);
  }

  // Persistir las referencias ya reindexadas
  guardarAjusteInt("last_station", emisoraActual);
  guardarAjusteInt("emis_noticias", indiceEmisoraNoticias);
  guardarAjusteInt("emis_alarma_lv", indiceEmisoraAlarmaSemana);
  guardarAjusteInt("emis_alarma_sd", indiceEmisoraAlarmaFinDeSemana);

  // Si la emisora borrada era la que sonaba, reiniciar el stream para que el nombre que
  // muestra la interfaz siga coincidiendo con lo que se oye. Se usa solicitarSiEncendida()
  // y no iniciarStreaming() a propósito: si esta ruta llamara a connecttohost() desde el
  // hilo de AsyncTCP, ese hilo quedaría bloqueado durante el handshake y mientras tanto
  // /status no respondería, así que la web pintaría "Sin conexión con la radio" siendo
  // verdad que la radio está perfectamente viva (el motivo por el que existe
  // solicitarSiEncendida(), ver la nota de las dos fases). Con prepararStreaming() la
  // conexión la hace loop() en el siguiente ciclo.
  if (eraLaQueSonaba) solicitarSiEncendida(emisoraActual);
}

// Lee un parámetro de la petición tanto del cuerpo de un POST como de la query.
// Ojo: hasParam/getParam tienen post=false por defecto, y eso solo busca en la query
// (?clave=valor). Los campos de un <form method="POST"> llegan en el cuerpo, así que sin
// el true devolverían false y el valor se leería vacío.
String paramRequest(AsyncWebServerRequest* request, const char* clave) {
  if (request->hasParam(clave, true, false))  return request->getParam(clave, true, false)->value();
  if (request->hasParam(clave, false, false)) return request->getParam(clave, false, false)->value();
  return String("");
}

// Escapa un texto para insertarlo dentro de una cadena JSON entre comillas.
// Necesario porque el nombre de la emisora lo escribe ahora el usuario desde /config.
String escaparJson(const String& texto) {
  String salida;
  salida.reserve(texto.length() + 8);
  for (size_t i = 0; i < texto.length(); i++) {
    char c = texto[i];
    switch (c) {
      case '"':  salida += "\\\""; break;
      case '\\': salida += "\\\\"; break;
      case '\n': salida += "\\n";  break;
      case '\r': salida += "\\r";  break;
      case '\t': salida += "\\t";  break;
      default:
        if ((unsigned char)c < 0x20) {
          char esc[7];
          snprintf(esc, sizeof(esc), "\\u%04x", (unsigned char)c);
          salida += esc;
        } else {
          salida += c;
        }
    }
  }
  return salida;
}

// Codifica un texto para poderlo mandar como parámetro de una URL (?err=...).
// Necesario porque los mensajes de error llevan espacios y tildes.
String urlEncode(const String& texto) {
  String salida;
  salida.reserve(texto.length() * 3);
  for (size_t i = 0; i < texto.length(); i++) {
    unsigned char c = texto[i];
    bool seguro = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
    if (seguro) {
      salida += (char)c;
    } else {
      char esc[4];
      snprintf(esc, sizeof(esc), "%%%02X", c);
      salida += esc;
    }
  }
  return salida;
}

// --- LISTA DE FÁBRICA (solo semilla) ---
// Se usa únicamente la primera vez, para rellenar la Flash. A partir de ahí la lista
// vive en la memoria permanente y se gestiona desde la página /config: estas ocho
// emisoras NO se vuelven a instalar nunca, ni aunque se borre el archivo de la lista,
// ni aunque se cargue un .m3u. Para cambiar el punto de partida de una instalación
// nueva, edita esta función; para cambiar las emisoras de una radio ya en uso, la
// página /config, que es la vía normal y la que no toca el código.
void cargarEmisorasEstaticas() {
  listaEmisoras.clear();
  listaEmisoras.push_back({ "RNE - R1", "https://rtvelivestream.rtve.es/rtvesec/rne/rne_r1_main.m3u8" });
  listaEmisoras.push_back({ "RNE - R5", "https://dispatcher.rndfnk.com/crtve/rne5/mad/mp3/high" });
  listaEmisoras.push_back({ "BBC World Service", "http://stream.live.vc.bbcmedia.co.uk/bbc_world_service" });
  listaEmisoras.push_back({ "NPR 24 Hour Program Stream", "http://npr-ice.streamguys1.com/live.mp3" });
  listaEmisoras.push_back({ "RFI Monde", "http://live02.rfi.fr/rfimonde-96k.mp3" });
  listaEmisoras.push_back({ "France Info", "http://icecast.radiofrance.fr/franceinfo-midfi.mp3" });
  listaEmisoras.push_back({ "Public Domain Jazz", "http://relay.publicdomainradio.org:80/jazz_swing.aac" });
  listaEmisoras.push_back({ "Smooth Jazz Worldwide Radio", "http://streaming501.radionomy.com:80/smooth-jazz-worldwide-radio" });
}


// --- ARRANQUE Y PARADA DE LA REPRODUCCIÓN ---
// Toda parada de la radio pasa por detenerRadio() y todo arranque por iniciarStreaming().
// Centralizarlos es lo que garantiza el invariante de encendido: el estado no se queda
// a medias si una ruta cambia solo una parte de las cosas.
//
// iniciarStreaming() hace las dos fases seguidas, y por eso SOLO se puede llamar desde
// loop(): conecta de verdad, y conectar bloquea (ver la nota de las dos fases, arriba).
// Las rutas del servidor web, en cambio, llaman a prepararStreaming(), que hace solo la
// parte rápida y deja la conexión para el siguiente ciclo de loop().
void iniciarStreaming(int index, bool esReintento) {
  if (!prepararStreaming(index, esReintento)) return;
  ejecutarStreamingPendiente();
}

// Arranca la reproducción SOLO si la radio está encendida. Es la vía obligatoria para
// todo automatismo (noticias, reindexado al borrar) que el usuario no ha pedido
// explícitamente: así ninguno puede resucitar una radio que el usuario ha apagado.
bool reproducirSiEncendida(int index) {
  if (radioApagada) return false;
  iniciarStreaming(index);
  return !radioApagada;  // iniciarStreaming() no hace nada si el índice no es válido
}

// Igual que reproducirSiEncendida(), pero para las rutas del servidor web: respeta el
// invariante de encendido igual, y deja la conexión para loop(). Mismo criterio que
// usar reproducirSiEncendida() y no iniciarStreaming() a propósito (ver /noticias).
bool solicitarSiEncendida(int index) {
  if (radioApagada) return false;
  return prepararStreaming(index, false);
}

// Deja la radio en reposo: corta el audio y mutea el DAC. El amplificador queda como está
// (no tiene línea de control). Además limpia el temporizador de sueño y el periodo de
// noticias, para que al volver a encender la radio no arranque a media hora de noticias ni
// con un temporizador ya caducado.
void detenerRadio(const char* motivo) {
  // El estado se pone a cero YA, para que /status refleje la parada de inmediato. El
  // corte real del audio (audio.stopSong()) espera a que pase loop(): puede bloquear
  // hasta un segundo esperando al hilo de decodificación, y llamarlo desde el hilo del
  // servidor web dejaría a /status sin respuesta mientras tanto.
  prepararParada();
  limpiarInfoEmisora();          // Sin emisión en marcha no hay metadatos que mostrar
  controlarDAC(false);  // Mutar el DAC. El amplificador sigue habilitado: no tiene control.
  fijarTemporizadorDormir(0, 0);      // El temporizador de sueño caduca con la reproducción
  if (enPeriodoNoticias) {
    // Se estaba en el periodo de noticias: se recupera la emisora anterior para que al
    // reencender no se reanude el stream de noticias a mitad de hora. Si el periodo
    // estaba en modo "sin cambiar" no había ninguna conmutación, así que no hay nada
    // que recuperar ni que reiniciar: se respeta la emisora que esté sonando.
    bool sinCambiar = noticiasSinCambiar;
    enPeriodoNoticias = false;
    noticiasSinCambiar = false;
    if (!sinCambiar && indiceValido(emisoraAnterior)) emisoraActual = emisoraAnterior;
  }
  radioApagada = true;
  // Apagada no hay emisión que vigilar: se limpia el estado del reintento para que al
  // volver a encender arranque con la espera corta, sin arrastrar un aviso de la sesión anterior.
  esperaReintentoAudio = ESPERA_1_REINTENTO_MS;
  ultimoIntentoAudio = 0;
  avisoSinAudio = false;
  Serial.printf("[RADIO] Apagada (%s). Emisora seleccionada: %s\n",
                motivo,
                indiceValido(emisoraActual) ? listaEmisoras[emisoraActual].nombre.c_str() : "(ninguna)");
}

// Enciende la radio con la emisora que haya seleccionada. Devuelve false si no se ha
// podido encender (la emisora seleccionada ya no existe en la lista).
//
// Es la contraparte de detenerRadio() y la comparten las dos vías de encendido
// manuales: la ruta /encender (pulsador ON/OFF de la web) y el pulsador GPIO4. Tener
// el encendido en un único sitio es lo que mantiene el invariante: si se añadiera una
// comprobación o un aviso nuevo, los dos caminos lo heredan y no pueden divergir.
bool encenderRadio(const char* motivo) {
  if (!radioApagada) {
    Serial.printf("[RADIO] Encendido solicitado (%s), pero la radio ya está sonando.\n", motivo);
    return true;
  }
  if (!indiceValido(emisoraActual)) {
    Serial.printf("[RADIO] No se puede encender (%s): la emisora %d ya no existe\n", motivo, emisoraActual);
    return false;
  }
  // Si el temporizador de sueño caducó mientras la radio estaba apagada, se anula
  // para no detener la reproducción justo después de encenderla.
  time_t ahora = time(nullptr);
  int    minutos;
  time_t hasta;
  leerTemporizadorDormir(minutos, hasta);
  if (minutos > 0 && (!horaNtpSincronizada || ahora >= hasta)) {
    fijarTemporizadorDormir(0, 0);
  }
  prepararStreaming(emisoraActual, false);  // pone radioApagada = false; conecta loop()
  Serial.printf("[RADIO] Encendida (%s). Emisora: %s\n",
                motivo, listaEmisoras[emisoraActual].nombre.c_str());
  return true;
}

// --- GESTIÓN DE NOTICIAS AUTOMÁTICAS ---
// Con la casilla activada, en el minuto 00 de cada hora se reproduce la emisora de
// noticias configurada (indiceEmisoraNoticias) hasta el minuto 06, momento en el que
// se vuelve a la emisora que sonaba anteriormente. El ciclo se repite cada hora.
// Solo se aplica con la radio ENCENDIDA: nunca la enciende ni la apaga.
//
// La emisora de noticias admite el mismo valor especial que las alarmas del
// despertador: -1 = "la que esté sonando". En ese caso el periodo NO cambia de
// emisora ni al entrar ni al salir, y se sigue escuchando lo mismo sin cortar el
// audio cada hora. Por eso no se llama a iniciarStreaming(): reiniciar el stream
// para reproducir la misma emisora que ya suena solo produce un corte.
void gestionarNoticias() {
  if (!modoNoticias) return;
  // Invariante de encendido: el periodo de noticias NUNCA enciende la radio. Con la
  // radio apagada no hay nada que hacer, y detenerRadio() ya ha limpiado el estado del
  // periodo, así que esta guarda solo es una red de seguridad adicional.
  if (radioApagada) return;

  // Para decidir el periodo hace falta el minuto de la HORA LOCAL, y eso solo lo sabe
  // getLocalTime(). Pero lo que decide si este código llega a ejecutarse es otra cosa: que
  // la hora sea de verdad. getLocalTime() pasa en cuanto el reloj no está a cero, así que
  // tras un arranque en frío entraría con una hora desfasada y cortaría la escucha del
  // usuario en un minuto que no es el de verdad. La bandera horaNtpSincronizada sí lo dice
  // (§5.2 del README).
  //
  // Esperar no pierde nada aquí: el periodo son 6 minutos de ancho y esta función se llama
  // cada segundo, así que en cuanto hay hora se vuelve a mirar la condición de entrada y el
  // periodo entra por su cuenta si toca. Lo que no hay que hacer es cerrar el periodo mientras
  // no se sabe la hora, porque entonces sí se perdería.
  if (!horaNtpSincronizada) return;
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 100)) return;  // Red de seguridad: sin timeinfo válido, minutos sería basura
  int minutos = timeinfo.tm_min;

  // La referencia tiene que ser válida o valer -1 ("la que esté sonando"). Cualquier
  // otro valor significa que la emisora ya no está en la lista (el usuario la ha
  // borrado): seguir activa cortaría la escucha del usuario cada hora con una emisión
  // inexistente, así que el modo se desactiva solo y se avisa por el terminal serie.
  if (indiceEmisoraNoticias < -1 || (indiceEmisoraNoticias != -1 && !indiceValido(indiceEmisoraNoticias))) {
    modoNoticias = false;
    guardarAjusteBool("news_auto", false);
    Serial.printf("[NOTICIAS] La emisora de noticias (índice %d) ya no existe: se desactiva el modo\n", indiceEmisoraNoticias);
    return;
  }

  if (!enPeriodoNoticias) {
    // Fuera del periodo: entramos cuando el minuto de la hora actual sea el 00 (0 a 5)
    if (minutos < 6) {
      enPeriodoNoticias = true;
      noticiasSinCambiar = (indiceEmisoraNoticias == -1);
      emisoraAnterior = emisoraActual;
      if (noticiasSinCambiar) {
        // Modo "sin cambiar": se sigue con la emisora actual y no se toca el audio
        Serial.printf("[NOTICIAS] Minuto %02d -> Noticias = la que está sonando: no se cambia de emisora\n", minutos);
        return;
      }
      int destino = indiceEmisoraNoticias;
      if (reproducirSiEncendida(destino)) {
        Serial.printf("[NOTICIAS] Minuto %02d -> Cambiando a emisora %d: %s\n", minutos, destino, listaEmisoras[destino].nombre.c_str());
      }
    }
  } else {
    // Dentro del periodo: salimos cuando llegue el minuto 06 y volvemos a la emisora anterior
    if (minutos >= 6) {
      enPeriodoNoticias = false;
      bool sinCambiar = noticiasSinCambiar;
      noticiasSinCambiar = false;
      if (sinCambiar) {
        // Se entró sin cambiar de emisora: no hay a dónde volver y el audio no se toca
        Serial.printf("[NOTICIAS] Minuto %02d -> Fin del periodo (sin cambio de emisora)\n", minutos);
        return;
      }
      int vuelta = indiceValido(emisoraAnterior) ? emisoraAnterior : 0;
      emisoraActual = vuelta;
      if (reproducirSiEncendida(vuelta)) {
        Serial.printf("[NOTICIAS] Minuto %02d -> Volviendo a emisora %d: %s\n", minutos, vuelta, listaEmisoras[vuelta].nombre.c_str());
      }
    }
  }
}

// --- GESTIÓN DE ALARMAS DESPERTADOR ---
// Cuando llega la hora configurada, si la radio está apagada la vuelve a encender
// reproduciendo la emisora de alarma configurada (L-V o S-D según el día; si no está
// fijada, se usa la que esté sonando). El circuito permanece encendido (hora NTP exacta).
void gestionarAlarmas() {
  if (!alarmaSemana && !alarmaFinDeSemana) return;

  // Aquí, a diferencia de las noticias, NO basta con esperar y volver a mirar. El instante
  // que decide puede pasar mientras se espera, y entonces la alarma se perdería en silencio,
  // que es el peor final para un despertador. Por eso se apunta cuándo empezó la espera.
  //
  // La espera se mide con millis() y no con time() porque mientras no hay hora de verdad el
  // reloj no vale para nada: ni para comparar ni para armar. Guardar aquí el valor de
  // time() sería volver a meter la base desfasada que este punto viene a quitar (§5.2).
  if (!horaNtpSincronizada) {
    if (!esperandoHoraAlarma) {
      esperandoHoraAlarma = true;
      esperaAlarmaDesdeMs = millis();
    }
    if (!avisoAlarmaSinHora) {
      avisoAlarmaSinHora = true;
      Serial.println("[ALARMA] Sin hora NTP todavía: la alarma no se evalúa hasta que la haya."
                    " Si su hora pasa mientras tanto, sonara en cuanto se sincronice.");
    }
    return;
  }

  time_t ahora = time(nullptr);

  if (esperandoHoraAlarma) {
    // Ya hay hora de verdad. La alarma queda armada en el instante en que EMPEZÓ la espera,
    // no en este momento. Con eso la regla de más abajo sigue siendo la de siempre y no
    // hay que cambiarle nada: si la hora llegó tarde porque la hora de la alarma ya había
    // pasado, se dispara igualmente en vez de darse por perdida; y si el arranque fue
    // posterior a la hora de la alarma, el instante de armado queda después de esa hora y no
    // dispara, que es justo lo que se quería desde el principio.
    unsigned long esperaMs = millis() - esperaAlarmaDesdeMs;  // Sin signo, ya lleva la vuelta de millis()
    esperandoHoraAlarma = false;
    alarmaArmadaDesde = ahora - (time_t)(esperaMs / 1000);
    if (avisoAlarmaSinHora) {
      avisoAlarmaSinHora = false;
      Serial.printf("[ALARMA] Hora NTP recibida tras %.0f s de espera: la alarma se evalúa"
                    " como si se hubiera armado hace %.0f s.\n",
                    esperaMs / 1000.0, esperaMs / 1000.0);
    }
  }

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 100)) return;  // Red de seguridad: sin timeinfo válido, el objetivo sería basura

  bool entreSemana = (timeinfo.tm_wday >= 1 && timeinfo.tm_wday <= 5);
  bool aplica = (alarmaSemana && entreSemana) || (alarmaFinDeSemana && !entreSemana);

  if (!aplica) {
    // Hoy no hay alarma programada
    alarmaDisparadaHoy = false;
    return;
  }

  int horaObjetivo = entreSemana ? horaSemana : horaFinDeSemana;
  int minObjetivo = entreSemana ? minSemana : minFinDeSemana;
  struct tm t = timeinfo;
  t.tm_hour = horaObjetivo;
  t.tm_min = minObjetivo;
  t.tm_sec = 0;
  t.tm_isdst = -1;
  time_t alarmaHoy = mktime(&t);
  // `ahora` ya se ha leído arriba, con la hora ya verificada.

  // Primera comprobación tras el arranque: fija el instante en que quedó armada
  if (alarmaArmadaDesde == 0) alarmaArmadaDesde = ahora;

  if (ahora < alarmaHoy) {
    // Aún no es la hora: se espera sin tocar el estado de la radio
    alarmaDisparadaHoy = false;
    return;
  }

  // Hora de la alarma alcanzada: solo dispara si se armó antes de esa hora de hoy
  if (!alarmaDisparadaHoy && alarmaArmadaDesde <= alarmaHoy) {
    alarmaDisparadaHoy = true;

    // Si llega tarde, se dice cuánto. Un despertador que suena dos horas tarde es un fallo
    // aunque suene, y su forma de que no pase inadvertido es esta línea. Cuando la espera
    // por la hora ha sido la causa, la pantalla es la del aviso de arriba.
    if (ahora > alarmaHoy) {
      Serial.printf("[ALARMA] Se dispara con %.0f min de retraso (la alarma no llego a tiempo).\n",
                    difftime(ahora, alarmaHoy) / 60.0);
    }

    // Emisora de alarma: la configurada para el día (o la que esté sonando si no hay)
    int emisoraAlarma = entreSemana ? indiceEmisoraAlarmaSemana : indiceEmisoraAlarmaFinDeSemana;
    if (!indiceValido(emisoraAlarma)) {
      // -1 = "la que esté sonando"; si además esa tampoco existe, se empieza de nuevo
      // desde la primera de la lista.
      emisoraAlarma = indiceValido(emisoraActual) ? emisoraActual : 0;
    }
    if (!indiceValido(emisoraAlarma)) {
      Serial.println("[ALARMA] No hay ninguna emisora a la que lanzar la alarma.");
      alarmaDisparadaHoy = true;
      return;
    }

    if (radioApagada) {
      // La alarma es una de las pocas vías que SÍ puede encender la radio: es un
      // despertador, para eso está.
      emisoraActual = emisoraAlarma;
      iniciarStreaming(emisoraAlarma);
      Serial.printf("[ALARMA] ¡Despertador! Reproduciendo: %s\n", listaEmisoras[emisoraAlarma].nombre.c_str());
    } else {
      Serial.println("[ALARMA] Hora de la alarma (la radio ya está sonando)");
    }
  }
}

// --- TEMPORIZADOR DE SUEÑO (Dormir) ---
// Devuelve los minutos que quedan hasta detener la reproducción. Recibe la instantánea ya
// leída en lugar de leerla por su cuenta: /status pinta "dormir" y "dormirSet" en la misma
// respuesta, y si cada uno leyera por su cuenta podrían salir de estados distintos.
int minutosRestantesDormir(int minutos, time_t hasta) {
  if (minutos <= 0) return 0;
  time_t ahora = time(nullptr);
  if (!horaNtpSincronizada) return minutos;  // Hora aún sin sincronizar: muestra el valor configurado
  long segundos = (long)(hasta - ahora);
  if (segundos <= 0) return 0;
  return (int)((segundos + 59) / 60);  // Redondea hacia arriba para mostrar el minuto en curso
}

// Detiene la reproducción pasados los minutos seleccionados.
void gestionarDormir() {
  int    minutos;
  time_t hasta;
  leerTemporizadorDormir(minutos, hasta);
  if (minutos <= 0) return;
  time_t ahora = time(nullptr);
  if (!horaNtpSincronizada) return;  // Sin hora NTP no hay un instante de corte válido
  if (ahora < hasta) return;
  Serial.println("[DORMIR] Tiempo cumplido.");
  detenerRadio("temporizador de sueño cumplido");
}


// --- VIGILANCIA DE LA CONEXIÓN WIFI ---
// El propio ESP32 ya reintenta conectarse a la red, pero hay caídas que se le
// quedan: el router cambia de canal o de IP, el punto de acceso se apaga un rato o se
// pierde el enlace más de lo que la pila espera. Sin vigilancia, la radio se quedaría
// sin interfaz web y sin poder recuperar la emisión hasta que se reiniciara a mano.
// Cada 30 s, mientras no haya conexión, se fuerza un intento; WiFi.reconnect() no
// bloquea, así que el audio y el servidor web no se paran. Al recuperar la red se
// vuelve a anunciar el nombre mDNS, porque con la IP cambiada el nombre podría dejar
// de resolverse en http://Radio_ESP32.local.
//
// La pregunta que decide no es "¿el estado es WL_CONNECTED?", sino "¿TENEMOS IP?".
// WiFi.status() no sirve para eso: el core marca WL_IDLE_STATUS tanto cuando la estación
// se acaba de asociar al router como cuando ha perdido la dirección por DHCP (STA.cpp lo
// pone en WIFI_EVENT_STA_CONNECTED y en WIFI_EVENT_STA_LOST_IP). En los dos casos la
// interfaz está levantada, pero sin dirección propia el servidor web no responde en
// NINGUNA IP: para eso está WiFi.STA.hasIP(), y para eso había que preguntar por la IP.
void gestionarWiFi() {
  if (WiFi.STA.hasIP()) {
    if (wifiCaido) {
      wifiCaido = false;
      MDNS.end();                       // republicar: la IP ha podido cambiar
      if (MDNS.begin(nombreHostMDNS)) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("[WIFI] Conexión recuperada. IP: %s RSSI: %d dBm (http://%s.local)\n",
                      WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(), nombreHostMDNS);
      } else {
        Serial.printf("[WIFI] Conexión recuperada. IP: %s (mDNS no disponible, use la IP)\n",
                      WiFi.localIP().toString().c_str());
      }
    }
    return;
  }

  unsigned long ahora = millis();
  if (ahora - ultimaComprobacionWifi < ESPERA_RECONEXION_WIFI_MS) return;
  ultimaComprobacionWifi = ahora;
  if (!wifiCaido) {
    wifiCaido = true;
    // Los dos fallos se parecen desde fuera (la web no responde) pero se arreglan de forma
    // distinta, y confundirlos es lo que hace que una caída por DHCP se diagnostique como
    // un problema del router cuando la culpa es del cliente, que ya estaba asociado.
    Serial.printf("[WIFI] Red no utilizable: %s (status=%d, IP=%s). Se intenta recuperar...\n",
                  WiFi.STA.connected() ? "asociada a la red pero SIN dirección IP"
                                       : "sin conexión con la red",
                  (int)WiFi.status(), WiFi.localIP().toString().c_str());
  }
  // WiFi.reconnect() solo lanza esp_wifi_connect(): dice si la ORDEN se aceptó, no si la
  // conexión se consiguió. Antes el valor se tiraba, así que un rechazo pasaba sin dejar
  // rastro y se repetía cada 30 s. Uno de esos rechazos es ESP_ERR_WIFI_CONN, que llega
  // justo cuando el core ya está reconectando por su cuenta (STAClass::reconnect comprueba
  // el bit de asociación, no el estado, y llama a esp_wifi_disconnect() si lo ve puesto).
  if (!WiFi.reconnect()) {
    Serial.println("[WIFI] WiFi.reconnect() no aceptó la orden (el núcleo puede estar reconectando ya).");
  }
}

// --- VIGILANCIA DE LA REPRODUCCIÓN ---
// audio.isRunning() es el indicador fiable de que la librería sigue sonando: pasa a
// falso si la emisora no responde, si se pierde la red o si el servidor cierra la
// conexión, y no lo pone mientras ella misma reintenta. Cuando la radio debería estar
// sonando y la librería dice que no, se vuelve a pedir la misma emisión con esperas
// crecientes (15 s, 30 s, 60 s y luego cada 5 minutos): rápido para un corte corto,
// y lento pero persistente para que la radio se recupere sola cuando la emisora esté
// caída unas horas, sin Marty. El aviso sale en la web para que el usuario sepa que
// no es un fallo del amplificador.
void gestionarAudio() {
  if (radioApagada) {
    // Apagada: no hay nada que vigilar ni que reintentar (detenerRadio ya lo ha limpiado)
    return;
  }
  if (audio.isRunning()) {
    if (avisoSinAudio) {
      avisoSinAudio = false;
      Serial.println("[STREAM] Recuperado: la radio vuelve a sonar");
    }
    esperaReintentoAudio = ESPERA_1_REINTENTO_MS;
    return;
  }
  if (!indiceValido(emisoraActual)) {
    // Sin emisora a la que reintentar (no debería pasar: el índice se revalida siempre)
    return;
  }

  unsigned long ahora = millis();
  if (ahora - ultimoIntentoAudio < esperaReintentoAudio) return;

  // Espera creciente: cada intento postpone el siguiente, hasta el tope de 5 minutos
  if (esperaReintentoAudio < ESPERA_2_REINTENTO_MS)      esperaReintentoAudio = ESPERA_2_REINTENTO_MS;
  else if (esperaReintentoAudio < ESPERA_3_REINTENTO_MS) esperaReintentoAudio = ESPERA_3_REINTENTO_MS;
  else if (esperaReintentoAudio < ESPERA_MAX_REINTENTO_MS) esperaReintentoAudio = ESPERA_MAX_REINTENTO_MS;

  if (!avisoSinAudio) {
    avisoSinAudio = true;
    Serial.printf("[STREAM] La radio no está sonando. Reintentando: \"%s\"\n", listaEmisoras[emisoraActual].nombre.c_str());
  }
  iniciarStreaming(emisoraActual, true);  // no cambia el estado de encendido: ya estaba encendida
}


// --- INTERFAZ WEB ADAPTABLE A LA PANTALLA (RESPONSIVA): ---
const char* getHTML() {
  return R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Radio Web ESP32-S3</title>
    <style>
        body { font-family: system-ui, -apple-system, sans-serif; background: #121214; color: #fff; text-align: center; padding: 12px; margin: 0; }
        .wrapper { max-width: 360px; margin: 24px auto; background: #202024; padding: 24px; border-radius: 12px; border: 1px solid #29292e; box-shadow: 0 8px 24px rgba(0,0,0,0.3); }
        h1 { color: #04d361; font-size: 1.45rem; margin-top: 0; }
        .info-box { --tam-emisora: 1.15rem; background: #29292e; padding: 12px; border-radius: 6px; margin: 14px 0; border: 1px solid #323238; }
        .title { font-weight: bold; color: #ffffff; font-size: var(--tam-emisora); min-height: 30px; margin-top: 4px; }
        /* Metadatos que envía la emisora, debajo del nombre: letra un 40% más pequeña que
           el nombre (0,75 x). La caja recorta lo que no cabe y la cinta se desplaza en
           horizontal para poder leerlo entero. */
        .meta-marco { margin-top: 6px; overflow: hidden; white-space: nowrap; text-align: left; font-size: calc(var(--tam-emisora) * 0.75); line-height: 1.5; min-height: 1.5em; }
        .meta-pista { display: inline-flex; width: max-content; vertical-align: top; }
        .meta-texto { color: #b6b6c2; padding-right: 3em; }
        .meta-marco.desborda .meta-pista { animation: metaCinta 24s linear infinite; }
        /* La copia que repite el texto solo se necesita para que la cinta dé la vuelta */
        .meta-marco:not(.desborda) .meta-texto + .meta-texto { display: none; }
        .meta-marco.sin-datos .meta-texto { color: #75757f; font-style: italic; }
        @keyframes metaCinta { from { transform: translateX(0); } to { transform: translateX(-50%); } }
        /* Si el sistema pide menos movimiento, se muestra el texto entero en varias líneas */
        @media (prefers-reduced-motion: reduce) {
            .meta-marco { white-space: normal; overflow: visible; }
            .meta-marco.desborda .meta-pista { animation: none; }
            .meta-pista { display: block; width: auto; }
            .meta-texto { display: block; padding-right: 0; }
            .meta-texto + .meta-texto { display: none; }
        }
        .lista-box { background: #29292e; padding: 6px; border-radius: 6px; margin: 14px 0; border: 1px solid #323238; max-height: 240px; overflow-y: auto; }
        .entrada { padding: 8px 10px; font-size: 0.9rem; text-align: left; border-bottom: 1px solid #323238; color: #e1e1e6; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; cursor: pointer; }
        .entrada:hover { background: #3a3a44; }
        .entrada:last-child { border-bottom: none; }
        .entrada.sel-activa { background: #ffd700; color: #0000ff; font-weight: bold; }
        .btn-row { display: flex; gap: 8px; margin-top: 8px; }
        .btn { background: #4d4d57; border: none; color: #fff; padding: 10px 0; font-weight: bold; border-radius: 6px; cursor: pointer; font-size: 0.95rem; transition: background 0.2s; flex: 1; white-space: nowrap; }
        .btn:hover { background: #5c5c69; }
        .btn:active { background: #04d361; color: #121214; }
        .btn-rojo { background: #d64848; color: #fff; }
        .btn-rojo:hover { background: #e06060; }
        .btn-verde { background: #04d361; color: #121214; }
        .btn-verde:hover { background: #05e66a; }
        .slider-container { margin-top: 24px; }
        .checkbox-container { margin-top: 18px; padding-top: 14px; border-top: 1px solid #29292e; text-align: center; }
        .checkbox-container label { color: #ffffff; font-size: 1rem; cursor: pointer; }
        input[type=range] { width: 90%; accent-color: #04d361; margin-top: 8px; cursor: pointer; }
        input[type=checkbox] { accent-color: #04d361; transform: scale(1.3); margin-right: 10px; vertical-align: middle; cursor: pointer; }
        .alarmas-container { display: flex; gap: 8px; align-items: center; justify-content: center; flex-wrap: wrap; margin-top: 18px; padding-top: 14px; border-top: 1px solid #29292e; }
        .alarma-item { display: flex; align-items: center; gap: 6px; background: #29292e; padding: 6px 8px; border-radius: 6px; border: 1px solid #323238; }
        .alarma-item label { color: #ffffff; font-size: 0.9rem; cursor: pointer; }
        input[type=time] { background: #121214; color: #ffffff; border: 1px solid #323238; border-radius: 4px; padding: 3px 5px; font-size: 0.85rem; color-scheme: dark; cursor: pointer; }
        label { color: #a8a8b3; font-size: 0.9rem; }
        /* Aviso de incidencia: lo rellena /status con el campo "error" cuando la radio
           está encendida pero no suena. Se oculta solo cuando el problema desaparece. */
        .aviso-error { display: none; background: #4a2020; color: #ffb4b4; border: 1px solid #7a3030; border-radius: 6px; padding: 9px 11px; font-size: 0.83rem; margin: 0 0 12px; }
        /* Aviso de reloj sin hora: lo rellena /status con el campo "horaOk". Las alarmas y las
           noticias dependen de la hora NTP, así que sin ella no hacen nada, y hasta ahora eso
           solo se enteraba quien mirase el terminal serie. Tono ambar y no rojo, a propósito:
           no es un fallo del audio ni del amplificador, es que todavia no se sabe que hora
           es. Se oculta solo en cuanto la hora llega. */
        .aviso-hora { display: none; background: #4a3a10; color: #ffd98a; border: 1px solid #7a6020; border-radius: 6px; padding: 9px 11px; font-size: 0.83rem; margin: 0 0 12px; }
    </style>
</head>
<body>
    <div class="wrapper">
        <h1>ESP32-S3 Radio</h1>
        <div class="info-box">
            <label>EMISORA ACTUAL</label>
            <div id="estacion" class="title">Sincronizando...</div>
            <div class="meta-marco sin-datos" id="meta">
                <div class="meta-pista">
                    <span class="meta-texto" id="metaTexto">Sin metadatos de la emisora</span>
                    <span class="meta-texto" id="metaCopia" aria-hidden="true"></span>
                </div>
            </div>
        </div>
        <div class="aviso-error" id="avisoError"></div>
        <div class="aviso-hora" id="avisoHora"></div>
        <div class="lista-box" id="lista"></div>
        <div class="slider-container">
            <label for="vol">Volumen del DAC</label><br>
            <input type="range" id="vol" min="0" max="21" onchange="setVol(this.value)">
        </div>
        <div class="checkbox-container">
            <label><input type="checkbox" id="noticias" onchange="setNoticias(this.checked)"> Noticias</label>
        </div>
        <div class="alarmas-container">
            <div class="alarma-item">
                <label><input type="checkbox" id="alLv" onchange="enviarAlarmas()"> L-V</label>
                <input type="time" id="hlv" value="06:00" onchange="enviarAlarmas()">
            </div>
            <div class="alarma-item">
                <label><input type="checkbox" id="alSd" onchange="enviarAlarmas()"> S-D</label>
                <input type="time" id="hsd" value="08:00" onchange="enviarAlarmas()">
            </div>
        </div>
        <div class="btn-row">
            <button class="btn" id="btnDormir" onclick="dormir()">Dormir off</button>
            <button class="btn btn-verde" id="btnEncender" onclick="encenderApagar()">ON</button>
        </div>
        <p style="margin:18px 0 0;font-size:0.9rem;">
            <a href="/config" target="_blank" rel="noopener" style="color:#04d361;text-decoration:none;">Configuración ▶</a>
        </p>
    </div>
    <script>
        let estaciones = [];
        let cursor = 0;
        let dormirSet = 0;
        let dormirRemain = 0;
        // Estado inicial "apagada" a propósito: el botón arranca rotulado ON, así que
        // radioOff debe ser true para que signifiquen lo mismo. Con false, la primera
        // pulsación cree que la radio está sonando y manda /apagar en vez de /encender,
        // y hace falta pulsar dos veces: la primera se pierde, la segunda ya funciona.
        // Además, si /status no llegara nunca, /apagar es la petición equivocada y
        // /encender es idempotente (si ya está encendida no hace nada).
        let radioOff = true;
        let metaEnPantalla = null;   // Última línea de metadatos pintada
        let tmrMeta = 0;             // Espera antes de medir si el texto cabe en la caja
        const opcionesDormir = [90, 80, 70, 60, 50, 40, 30, 20, 10, 5, 1, 0];

        // Lista completa de emisoras; la selección se hace pinchando sobre el nombre.
        // Los nodos se crean con la API del DOM y el texto se pone con textContent, nunca
        // con innerHTML: los nombres vienen de /emisoras y son texto elegido por el
        // usuario (los mete al pegar una M3U), así que inyectarlos como HTML permitiría
        // que un "<" malicioso rompiera la página. Además solo se reconstruye la lista
        // si ha cambiado alguna fila, porque rehacerla en cada refresco (cada 4 s) movería
        // el elemento que el usuario está pulsando y cortaría el scroll de la lista.
        let listaPintada = '';     // Firma de lo que hay escrito ahora en la lista
        const renderizar = () => {
            const n = estaciones.length;
            if (!n) return;
            const nombres = estaciones.join('\n');
            const lista = document.getElementById('lista');
            if (n + '|' + nombres === listaPintada) {
                // La lista no ha cambiado (lo normal en cada refresco): solo hace falta
                // mover la marca de la emisora activa, sin reconstruir las filas
                marcarActiva();
                return;
            }
            listaPintada = n + '|' + nombres;

            lista.textContent = '';                // Vacía la lista anterior
            const frag = document.createDocumentFragment();
            for (let i = 0; i < n; i++) {
                const fila = document.createElement('div');
                fila.className = 'entrada';
                // textContent escapa lo que sea: la "&" de una CC o el "<" de un nombre
                // raro salen tal cual en vez de interpretar HTML
                fila.textContent = String(i + 1).padStart(2, '0') + ' - ' + estaciones[i];
                fila.addEventListener('click', () => seleccionar(i));
                frag.appendChild(fila);
            }
            lista.appendChild(frag);
            marcarActiva();
        }

        // Pone la clase que resalta la emisora seleccionada en la fila que le toca
        const marcarActiva = () => {
            const filas = document.getElementById('lista').children;
            for (let i = 0; i < filas.length; i++) {
                filas[i].classList.toggle('sel-activa', i === cursor);
            }
        }

        const seleccionar = (idx) => {
            cursor = idx;          // Marca la emisora al instante
            renderizar();
            fetch('/seleccionar?idx=' + idx)
                .then(() => setTimeout(refrescar, 300))
                .catch(() => setTimeout(refrescar, 500));
        }

        // Pinta en la página lo que devuelve /status. Va aparte de refrescar() a propósito:
        // si al pintar saltara un error, el catch() de refrescar() lo mezclaría con un fallo
        // de red y enseñaría "Sin conexión con la radio", acusando al ESP32 de algo que no
        // ha hecho. Con esta separación, el error real sale por la consola del navegador.
        const pintarEstado = (d) => {
            document.getElementById('estacion').innerText = d.emisora;
            document.getElementById('vol').value = d.volumen;
            document.getElementById('noticias').checked = (d.noticias === true || d.noticias === 'true' || d.noticias === '1');
            document.getElementById('alLv').checked = (d.alarmaLv === true || d.alarmaLv === 'true' || d.alarmaLv === '1');
            document.getElementById('alSd').checked = (d.alarmaSd === true || d.alarmaSd === 'true' || d.alarmaSd === '1');
            dormirSet = d.dormirSet;
            dormirRemain = d.dormir;
            radioOff = (d.radioOff === true || d.radioOff === 'true' || d.radioOff === '1');
            actualizarBotones();
            const activo = document.activeElement;
            if (activo !== document.getElementById('hlv')) {
                document.getElementById('hlv').value = String(d.hlv).padStart(2, '0') + ':' + String(d.mlv).padStart(2, '0');
            }
            if (activo !== document.getElementById('hsd')) {
                document.getElementById('hsd').value = String(d.hfinde).padStart(2, '0') + ':' + String(d.mfinde).padStart(2, '0');
            }
                cursor = d.indice;
                renderizar();
                mostrarMeta(d);
                mostrarAvisoHora(d.horaOk);
        }

        const refrescar = () => {
            // cache:'no-store' evita que el navegador sirva un /status viejo de su caché
            // (la web es dinámica: el mismo siempre cambia si cambia la radio).
            fetch('/status', { cache: 'no-store' })
                .then(r => {
                    // En cuanto el ESP32 contesta, el problema ya no es de red. Da igual
                    // que venga un 4xx/5xx o que el cuerpo venga mal formado: en los dos
                    // casos la radio ha respondido y hay que decirlo así. Antes solo se
                    // marcaba en el 4xx/5xx, así que un JSON corrupto con HTTP 200
                    // acababa igualmente en "Sin conexión con la radio", que es justo
                    // el diagnóstico falso que esconde un fallo del propio firmware.
                    if (!r.ok) {
                        const e = new Error('HTTP ' + r.status + ' ' + (r.statusText || ''));
                        e.huboRespuesta = true;
                        throw e;
                    }
                    return r.json().catch(e => {
                        // El cuerpo llegó pero no es JSON válido: se marca igual.
                        e.huboRespuesta = true;
                        throw e;
                    });
                })
                .then(d => {
                    try {
                        pintarEstado(d);
                    } catch (e) {
                        console.error('[radio] /status llegó bien pero no se pudo pintar:', e);
                        mostrarAviso('Error al mostrar los datos de la radio');
                        return;
                    }
                    mostrarAviso(d.error);
                })
                .catch(e => {
                    // Se registra siempre el motivo real: si vuelve a pasar, F12 ->
                    // Consola lo dice sin tener que deducirlo del aviso de la pantalla.
                    console.warn('[radio] /status no ha respondido:', e && e.message ? e.message : e);
                    // "Sin conexión" solo si de verdad no hubo respuesta. Si el ESP32
                    // contestó con un error, decirlo: son dos problemas distintos.
                    mostrarAviso(e && e.huboRespuesta
                        ? 'La radio ha contestado con un error'
                        : 'Sin conexión con la radio');
                });
        }

        // Aviso rojo de incidencia (sin audio, sin conexión). Se muestra solo si el
        // mensaje no está vacío, y se oculta en cuanto /status deja de mandar ninguno.
        const mostrarAviso = (texto) => {
            const aviso = document.getElementById('avisoError');
            const msg = texto || '';
            if (msg === '') {
                aviso.style.display = 'none';
                aviso.textContent = '';
                return;
            }
            aviso.textContent = msg;
            aviso.style.display = 'block';
        }

        // Aviso de reloj sin hora. Caja y tono propios, aparte del aviso de error: que la radio
        // no sepa la hora no es lo mismo que no suene, y mezclar los dos mensajes haría creer
        // que el amplificador está roto cuando lo único que falta es que pase por el NTP.
        //
        // Ojo al signo: el aviso sale SOLO si el firmware dice explícitamente que no hay hora
        // (false, "false" o "0"). Si el campo no viniera en la respuesta, que es lo que pasaría
        // con una página cacheada contra un firmware viejo, no se enseña nada: es mejor no
        // avisar que dar un aviso que no se sabe si es cierto.
        const mostrarAvisoHora = (ok) => {
            const aviso = document.getElementById('avisoHora');
            const falta = (ok === false || ok === 'false' || ok === '0');
            if (!falta) {
                aviso.style.display = 'none';
                aviso.textContent = '';
                return;
            }
            aviso.textContent = 'Sin hora NTP todavía: las alarmas y las noticias no funcionan hasta que la haya.';
            aviso.style.display = 'block';
        }

        // Metadatos que envía la emisora (tema/StreamTitle, nombre ICy, descripción, género,
        // bitrate y web). Se componen en una sola línea separada por "·"; como la letra es
        // pequeña y la caja estrecha, la línea se desplaza en horizontal en bucle cuando no
        // cabe entera. El texto íntegro queda también en el globo de ayuda de la caja.
        const mostrarMeta = (d) => {
            const m = d.meta || {};
            const partes = [];
            if (m.titulo)      partes.push('♪ ' + m.titulo);
            if (m.nombreIcy)   partes.push('Emisora: ' + m.nombreIcy);
            if (m.descripcion) partes.push('Info: ' + m.descripcion);
            if (m.genero)      partes.push('Género: ' + m.genero);
            if (m.bitrate > 0) partes.push(m.bitrate / 1000 + ' kbps');
            if (m.urlIcy)      partes.push(m.urlIcy);

            const marco = document.getElementById('meta');
            const hay = partes.length > 0;
            marco.classList.toggle('sin-datos', !hay);
            const texto = hay ? partes.join('   ·   ')
                              : (radioOff ? 'Radio apagada' : 'Esta emisora no envía metadatos');

            // Si el texto no ha cambiado no se toca el DOM: rehacerlo reiniciaría la cinta
            if (texto === metaEnPantalla) return;
            metaEnPantalla = texto;
            document.getElementById('metaTexto').textContent = texto;
            document.getElementById('metaCopia').textContent = texto;
            marco.title = texto;

            // La copia duplicada solo hace falta para el bucle: el desplazamiento es
            // exactamente media pista, es decir, una de las dos copias. Se mide una sola
            // pieza de texto (no la pista completa) porque si no, la copia haría creer
            // que cualquier línea, aunque sea cortísima, necesita desplazarse.
            clearTimeout(tmrMeta);
            tmrMeta = setTimeout(function () {
                const ancho = document.getElementById('metaTexto').getBoundingClientRect().width;
                marco.classList.toggle('desborda', Math.round(ancho) > marco.clientWidth + 1);
            }, 60);
        }
        // Los avisos de red de estos avisos "en segundo plano" no se muestran: el usuario
        // ya ve el gesto en la pantalla y, si la radio se quedó sin WiFi, el próximo
        // refresco de /status le avisa. Con .catch() se evita el error en consola.
        const setVol = (v) => { fetch('/volumen?val=' + v).catch(() => {}); };
        const setNoticias = (v) => { fetch('/noticias?val=' + (v ? 1 : 0)).catch(() => {}); };
        const enviarAlarmas = () => {
            const lv = document.getElementById('alLv').checked ? 1 : 0;
            const sd = document.getElementById('alSd').checked ? 1 : 0;
            const hlv = document.getElementById('hlv').value;
            const hsd = document.getElementById('hsd').value;
            fetch('/alarmas?lv=' + lv + '&finde=' + sd +
                '&hlv=' + (hlv ? hlv.split(':')[0] : 6) +
                '&mlv=' + (hlv ? hlv.split(':')[1] : 0) +
                '&hfinde=' + (hsd ? hsd.split(':')[0] : 8) +
                '&mfinde=' + (hsd ? hsd.split(':')[1] : 0)).catch(() => {});
        }
        // Botón ON/OFF: muestra "OFF" en rojo cuando la radio suena y "ON" en verde
        // cuando está apagada. Pulsar alterna el estado.
        const encenderApagar = () => {
            if (radioOff) {
                // Radio apagada -> pulsar la enciende (ruta /encender, que no toca el temporizador)
                radioOff = false;
                fetch('/encender').then(() => setTimeout(refrescar, 300)).catch(() => setTimeout(refrescar, 500));
            } else {
                // Radio sonando -> pulsar la apaga
                radioOff = true;
                fetch('/apagar').then(() => setTimeout(refrescar, 300)).catch(() => setTimeout(refrescar, 500));
            }
            actualizarBotones();
        }

        // Refresca las etiquetas y colores de ambos botones según el estado de la radio
        const actualizarBotones = () => {
            const bDormir = document.getElementById('btnDormir');
            const bEnc = document.getElementById('btnEncender');
            if (radioOff) {
                bEnc.classList.remove('btn-rojo');
                bEnc.classList.add('btn-verde');
                bEnc.innerText = 'ON';
                bDormir.innerText = 'Dormir off';
            } else {
                bEnc.classList.remove('btn-verde');
                bEnc.classList.add('btn-rojo');
                bEnc.innerText = 'OFF';
                bDormir.innerText = dormirRemain > 0 ? 'Dormir en ' + dormirRemain + ' min.' : 'Dormir off';
            }
        }

        // Botón de temporización: recorre las opciones de minutos (90, 80 ... 1, 0)
        const dormir = () => {
            if (radioOff) return;  // El temporizador solo tiene sentido con la radio encendida
            let idx = opcionesDormir.indexOf(dormirSet);
            if (idx === -1) idx = 9;
            dormirSet = opcionesDormir[(idx + 1) % opcionesDormir.length];
            document.getElementById('btnDormir').innerText = dormirSet > 0 ? 'Dormir en ' + dormirSet + ' min.' : 'Dormir off';
            fetch('/dormir?min=' + dormirSet).catch(() => {});
        }
        setInterval(refrescar, 4000);
        window.onload = function () {
            fetch('/emisoras').then(r => r.json()).then(d => {
                estaciones = d.emisoras;
                renderizar();   // Pinta la lista aunque el primer /status tarde en responder
                refrescar();
            }).catch(() => {
                document.getElementById('estacion').textContent = 'Sin conexión con la radio';
            });
        };
    </script>
</body>
</html>
)rawliteral";
}

// --- PÁGINA DE CONFIGURACIÓN: EMISORAS DE NOTICIAS Y ALARMAS ---
const char* getHTMLConfig() {
  return R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Configuración de emisoras</title>
    <style>
        body { font-family: system-ui, -apple-system, sans-serif; background: #121214; color: #fff; text-align: center; padding: 12px; margin: 0; }
        .wrapper { max-width: 400px; margin: 24px auto; background: #202024; padding: 24px; border-radius: 12px; border: 1px solid #29292e; box-shadow: 0 8px 24px rgba(0,0,0,0.3); }
        h1 { color: #04d361; font-size: 1.35rem; margin-top: 0; }
        .cfg-item { margin: 16px 0; text-align: left; }
        .cfg-item label { display: block; color: #a8a8b3; font-size: 0.9rem; margin-bottom: 6px; }
        select { width: 100%; padding: 10px; border-radius: 6px; border: 1px solid #323238; background: #121214; color: #fff; font-size: 0.95rem; box-sizing: border-box; }
        .btn { display: block; width: 100%; background: #04d361; border: none; color: #121214; padding: 12px 0; margin-top: 16px; font-weight: bold; border-radius: 6px; cursor: pointer; font-size: 1rem; }
        .btn:hover { background: #05e66a; }
        .btn-sec { display: block; width: 100%; background: #4d4d57; border: none; color: #fff; padding: 12px 0; margin-top: 10px; font-weight: bold; border-radius: 6px; cursor: pointer; font-size: 1rem; }
        .btn-sec:hover { background: #5c5c69; }
        .msg { color: #04d361; font-weight: bold; margin: 10px 0 0; min-height: 20px; }
        .msg.error { color: #f04a4a; }
        .sep { border: 0; border-top: 1px solid #323238; margin: 22px 0 4px; }
        .titulo-seccion { color: #fff; font-size: 1rem; font-weight: bold; margin: 18px 0 4px; text-align: left; }
        input[type=text] { width: 100%; padding: 10px; margin: 4px 0; border-radius: 6px; border: 1px solid #323238; background: #121214; color: #fff; font-size: 0.95rem; box-sizing: border-box; }
        textarea { width: 100%; padding: 9px; margin: 4px 0; border-radius: 6px; border: 1px solid #323238; background: #121214; color: #fff; font-size: 0.82rem; box-sizing: border-box; font-family: ui-monospace, Menlo, Consolas, monospace; resize: vertical; }
        input[type=file] { width: 100%; margin: 6px 0; font-size: 0.85rem; color: #a8a8b3; }
        .pista { color: #a8a8b3; font-size: 0.8rem; margin: 2px 0 6px; }
        a.btn { text-decoration: none; text-align: center; }
        .aviso-m3u { display: block; text-align: left; background: #4a3a20; color: #ffdba1; border: 1px solid #7a6030; border-radius: 6px; padding: 9px 11px; font-size: 0.83rem; margin: 8px 0 0; }
        .btn-add { display: block; width: 100%; background: #04d361; border: none; color: #121214; padding: 11px 0; margin-top: 8px; font-weight: bold; border-radius: 6px; cursor: pointer; font-size: 0.95rem; }
        .btn-add:hover { background: #05e66a; }
        .gestor { max-height: 230px; overflow-y: auto; text-align: left; margin-top: 8px; border: 1px solid #323238; border-radius: 6px; background: #121214; }
        .fila { display: flex; align-items: center; gap: 8px; padding: 7px 10px; border-bottom: 1px solid #29292e; }
        .fila:last-child { border-bottom: none; }
        .fila .nom { flex: 1; font-size: 0.88rem; color: #e1e1e6; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
        .fila form { margin: 0; flex: 0 0 auto; }
        .btn-borrar { background: #4d4d57; border: none; color: #fff; padding: 5px 10px; border-radius: 4px; cursor: pointer; font-size: 0.78rem; }
        .btn-borrar:hover { background: #d64848; }
        .vacio { padding: 12px; color: #a8a8b3; font-size: 0.88rem; }
        .aviso { display: none; text-align: left; background: #4a2020; color: #ffb4b4; border: 1px solid #7a3030; border-radius: 6px; padding: 9px 11px; font-size: 0.83rem; margin: 10px 0 0; }
        .destacada { background: #1d3a2a; }
    </style>
</head>
<body>
    <div class="wrapper">
        <h1>Configuración de la radio</h1>

        <div class="cfg-item">
            <label>Emisora para las NOTICIAS automáticas (cada hora, min 00 a 06)</label>
            <select id="selNoticias">
                <option value="-1">La que esté sonando (no cambiar de emisora)</option>
            </select>
        </div>

        <div class="cfg-item">
            <label>Emisora para la ALARMA de lunes a viernes</label>
            <select id="selLv">
                <option value="-1">La que esté sonando (sin fijar)</option>
            </select>
        </div>

        <div class="cfg-item">
            <label>Emisora para la ALARMA de sábado y domingo</label>
            <select id="selSd">
                <option value="-1">La que esté sonando (sin fijar)</option>
            </select>
        </div>

        <button class="btn" onclick="guardar()">Guardar configuración</button>
        <p class="msg" id="msg"></p>

        <hr class="sep">
        <div class="titulo-seccion">Añadir una emisora</div>
        <form method="POST" action="/config_add">
            <input type="text" name="name" id="nuevaNombre" placeholder="Nombre de la emisora" maxlength="48" required>
            <input type="text" name="url" id="nuevaUrl" placeholder="https://... (mp3, m3u8, pls)" maxlength="300" required>
            <p class="pista">La URL debe empezar por http:// o https:// y no puede estar repetida.</p>
            <button class="btn-add" type="submit">Añadir emisora</button>
        </form>
        <p class="msg" id="msgAdd"></p>

        <p class="aviso" id="avisoGuardado">Atención: la memoria permanente no está disponible. Las emisoras que añadas o borres se perderán al reiniciar la radio.</p>

        <hr class="sep">
        <div class="titulo-seccion">Salvar y cargar la lista de emisoras</div>
        <a class="btn" href="/config_export" download="radio_esp32_emisoras.m3u">Salvar Emisoras</a>
        <p class="pista">Descarga la lista actual en un fichero <b>.m3u</b>, el formato de
            listas de reproducción. Sirve como copia de seguridad y se puede abrir en
            cualquier reproductor de radio.</p>

        <div class="titulo-seccion" style="margin-top:16px;">Cargar Emisoras</div>
        <p class="aviso-m3u">Cargar una lista <b>sustituye</b> todas las emisoras actuales.
            Las de NOTICIAS y las de las ALARMAS <b>no se reasignan</b>: siguen apuntando
            al nº que tenían antes de cargar, así que pueden quedar vacías o señalar otra
            emisora distinta. <b>Después de cargar, revise las tres emisoras de arriba y
            vuelva a fijarlas.</b></p>
        <form method="POST" action="/config_import" onsubmit="return comprobarImportacion()">
            <input type="file" id="ficheroM3u" onchange="leerFichero(this)">
            <p class="pista">En el PC, pulse el botón de arriba y elija el fichero <b>.m3u</b>.
                En el móvil puede que el selector <b>no muestre</b> los ficheros .m3u: en ese
                caso abra el fichero con un editor de texto, copie todo su contenido y
                péguelo en el recuadro de abajo. Ambas formas hacen lo mismo.</p>
            <textarea name="contenido" id="contenidoM3u" rows="5" placeholder="... o pegue aquí el contenido de la lista"></textarea>
            <button class="btn-add" type="submit">Cargar Emisoras</button>
        </form>

        <hr class="sep">
        <div class="titulo-seccion">Emisoras (<span id="contador">0</span>)</div>
        <p class="pista">Borrar una emisora renumera las de noticias y alarmas para que sigan apuntando a la misma.</p>
        <div class="gestor" id="gestor"></div>

        <button class="btn-sec" onclick="volver()">Volver a la página principal</button>
    </div>
    <script>
        let limiteEmisoras = 0;
        const TAM_MAX_IMPORT_M3U = 128 * 1024;   // el mismo tope que comprueba el servidor
        // Mensajes que llegan tras el POST (el cuerpo del POST se pierde al redirigir)
        // Desplaza la lista hasta la fila indicada y la resalta. La nueva emisora se
        // añade al final, en una lista con scroll: sin esto no se ve que se ha guardado.
        const destacarFila = (indice) => {
            const fila = document.querySelectorAll('#gestor .fila')[indice];
            if (!fila) return;
            fila.scrollIntoView({ block: 'center' });
            fila.classList.add('destacada');
        }

        const mostrarMensaje = () => {
            const p = new URLSearchParams(location.search);
            const msg = document.getElementById('msgAdd');
            const n = p.get('n') ? ' "' + p.get('n') + '"' : '';
            const pos = p.get('pos');
            if (p.get('err')) {
                msg.innerText = p.get('err');
                msg.classList.add('error');
            } else if (p.get('ok') === 'add') {
                msg.innerText = 'Emisora añadida' + n + (pos ? ' como la nº ' + pos : '');
                msg.classList.remove('error');
                destacarFila(Number(pos) - 1);
            } else if (p.get('ok') === 'del') {
                msg.innerText = 'Emisora borrada' + n;
                msg.classList.remove('error');
            } else if (p.get('ok') === 'imp') {
                const extras = [];
                if (Number(p.get('desc')) > 0) extras.push(p.get('desc') + ' fuera del tope de ' + limiteEmisoras + ' y descartadas');
                if (Number(p.get('ign')) > 0) extras.push(p.get('ign') + ' líneas no válidas o repetidas e ignoradas');
                msg.innerText = 'Lista cargada: ' + p.get('n') + ' emisoras' +
                    (extras.length ? ' (' + extras.join('; ') + ')' : '') + '. ' +
                    'IMPORTANTE: las emisoras de NOTICIAS y de las ALARMAS no se han reasignado, ' +
                    'siguen apuntando al nº que tenían antes. Revise las tres de arriba y vuelva a fijarlas.';
                msg.classList.remove('error');
            }
        }

        const pintarLista = (d) => {
                const selN = document.getElementById('selNoticias');
                const selL = document.getElementById('selLv');
                const selS = document.getElementById('selSd');
                limiteEmisoras = d.limite;
                selN.textContent = '';
                selL.textContent = '';
                selS.textContent = '';
                const gestor = document.getElementById('gestor');
                gestor.textContent = '';
                document.getElementById('contador').innerText = d.emisoras.length;
                if (!d.guardado) {
                    document.getElementById('avisoGuardado').style.display = 'block';
                }

                d.emisoras.forEach((nombre, i) => {
                    const etiqueta = String(i + 1).padStart(2, '0') + ' - ' + nombre;

                    const oN = document.createElement('option');
                    oN.value = i;
                    oN.textContent = etiqueta;
                    oN.selected = (i === d.noticias);
                    selN.appendChild(oN);

                    const oL = document.createElement('option');
                    oL.value = i;
                    oL.textContent = etiqueta;
                    oL.selected = (i === d.lv);
                    selL.appendChild(oL);

                    const oS = document.createElement('option');
                    oS.value = i;
                    oS.textContent = etiqueta;
                    oS.selected = (i === d.sd);
                    selS.appendChild(oS);

                    // Fila con su botón de borrar (POST a /config_del)
                    const fila = document.createElement('div');
                    fila.className = 'fila';

                    const nom = document.createElement('span');
                    nom.className = 'nom';
                    nom.textContent = etiqueta;   // textContent: no interpreta HTML
                    nom.title = nombre;
                    fila.appendChild(nom);

                    const form = document.createElement('form');
                    form.method = 'POST';
                    form.action = '/config_del';
                    form.onsubmit = function () {
                        return confirm('¿Borrar la emisora "' + nombre + '"?');
                    };
                    const hidden = document.createElement('input');
                    hidden.type = 'hidden';
                    hidden.name = 'idx';
                    hidden.value = i;
                    form.appendChild(hidden);
                    const btn = document.createElement('button');
                    btn.className = 'btn-borrar';
                    btn.type = 'submit';
                    btn.innerText = 'Borrar';
                    form.appendChild(btn);
                    fila.appendChild(form);

                    gestor.appendChild(fila);
                });

                // Una referencia guardada puede apuntar a una posición que ya no existe,
                // normalmente tras cargar un .m3u (las referencias no se reasignan). Si no
                // se avisa, el desplegable mostraría la primera de la lista y parecería que
                // todo estaba correcto. El -1 de los tres desplegables es una opción real
                // ("la que esté sonando"), así que no se marca.
                marcarSinFijar(selN, d.noticias, d.emisoras.length);
                marcarSinFijar(selL, d.lv, d.emisoras.length);
                marcarSinFijar(selS, d.sd, d.emisoras.length);

                // Se fija el valor a mano en los tres: si lo guardado es el -1, ninguna de
                // las opciones de emisora queda seleccionada y el navegador elegiría la
                // primera por su cuenta, que es justo lo que no se quiere ver.
                selN.value = String(d.noticias);
                selL.value = String(d.lv);
                selS.value = String(d.sd);

                if (!d.emisoras.length) {
                    const aviso = document.createElement('div');
                    aviso.className = 'vacio';
                    aviso.innerText = 'No hay emisoras. Añade una arriba.';
                    gestor.appendChild(aviso);
                }
        }

        // Añade a un desplegable una opción de aviso, ya seleccionada, cuando la emisora
        // que tenía fijada ya no está en la lista. Se fija < 0 (el -1 de "sin fijar" es
        // una opción de verdad) y se deja que /config_save la corrija al guardar.
        const marcarSinFijar = (sel, valor, total) => {
                if (valor < 0 || valor < total) return;
                const o = document.createElement('option');
                o.value = String(valor);
                o.textContent = '⚠ apuntaba a la nº ' + (valor + 1) + ', ya no existe: elija otra';
                o.selected = true;
                sel.appendChild(o);
        }

        // Al elegir el fichero se vuelca su contenido en el textarea. Así el formulario es
        // un POST normal y el usuario puede ver (o corregir) lo que se va a importar, sin
        // que el servidor tenga que analizar una subida multipart.
        // El <input type="file"> va SIN atributo accept a propósito: en Android e iOS un
        // filtro de tipos deja fuera los .m3u (no tienen tipo MIME registrado) y el
        // selector no muestra ningún fichero. Sin filtro se ve todo, y el servidor ya
        // descarta las líneas que no sean URLs válidas.
        const leerFichero = (input) => {
                const fichero = input.files && input.files[0];
                if (!fichero) return;
                const recuadro = document.getElementById('contenidoM3u');
                const lector = new FileReader();
                lector.onload = function (e) {
                        recuadro.value = e.target.result;
                        if (!recuadro.value.trim()) alert('El fichero está vacío.');
                };
                lector.onerror = function () {
                        recuadro.value = '';
                        alert('No se ha podido leer el fichero. Inténtelo de nuevo o pegue su contenido en el recuadro.');
                };
                lector.readAsText(fichero, 'UTF-8');
        }

        // Importar reemplaza la lista entera, así que se pide confirmación antes de enviar.
        const comprobarImportacion = () => {
                const recuadro = document.getElementById('contenidoM3u');
                const texto = recuadro.value.trim();
                if (!texto) {
                        alert('Elija un fichero .m3u o pegue el contenido de la lista.');
                        return false;
                }
                // El servidor rechaza lo que pase de 128 KB, así que se avisa antes de
                // enviar en vez de dejar que la carga falle y no se entienda por qué.
                if (texto.length > TAM_MAX_IMPORT_M3U) {
                        alert('La lista es demasiado grande (' + Math.round(texto.length / 1024) +
                                ' KB). El máximo son ' + (TAM_MAX_IMPORT_M3U / 1024) + ' KB.');
                        return false;
                }
                // Si no hay ni una URL, el servidor lo va a rechazar: mejor decirlo aquí.
                if (!/^https?:\/\//im.test(texto)) {
                        alert('No se ve ninguna URL (http:// o https://) en el texto. ' +
                                'El formato debe ser una URL por línea, opcionalmente precedida de #EXTINF.');
                        return false;
                }
                return confirm('Se va a SUSTITUIR la lista actual de emisoras por la del fichero.\n\n' +
                        'Las emisoras de NOTICIAS y de las ALARMAS NO se reasignan: después ' +
                        'deberá revisarlas y volver a fijarlas.\n\n¿Continuar?');
        }

        const guardar = () => {
            document.getElementById('msg').innerText = 'Guardando...';
            const url = '/config_save?noticias=' + document.getElementById('selNoticias').value +
                        '&lv=' + document.getElementById('selLv').value +
                        '&sd=' + document.getElementById('selSd').value;
            fetch(url).then(r => r.text()).then(t => {
                document.getElementById('msg').innerText = (t === 'OK') ? 'Configuración guardada ✓' : 'Error al guardar';
            });
        }

        const volver = () => {
            window.location.href = '/';
        }

        // Los mensajes se leen despues de cargar(): para resaltar la fila nueva
        // hace falta que la lista ya esté pintada
        window.onload = function () {
            fetch('/config_data').then(r => r.json()).then(d => {
                pintarLista(d);
                mostrarMensaje();
            });
        };
    </script>
</body>
</html>
)rawliteral";
}

// --- PORTAL CAUTIVO: PÁGINA DE CONFIGURACIÓN DEL WIFI ---
String getHTMLWifiConfig(const String& mensajeError) {
  String pagina = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Configuración WiFi - Radio ESP32</title>
    <style>
        body { font-family: system-ui, -apple-system, sans-serif; background: #121214; color: #fff; text-align: center; padding: 12px; margin: 0; }
        .wrapper { max-width: 380px; margin: 24px auto; background: #202024; padding: 24px; border-radius: 12px; border: 1px solid #29292e; box-shadow: 0 8px 24px rgba(0,0,0,0.3); }
        h1 { color: #04d361; font-size: 1.4rem; margin-top: 0; }
        p { color: #a8a8b3; font-size: 0.9rem; line-height: 1.5; }
        input[type=text], input[type=password] { width: 90%; padding: 12px; margin: 6px 0; border-radius: 6px; border: 1px solid #323238; background: #121214; color: #fff; font-size: 1rem; box-sizing: border-box; }
        .pass-check { display: block; text-align: left; width: 90%; margin: 2px auto 0; color: #a8a8b3; font-size: 0.85rem; cursor: pointer; }
        input[type=checkbox] { accent-color: #04d361; transform: scale(1.1); margin-right: 6px; vertical-align: middle; cursor: pointer; }
        .btn { background: #04d361; border: none; color: #121214; padding: 12px 0; margin-top: 10px; font-weight: bold; border-radius: 6px; cursor: pointer; font-size: 1rem; width: 90%; }
        .btn:hover { background: #05e66a; }
        .red { color: #f04a4a; font-weight: bold; margin: 8px 0; }
        .redes { max-height: 180px; overflow-y: auto; text-align: left; margin: 10px 0; border: 1px solid #323238; border-radius: 6px; background: #121214; }
        .red-item { padding: 8px 10px; border-bottom: 1px solid #29292e; color: #e1e1e6; cursor: pointer; font-size: 0.9rem; }
        .red-item:hover { background: #29292e; }
        .red-item:last-child { border-bottom: none; }
    </style>
</head>
<body>
    <div class="wrapper">
        <h1>Configuración de WiFi</h1>
        <p>Conectado al punto de acceso <b>
)rawliteral";
  pagina += ap_ssid;
  pagina += R"rawliteral(
</b>. Seleccione su red o escríbala y pulse Conectar.</p>
        <button class="btn" type="button" onclick="escanear()">Buscar redes WiFi</button>
        <div class="redes" id="redes" style="display:none"></div>
        <form method="GET" action="/save">
            <input type="text" name="ssid" id="ssid" placeholder="Nombre de la red (SSID)" required>
            <input type="password" name="pass" id="pass" placeholder="Contraseña" autocomplete="off">
            <label class="pass-check"><input type="checkbox" id="verPass" onchange="togglePass()"> Mostrar contraseña</label>
            <button class="btn" type="submit">Conectar</button>
        </form>
)rawliteral";
  if (mensajeError.length() > 0) {
    pagina += "<div class=\"red\">";
    pagina += mensajeError;
    pagina += "</div>";
  }
  pagina += R"rawliteral(
    </div>
    <script>
        const togglePass = () => {
            const campo = document.getElementById('pass');
            campo.type = (campo.type === 'password') ? 'text' : 'password';
        }

        const escanear = () => {
            const div = document.getElementById('redes');
            div.style.display = 'block';
            div.innerHTML = 'Buscando redes...';
            fetch('/scan').then(r => r.json()).then(d => {
                if (!d.redes.length) { div.innerHTML = '<div class="red-item">No se encontraron redes.</div>'; return; }
                div.innerHTML = '';
                d.redes.forEach(r => {
                    const item = document.createElement('div');
                    item.className = 'red-item';
                    item.textContent = r.ssid;
                    item.onclick = function () { document.getElementById('ssid').value = r.ssid; div.style.display = 'none'; };
                    div.appendChild(item);
                });
            });
        }
    </script>
</body>
</html>
)rawliteral";
  return pagina;
}

// --- PORTAL CAUTIVO: PÁGINA DE RESULTADO DE LA CONFIGURACIÓN ---
String getHTMLWifiConfigResultado(bool exito, const String& ssid) {
  String pagina = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Resultado - Configuración WiFi</title>
    <style>
        body { font-family: system-ui, -apple-system, sans-serif; background: #121214; color: #fff; text-align: center; padding: 12px; margin: 0; }
        .wrapper { max-width: 380px; margin: 24px auto; background: #202024; padding: 24px; border-radius: 12px; border: 1px solid #29292e; }
        h1 { font-size: 1.3rem; margin-top: 0; }
        p { color: #a8a8b3; font-size: 0.95rem; line-height: 1.5; }
        .ok { color: #04d361; font-weight: bold; }
        .err { color: #f04a4a; font-weight: bold; }
    </style>
</head>
<body>
    <div class="wrapper">
)rawliteral";
  if (exito) {
    pagina += "<h1 class=\"ok\">Conexión correcta</h1>";
    pagina += "<p class=\"ok\">La radio se ha conectado a la red <b>";
    pagina += ssid;
    pagina += "</b>. El dispositivo se reiniciará. Cuando termine, acceda a la radio escribiendo en el navegador <b>http://Radio_ESP32.local</b> (o <b>http://Radio_ESP32</b>).</p>";
  } else {
    pagina += "<h1 class=\"err\">No se pudo conectar</h1>";
    pagina += "<p class=\"err\">No fue posible conectarse a <b>";
    pagina += ssid;
    pagina += "</b>. Compruebe la contraseña. El dispositivo se reiniciará para volver a intentarlo.</p>";
  }
  pagina += R"rawliteral(
    </div>
</body>
</html>
)rawliteral";
  return pagina;
}
