"""Barrea el sketch buscando el mismo error de construccion de JSON en otras rutas.

    ./barrer.py [ruta/al/ESP32_radio_web.ino]

Que mira, exactamente
---------------------
El fallo original fue que, dentro de la cadena que construye /status, un literal
empezaba un campo nuevo con  ,"campo":  en vez de  ","campo":. La diferencia es
UN caracter: la comilla escapada que CIERRA el valor del campo anterior.

El invariante que se comprueba
-----------------------------
En una concatenacion que construye JSON, si lo que se acaba de emitir es un
VALOR DE TEXTO, el literal siguiente tiene que empezar por la comilla que lo
cierra. Si en vez de eso empieza directamente por la coma, el valor anterior se
queda abierto y el JSON es invalido.

    bueno:  "...escaparJson(mensaje) +  \",\"meta\":{...     <- empieza por "
    roto:   "...escaparJson(mensaje) +  ,\"meta\":{...       <- empieza por ,

Un valor de texto lo emiten dos cosas:
    - una llamada a escaparJson(...)
    - un literal que ya acaba en comilla de cierre (  \",\"error\":\"  )

Cualquier otra cosa (un String(int), un true/false, el cierre } de un objeto)
NO es texto, y ahi una coma inicial es correcta y no se avisa.

Ojo con la expresion regular
----------------------------
Dentro del contenido de un literal de C++, la comilla escapada son DOS
caracteres: barra invertida y comilla. El bueno empieza por  \","  y el roto
por  ,\"  . Un patron  ^,"  a secas NO los distingue, y ese fue el falso
negativo de la primera version de este fichero.

Por que sale con codigo de error
--------------------------------
Para que sirva como banco, no solo para mirar: tiene que FALLAR cuando se le
pasa un sketch roto. Por eso hay que probarlo con romper.py, que introduce el
fallo a proposito. Un barrido que siempre dice que todo bien no vigila nada.

Salida: 0 si no encuentra nada, 1 si encuentra algun literal sospechoso,
2 si no puede leer el fichero.
"""

import os
import re
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
RUTA = sys.argv[1] if len(sys.argv) > 1 else os.path.join(AQUI, os.pardir, "ESP32_radio_web.ino")

try:
    texto = open(RUTA, encoding="utf-8").read()
except OSError as e:
    print("no se pudo leer %s: %s" % (RUTA, e))
    sys.exit(2)

lineas = texto.split("\n")

# Literal de C++: "..." con escapes. El grupo 1 es el CONTENIDO (impreso).
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')

# Marca el comienzo de una cadena JSON construida por concatenacion.
COMIENZO = re.compile(r'(json|cuerpo|respuesta)\s*=\s*"')

# Emisores, en el orden en que aparecen, con la linea donde estan. Un literal es
# un emisor de texto si su contenido acaba en comilla.
EMITE = re.compile(r'"((?:[^"\\]|\\.)*)"|(escaparJson)\s*\(')

sospechosos = []

i = 0
while i < len(lineas):
    if not COMIENZO.search(lineas[i]):
        i += 1
        continue

    # Se recoge la frase completa: desde aqui hasta el ';'.
    ini = i
    fin = i
    while fin < len(lineas) and not lineas[fin].rstrip().endswith(";"):
        fin += 1
    if fin >= len(lineas):
        i += 1
        continue

    # Se recorre la frase caracter a caracter en vez de buscar con una regexp
    # suelta, porque hace falta SALTAR los argumentos de las llamadas: si no,
    # los literales que van dentro (  ? "sin audio: reintentando" : ""  ) se
    # cuentan como si fueran parte del JSON y falsean el resultado. Ese fue el
    # segundo falso negativo de este fichero.
    frase = "\n".join(lineas[ini:fin + 1])
    k = 0
    n = len(frase)
    previo_texto = None
    numero_linea = ini + 1

    def saltar_parentesis(txt, pos):
        """Devuelve el indice justo despues del parentesis que cierra el que
        abre en pos. accounta el balanceo y las cadenas."""
        nivel = 0
        while pos < len(txt):
            c = txt[pos]
            if c == '"':
                pos += 1
                while pos < len(txt):
                    if txt[pos] == "\\":
                        pos += 2
                        continue
                    if txt[pos] == '"':
                        break
                    pos += 1
            elif c == "(":
                nivel += 1
            elif c == ")":
                nivel -= 1
                if nivel == 0:
                    return pos + 1
            pos += 1
        return pos

    while k < n:
        c = frase[k]

        if c == '"':
            m = LITERAL.match(frase, k)
            if not m:
                k += 1
                continue
            contenido = m.group(1)
            if previo_texto and re.match(r'^,', contenido):
                sospechosos.append((numero_linea, contenido[:40]))
            previo_texto = contenido.endswith('"')
            # Avanzar por el literal entero, contando saltos de linea.
            numero_linea += frase.count("\n", k, m.end())
            k = m.end()
            continue

        # Llamadas: escaparJson( emite texto, String( no (suele ser numero o
        # booleano). En los dos casos hay que saltar sus argumentos.
        m2 = re.match(r'(escaparJson|String|urlEncode)\s*\(', frase[k:])
        if m2 and (k == 0 or not (frase[k - 1].isalnum() or frase[k - 1] == "_")):
            nombre = m2.group(1)
            fin_llamada = saltar_parentesis(frase, k + m2.end() - 1)
            previo_texto = (nombre != "String")
            numero_linea += frase.count("\n", k, fin_llamada)
            k = fin_llamada
            continue

        if c == "\n":
            numero_linea += 1
        k += 1

    i = fin + 1

print("Barrido de %s" % RUTA)
print("Literales que abren un campo con una coma sin cerrar el valor anterior:")
if sospechosos:
    for n, cont in sospechosos:
        print("  linea %-5d  ,%s" % (n, cont))
    print()
    print("FALLO: %d literal(es) sospechoso(s)." % len(sospechosos))
    sys.exit(1)

print("  ninguno")
print()
print("OK: ningun literal de JSON deja un valor de texto sin cerrar.")
sys.exit(0)
