"""Reintroduce el bug en una COPIA del sketch para comprobar que el banco de
pruebas lo detecta. Nunca toca el fichero real del proyecto.

    ./romper.py [ruta/al/ESP32_radio_web.ino]

Por que existe: un banco de pruebas que nunca ha fallado no prueba nada. Puede
estar vigilando de verdad, o puede haberse quedado pasivo por un cambio en la
expresion que extrae, y en ese caso daria verde con el firmware roto. La unica
forma de saber cual de las dos cosas es es romper el firmware a proposito y
comprobar que el banco se da cuenta.

Deja la copia en ./roto.ino. La ejecuta correr.sh al final, en modo contrario.
"""

import os
import shutil
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
ORIGEN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(AQUI, os.pardir, "ESP32_radio_web.ino")
ORIGEN = os.path.abspath(ORIGEN)
COPIA = os.path.join(AQUI, "roto.ino")

# El bug era que al literal que abre el campo "meta" le faltaba la comilla
# escapada que CIERRA el valor de "error". Sin ella la concatenacion produce
#   "radioOff":false,"error":","meta":{"titulo":...
# con el valor de "error" sin cerrar. Un solo caracter de diferencia.
CORRECTA = '      "\\",\\"meta\\":{\\"titulo\\":\\"" + escaparJson(String(meta.titulo)) +'
ROTA = '      ",\\"meta\\":{\\"titulo\\":\\"" + escaparJson(String(meta.titulo)) +'

# Comprobacion previa: el sketch tiene que estar en el estado bueno. Si ya
# estuviera roto, este script no serviria para probar nada.
texto = open(ORIGEN, encoding="utf-8").read()

if CORRECTA not in texto:
    print("AVISO: no encuentro la linea correcta en %s." % ORIGEN)
    print("       Puede que el sketch ya este roto, o que la linea haya cambiado.")
    print("       Si es lo segundo, actualiza CORRECTA y ROTA en este fichero.")
    sys.exit(2)

if texto.count(CORRECTA) != 1:
    print("AVISO: la linea correcta aparece %d veces, no una."
          % texto.count(CORRECTA))
    print("       No sigo, porque no sabria cual estoy rompiendo.")
    sys.exit(2)

# Se rompe la CORRECTA y se deja la ROTA. Al reves de los nombres que tenia
# antes, que estaban cambiados y solo-compensaban por casualidad.
roto = texto.replace(CORRECTA, ROTA, 1)
open(COPIA, "w", encoding="utf-8").write(roto)

# Numero de linea real de la linea correcta en el sketch de origen. Se calcula y se
# imprime en vez de escribirlo a mano en correr.sh: asi, anadir o quitar lineas del
# firmware (por ejemplo, al documentar los botones nuevos) no invalida el paso 4, que
# es justamente el que comprueba que el banco sigue vigilando de verdad. Si el numero
# estuviera fijo a mano, bastaria con tocar una linea de comentario mas arriba para
# que el banco acabase exigiendo la linea equivocada.
linea_correcta = texto[: texto.index(CORRECTA)].count("\n") + 1

print("copia con el bug reintroducido: %s" % COPIA)
print("  origen:  %s" % ORIGEN)
print("  linea correcta: %d" % linea_correcta)
print("  diferencia: se ha quitado 1 caracter (una comilla escapada)")
