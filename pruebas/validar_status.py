"""Valida el JSON que produce la expresion REAL de /status, ya compilada en C++.

    ./validar_status.py [ruta/al/ejecutable]

Se compila antes con gen_test_status.py, que saca la expresion del sketch y la
convierte en un .cpp autocontenido. Aqui no se reimplementa nada: lo que se
comprueba es el texto que emite el firmware de verdad.

Antes de verificar nada, mira lo que genera el codigo de VERDAD: si esta roto,
el fallo de las comprobaciones siguientes es informacion, no ruido.

El ejecutable se busca junto a este script, no en el directorio de trabajo, para
que se pueda lanzar desde cualquier sitio.
"""

import json, os, subprocess, sys

AQUI = os.path.dirname(os.path.abspath(__file__))
PROGRAMA = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(AQUI, "test_status")

if not os.path.exists(PROGRAMA):
    print("No existe el ejecutable %s" % PROGRAMA)
    print("Generalo antes:  python3 gen_test_status.py ../ESP32_radio_web.ino test_status.cpp")
    print("                 g++ -o test_status test_status.cpp")
    sys.exit(2)

CASOS = {
    0: "real-jazz-lounge",
    1: "apagada",
    2: "sin-audio",
    3: "adversarial",
    4: "sin-sincronizar-temporizador-caducado",
    5: "sincronizado-temporizador-caducado",
    6: "encendida-sin-hora",
}

# Comprobaciones que solo aplican a un caso concreto: (modo, clave, valor esperado).
#
# Los modos 4 y 5 son el mismo instante de corte, ya vencido, y lo unico que cambia es si
# la hora esta sincronizada o no. Es la comprobacion del arreglo del punto 4 (ver el
# bloque horaNtpSincronizada del sketch): con la hora sincronizada el temporizador esta
# cumplido y quedan 0 minutos; sin sincronizar, /status no puede saber nada y dice el
# valor configurado. Si los dos devolvieran lo mismo, la bandera no se estaria mirando.
ESPERADOS = {
    4: {"dormir": 5, "dormirSet": 5, "horaOk": False},
    5: {"dormir": 0, "dormirSet": 5, "horaOk": True},
    # El caso 6 (radio encendida sin hora) es el que pinta el aviso de la web. Se fija
    # radioOff a false a proposito para anclar que "horaOk" NO depende de si la radio
    # esta sonando: sin hora lo que falla son las alarmas y las noticias, y con la radio
    # apagada es justo cuando mas molesta no saber si la alarma sonara.
    6: {"horaOk": False, "radioOff": False},
}

fallos = 0
json_por_modo = {}
for modo, nombre in CASOS.items():
    salida = subprocess.run([PROGRAMA, str(modo)], capture_output=True, text=True)
    if salida.returncode != 0:
        print("[FALLO] %s: el ejecutable termino con %d" % (nombre, salida.returncode))
        fallos += 1
        continue
    # linea 1 = etiqueta, linea 2 = el JSON, resto = vacio
    crudo = salida.stdout.split("\n")[1]
    print("--- %s (%d bytes) ---" % (nombre, len(crudo)))
    print(crudo)
    try:
        d = json.loads(crudo)
    except Exception as e:
        print("  [FALLO] JSON INVALIDO: %s" % e)
        fallos += 1
        continue
    json_por_modo[modo] = d

    # Invariantes de estructura, comunes a todos los casos.
    for clave in ("emisora", "indice", "volumen", "noticias", "alarmaLv", "alarmaSd",
                  "hlv", "mlv", "hfinde", "mfinde", "dormir", "dormirSet",
                  "radioOff", "horaOk", "error", "meta"):
        if clave not in d:
            print("  [FALLO] falta la clave %r" % clave)
            fallos += 1
    for clave in ("titulo", "nombreIcy", "descripcion", "genero", "urlIcy", "bitrate"):
        if clave not in d["meta"]:
            print("  [FALLO] falta meta.%s" % clave)
            fallos += 1
    if not isinstance(d["meta"], dict):
        print("  [FALLO] meta no es un objeto")
        fallos += 1
    print("  [ok] JSON valido, %d claves de primer nivel, meta con %d"
          % (len(d), len(d["meta"])))
    print()

# Valores concretos esperados en los casos que los tienen.
for modo, esperado in sorted(ESPERADOS.items()):
    d = json_por_modo.get(modo)
    if d is None:
        continue
    for clave, valor in sorted(esperado.items()):
        if d.get(clave) != valor:
            print("  [FALLO] %s: %s deberia ser %r y sale %r"
                  % (CASOS[modo], clave, valor, d.get(clave)))
            fallos += 1
        else:
            print("  [ok] %s: %s = %r" % (CASOS[modo], clave, valor))

if 4 in json_por_modo and 5 in json_por_modo:
    if json_por_modo[4]["dormir"] == json_por_modo[5]["dormir"]:
        print("  [FALLO] con y sin hora sincronizada sale el mismo 'dormir': "
              "la bandera no se esta mirando")
        fallos += 1
    else:
        print("  [ok] la bandera de sincronizacion cambia el resultado: sin ella %r, "
              "con ella %r" % (json_por_modo[4]["dormir"], json_por_modo[5]["dormir"]))

    # Y lo mismo para "horaOk", que es lo que la web mira para enseñar su aviso. Si los
    # dos modos dieran el mismo valor, el campo seria una constante y el aviso de la web
    # no apareceria nunca (o apareceria siempre).
    if json_por_modo[4].get("horaOk") == json_por_modo[5].get("horaOk"):
        print("  [FALLO] 'horaOk' sale igual con y sin sincronizar: la web no "
              "podria avisar de que no hay hora")
        fallos += 1
    else:
        print("  [ok] 'horaOk' distingue las dos situaciones: sin sincronizar %r, "
              "sincronizado %r" % (json_por_modo[4].get("horaOk"),
                                    json_por_modo[5].get("horaOk")))

print()
print("casos: %d   fallos: %d" % (len(CASOS), fallos))
sys.exit(1 if fallos else 0)
