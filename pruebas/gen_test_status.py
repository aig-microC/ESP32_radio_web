"""Extrae del .ino la expresion que construye el JSON de /status y la funcion
escaparJson, y genera un .cpp autocontenido que se compila en el host.

Motivo: reproducir la concatenacion a mano en otro lenguaje fue
precisamente lo que fallo al diagnosticar (una comilla de diferencia).
Aqui manda el compilador de C++: el que decide que contiene cada literal.
"""

import re, sys, os

SKETCH = sys.argv[1]
OUT = sys.argv[2]

src = open(SKETCH, encoding="utf-8").read()
lineas = src.split("\n")


def bloque(primera_linea: str, desde: str, hasta: str) -> str:
    i = next(k for k, l in enumerate(lineas) if primera_linea in l)
    if hasta == "}":
        # llave de cierre sola en su linea (fin de una funcion)
        j = next(k for k in range(i + 1, len(lineas)) if lineas[k].rstrip() == "}")
    else:
        j = next(k for k in range(i, len(lineas)) if hasta in lineas[k])
    cuerpo = "\n".join(lineas[i:j + 1])
    ini = cuerpo.index(desde)
    return cuerpo[ini:]


# 1) La expresion completa: desde 'String json =' hasta el ';' final.
expresion = bloque('server.on("/status"', "String json =", '"}}";')
expresion = expresion[:expresion.rindex(";") + 1]
# la plantilla ya antepone 'String json = '
expresion = expresion[len("String json = "):]

# 2) La funcion de escapado, tal cual esta en el firmware.
escapar = bloque("String escaparJson(const String& texto) {", "String escaparJson", "}")

# 2b) La cuenta atras del temporizador de sueño, tambien tal cual. Antes era un stub
#     fijo que devolvia 0; ahora que el firmware la expone con parametros (minutos y
#     hasta, leidos de una vez) se puede compilar la de verdad, que es lo que quiere este
#     banco: que decida el compilador y no una copia que puede quedarse vieja.
dormir = bloque("int minutosRestantesDormir(int minutos, time_t hasta) {",
                "int minutosRestantesDormir", "}")

# 3) Los identificadores que la expresion necesita, extraidos del propio codigo
#    para que el banco falle si el firmware anade un campo nuevo y aqui no.
usados = re.findall(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(", expresion)
CONSTANTES = {
    "String", "escaparJson", "indiceValido",
}

plantilla = '''// Generado por gen_test_status.py -- no editar a mano.
// Compila la expresion real de /status tal cual esta en ESP32_radio_web.ino.
#include <string>
#include <cstdio>
#include <ctime>

// --- stand-in minimo de Arduino String -------------------------------------
// Solo nos interesa que el LEXER de C++ resuelva los literales, que es donde
// estaba el fallo. No reimplementamos la semantica de Arduino.
struct String {
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(long v) : s(std::to_string(v)) {}
  String(int v) : s(std::to_string(v)) {}
  const char* c_str() const { return s.c_str(); }
  size_t length() const { return s.size(); }
  char operator[](size_t i) const { return s[i]; }
  String& operator+=(char c) { s += c; return *this; }
  String& operator+=(const char* c) { s += c; return *this; }
  void reserve(size_t n) { s.reserve(n); }
};
static String operator+(const String& a, const String& b) { return String((a.s + b.s).c_str()); }
static String operator+(const String& a, const char* b)   { return String((a.s + b).c_str()); }
static String operator+(const char* a, const String& b)   { return String((std::string(a) + b.s).c_str()); }

// --- stubs de los datos que la ruta /status lee ----------------------------
struct InfoEmisora { String titulo, nombreIcy, descripcion, genero, urlIcy; long bitrate; };
static InfoEmisora meta;
static String listaEmisoras_dummy;
static String nombreActual;
static int  emisoraActual = 0;
static int  volumenActual  = 9;
static bool modoNoticias = false, alarmaSemana = false, alarmaFinDeSemana = false;
static bool radioApagada = false, avisoSinAudio = false;
static int  horaSemana = 6, minSemana = 0, horaFinDeSemana = 8, minFinDeSemana = 0;
// La ruta /status lee el temporizador con una sola instantanea, para que "dormir" y
// "dormirSet" no puedan salir de estados distintos. Aqui se sustituyen los dos valores
// que en el firmware entrega leerTemporizadorDormir(), que toma un candado por debajo y
// por eso no se puede compilar en el host.
static int    dormirMinutos = 0;
static time_t dormirHastaInstante = 0;
static bool indiceValido(int) { return true; }
// La bandera real de sincronizacion NTP, que en el firmware la pone el callback que
// registra lwIP (sntp_set_time_sync_notification_cb). Aqui se declara sola porque ese
// callback no se puede compilar en el host. Por defecto true, que es el caso normal de
// una placa que ya lleva un rato encendida: minutesRestantesDormir() solo difiere de
// lo que haria con la hora sin sincronizar cuando la bandera esta a false.
static volatile bool horaNtpSincronizada = true;

%(escapar)s

%(dormir)s

static void caso(const char* etiqueta) {
  String json = %(expresion)s
  printf("=== %s\\n", etiqueta);
  printf("%s\\n", json.c_str());
  printf("\\n");
}

int main(int argc, char** argv) {
  int modo = argc > 1 ? atoi(argv[1]) : 0;

  if (modo == 0) {
    // Caso real capturado del ESP32 con la radio encendida.
    // Valores tomados de la respuesta REAL del ESP32 (curl, 391 bytes), con los
    // mismos interruptores. Sirve para comprobar byte a byte que el arreglo
    // anade exactamente el caracter que faltaba.
    nombreActual   = String("Jazz Lounge");
    emisoraActual  = 21;
    modoNoticias   = true; alarmaSemana = true; alarmaFinDeSemana = true;
    radioApagada   = false; avisoSinAudio = false;
    meta.titulo    = String("The most delight - JAZZBEAT");
    meta.nombreIcy = String("JZR LOUNGE");
    meta.descripcion = String("JZR LOUNGE");
    meta.genero    = String("Various");
    meta.urlIcy    = String("https://jazzlounge.ice.infomaniak.ch/jazzlounge-high.mp3");
    meta.bitrate   = 128000;
    caso("real-jazz-lounge");
  } else if (modo == 1) {
    // Radio apagada: error vacio y meta vacia (el caso que rompia la web).
    nombreActual = String("01 - SER - Henares");
    emisoraActual = 0; radioApagada = true;
    meta = InfoEmisora(); meta.bitrate = 0;
    caso("apagada");
  } else if (modo == 2) {
    // Error de audio no vacio: la cadena de aviso tambien va al JSON.
    avisoSinAudio = true;
    meta = InfoEmisora(); meta.bitrate = 0;
    caso("sin-audio");
  } else if (modo == 3) {
    // NombresVaciles: el usuario puede escribir lo que quiera en /config.
    // Si escaparJson no cumple, el JSON se rompe aqui.
    // Nota: se usan escapes C reales, no \\uXXXX, porque aqui los bytes los
    // interpreta el compilador. Un NUL no cabe en un literal de C, asi que se
    // inyecta aparte: es justo el caracter que un nombre de emisora traeria
    // de la Flash y que rompe la respuesta si no se escapa.
    // "\\xB1a" seria un escape hex endless: se parte la cadena para cortarlo.
    nombreActual   = String("Radio \\"pe\\xC3\\xB1" "a\\" \\\\ con salto\\nde linea");
    meta.titulo    = String("Titulo con \\"comillas\\" y \\\\ barra");
    meta.nombreIcy = String("Ac\\xC3\\xA9" "ntos \\\\u\\xC3\\xA1 \\t tab");
    meta.descripcion = String("a");
    meta.descripcion.s += std::string("\\0b", 2);   // "a\0b": NUL embebido
    meta.genero    = String("");
    meta.urlIcy    = String("https://x/e\\xC3\\xB1" "?a=1&b=\\"2\\"");
    meta.bitrate   = 320000;
    caso("adversarial");
  } else if (modo == 4) {
    // Temporizador armado sobre un instante que YA HA PASADO, pero con la hora sin
    // sincronizar. Es la situacion que el arreglo del punto 4 persigue: /dormir no
    // deberia haber armado nada, pero si lo hizo (por ejemplo antes del reinicio) y la
    // hora no esta sincronizada, mostrar el valor configurado es lo honesto. Es
    // justamente lo que se llevaba con la comprobacion antigua: time() devolviendo la hora
    // de la ejecucion anterior. Ver el contraste con el modo 5.
    dormirMinutos = 5;
    dormirHastaInstante = time(nullptr) - 3600;   // hace una hora: ya caduco
    horaNtpSincronizada = false;
    caso("sin-sincronizar-temporizador-caducado");
  } else if (modo == 5) {
    // Exactamente lo mismo que el modo 4 pero CON la hora ya sincronizada. Con el reloj
    // en condiciones, un instante de corte que ya paso significa "temporizador cumplido":
    // quedan 0 minutos. Si los dos modos dieran el mismo numero, la bandera no se estaria
    // mirando y el arreglo del punto 4 seria teatro.
    dormirMinutos = 5;
    dormirHastaInstante = time(nullptr) - 3600;
    horaNtpSincronizada = true;
    caso("sincronizado-temporizador-caducado");
  } else if (modo == 6) {
    // Radio ENCENDIDA y sin hora NTP. Es el caso que la web tiene que avisar: la radio
    // suena con normalidad, asi que si nada se dice el usuario deduce que todo va bien,
    // cuando en realidad las alarmas y las noticias no van a funcionar. El campo "horaOk"
    // tiene que salir a false aqui aunque la radio este encendida: si saliera a true por
    // mirar el estado de encendido, el aviso de la web no tendria sentido.
    nombreActual = String("Ser Gandia");
    emisoraActual = 4; radioApagada = false;
    horaNtpSincronizada = false;
    meta.titulo = String("Radio Gandia SER");
    meta.bitrate = 64000;
    caso("encendida-sin-hora");
  }
  return 0;
}
'''

plantilla = (plantilla
             .replace("%(escapar)s", escapar)
             .replace("%(dormir)s", dormir)
             .replace("%(expresion)s", expresion))
open(OUT, "w", encoding="utf-8").write(plantilla)

print("expresion extraida (%d lineas):" % len(expresion.split("\n")))
print("escaparJson extraida (%d lineas)" % len(escapar.split("\n")))
print("minutosRestantesDormir extraida (%d lineas)" % len(dormir.split("\n")))
print("generado:", OUT)
