#!/usr/bin/env bash
# Banco de pruebas del proyecto de la radio.
#
#   ./correr.sh
#
# Devuelve 0 solo si TODO ha ido bien. Cualquier fallo lo detiene y devuelve 1,
# con lo que se puede usar tal cual en un git hook o en un pipeline.
#
# Que se comprueba, y por que en ese orden
# ---------------------------------------
# 1. El JSON de /status, compilandolo de verdad. Se extrae la expresion que hay
#    en el sketch y se compila con g++ en el host. Reimplementarla en Python fue
#    justamente lo que fallo al diagnosticar el bug de la comilla: la comilla de
#    apertura de un literal de C++ es delimitador, no contenido, y al copiarla a
#    mano desaparecia. Aqui decide el compilador real.
#
# 2. El JavaScript de la web, tal cual viaja en la respuesta del dispositivo.
#    Se saca el <script> del propio sketch: si se probara una copia aparte,
#    podria dar verde con la web rota.
#
# 3. Barrido de las demas rutas que construyen JSON. El bug de /status era un
#    patron, no un descuido puntual, asi que se busca en todas.
#
# 4. La prueba de que la prueba funciona. Se rompe el firmware a proposito y se
#    comprueba que el paso 3 lo detecta. Sin esto, un banco que nunca ha fallado
#    no distingue entre "todo bien" y "estoy mirando donde no toca".
#
# 5. El barrido circular de emisoras, que es lo que hacen los pulsadores y la
#    ruta /cambiar. Tambien se compila el codigo real (no una copia en otro
#    lenguaje) porque el fallo tipico solo aparece al cambiar el tamano de la
#    lista o al ir hacia atras, que es justo lo que no se ve en una prueba de
#    "con ocho emisoras funciona".
#
# 6. Que el texto del repo este en castellano y no tenga letras de alfabetos
#    que no tocan. Ha pasado tres veces en el proyecto (un ideograma chino en el
#    README, otro en un mensaje, y un hangul coreano en este mismo fichero), y
#    se colaba al escribir: es un fallo de tecleo, no un fallo de logica, asi que
#    solo lo pilla alguien que lo mire.
#
# Requisitos: python3, g++, node. No hace falta la placa ni arduino-cli.

set -u

AQUI="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SKETCH="$(cd "$AQUI/.." && pwd)/ESP32_radio_web.ino"

ROJO=""; VERDE=""; GRIS=""; FIN=""
if [ -t 1 ]; then
    ROJO=$(printf '\033[31m'); VERDE=$(printf '\033[32m')
    GRIS=$(printf '\033[2m');  FIN=$(printf '\033[0m')
fi

fallos=0

# paso <numero> <titulo>; ejecuta lo que le sigue y anota el resultado
paso() {
    echo
    echo "=============================================================="
    echo " $1  $2"
    echo "=============================================================="
}

# error <mensaje>  -- anota un fallo y detiene
error() {
    echo
    echo "${ROJO}FALLO: $1${FIN}"
    fallos=$((fallos + 1))
    exit 1
}

# ------------------------------------------------------- comprobaciones previas
for prog in python3 g++ node; do
    command -v "$prog" >/dev/null 2>&1 || error "falta el programa $prog"
done
[ -f "$SKETCH" ] || error "no encuentro el sketch en $SKETCH"
cd "$AQUI" || error "no se pudo entrar en $AQUI"

echo "Sketch bajo prueba: $SKETCH"

# ------------------------------------------------- 1. JSON de /status, en C++ real
paso 1 "JSON de /status, compilado de verdad"

python3 gen_test_status.py "$SKETCH" test_status.cpp > /dev/null \
    || error "no se pudo extraer la expresion de /status del sketch"

g++ -O0 -Wall -o test_status test_status.cpp \
    || error "el .cpp extraido no compila; puede que la expresion este rota"

echo "${GRIS}compilado.${FIN}"
python3 validar_status.py test_status || error "el JSON de /status no supera las comprobaciones"

# ------------------------------------------------- 2. JavaScript de la web
paso 2 "JavaScript de la web, tal como viaja en la respuesta"

python3 extract.py "$SKETCH" final.js || error "no se pudo extraer el <script> del sketch"
node test_web.js final.js || error "el JavaScript de la web no supera las comprobaciones"

# ------------------------------------------------- 3. barrido del resto de rutas
paso 3 "Barrido del resto de rutas que construyen JSON"

python3 barrer.py "$SKETCH" || error "el barrido encontro literales sospechosos en el sketch real"

# ------------------------------------------------- 4. la prueba de la prueba
paso 4 "Comprobar que el barrido detecta el fallo (rompiendo el sketch)"

# La linea correcta se la pide a romper.py, que la calcula sobre el sketch real. Asi el
# paso 4 no depende de que nadie actualice un numero de linea a mano cada vez que el
# firmware crece: si el numero fuera fijo, bastaria con anadir una linea de comentario
# antes para que el banco exigiera una linea que ya no es la del fallo.
python3 romper.py "$SKETCH" > /tmp/romper.txt 2>&1 \
    || { cat /tmp/romper.txt; echo; \
         error "romper.py no pudo introducir el bug; puede que la linea del sketch haya cambiado"; }

LINEA_ESPERADA=$(sed -n 's/^  linea correcta: \([0-9]*\).*/\1/p' /tmp/romper.txt)
if [ -z "$LINEA_ESPERADA" ]; then
    cat /tmp/romper.txt
    echo
    error "romper.py no ha informado de la linea correcta: no se puede comprobar el paso 4."
fi

# Aqui el fallo del barrido es lo que QUEREMOS. Se invierte el resultado:
python3 barrer.py roto.ino > /tmp/barrer_roto.txt 2>&1
codigo=$?
if [ "$codigo" -eq 0 ]; then
    cat /tmp/barrer_roto.txt
    echo
    error "el barrido dio BIEN con el firmware roto: no esta vigilando de verdad. Un banco que nunca falla no comprueba nada."
fi

if ! grep -q "linea $LINEA_ESPERADA" /tmp/barrer_roto.txt; then
    cat /tmp/barrer_roto.txt
    echo
    error "el barrido detecto el fallo pero no senalo la linea $LINEA_ESPERADA, que es la correcta."
fi
echo "${GRIS}detectado, y en la linea correcta.${FIN}"

# ------------------------------------------------- 5. barrido circular de emisoras
paso 5 "Barrido circular de emisoras (pulsadores y /cambiar)"

python3 gen_test_barrido.py "$SKETCH" test_barrido.cpp > /dev/null \
    || error "no se pudo extraer avanzarEmisoraCircular del sketch"

g++ -O0 -std=c++17 -Wall -o test_barrido test_barrido.cpp \
    || error "el .cpp del barrido no compila; puede que la funcion haya cambiado de forma"

# Se ejecuta el binario real: devuelve 1 en cuanto una comprobacion no cuadra.
./test_barrido || error "el barrido circular no supera las comprobaciones"

# ------------------------------------- 6. letras de alfabetos que no son el nuestro
paso 6 "Letras extranjeras coladas por error (cirilico, chino, coreano...)"

# Sin argumentos: el propio script saca la lista de ficheros de git, asi que
# comprueba README y todo lo que este versionado, no solo el sketch.
python3 barrer_caracteres_raros.py \
    || error "han aparecido letras de otro alfabeto: mira el fichero y la linea que dice"

# ------------------------------------------------------------- resumen
echo
echo "=============================================================="
if [ "$fallos" -eq 0 ]; then
    echo "${VERDE}TODO CORRECTO.${FIN} Los seis pasos han pasado, incluidos"
    echo "el cuarto, que rompe el firmware a proposito para comprobar que los"
    echo "demas se enteran, y el quinto, que ejercita el barrido circular con"
    echo "listas de distinto tamano y hacia los dos sentidos."
else
    echo "${ROJO}$fallos fallo(s).${FIN}"
fi
echo "=============================================================="
exit "$fallos"
