#!/usr/bin/env python3
"""Busca caracteres de alfabetos que no tienen nada que ver en un proyecto en
espanol (chino, coreano, japones, cirilico, arabe, devanagari...).

No se busca "no-ASCII" porque el proyecto usa tildes, degrees, raices y emojis a
proposito. Se buscan bloques concretos que solo salen por un fallo de tecleo.

    uso: barrer_caracteres_raros.py [fichero ...]
"""
import os
import subprocess
import sys
import unicodedata

# (nombre, primer punto, ultimo punto) en la tabla Unicode.
BLOQUES = [
    ("cirilico",          0x0400, 0x04FF),
    ("armenio",           0x0530, 0x058F),
    ("hebreo",            0x0590, 0x05FF),
    ("arabe",             0x0600, 0x06FF),
    ("devanagari",        0x0900, 0x0DFF),
    ("tamil",             0x0B80, 0x0BFF),
    ("telesing",          0x0B80, 0x0BFF),
    ("tailandes",         0x0E00, 0x0E7F),
    ("japones kana",      0x3040, 0x30FF),
    ("japones hangul",    0x3130, 0x318F),
    ("chino ext A",       0x3400, 0x4DBF),
    ("chino unificado",   0x4E00, 0x9FFF),
    ("coreano hangul",    0xAC00, 0xD7AF),
    ("coreano jamo",      0x1100, 0x11FF),
    ("chino compat",      0xF900, 0xFAFF),
    ("chino ext B",       0x20000, 0x2FA1F),
]


def sospechoso(c):
    for nombre, ini, fin in BLOQUES:
        if ini <= ord(c) <= fin:
            return nombre
    return None


if len(sys.argv) > 1:
    ficheros = sys.argv[1:]
else:
    # Ojo: git ls-files, desde un subdirectorio, solo lista ESE subdirectorio. Sin
    # --show-toplevel, corrido desde pruebas/, se pasaria por alto el README,
    # que es justo donde mas se cuela esto. Por eso se sube a la raiz.
    RAIZ = subprocess.run(["git", "rev-parse", "--show-toplevel"],
                          capture_output=True, text=True).stdout.strip()
    if not RAIZ:
        print("no se ha podido localizar la raiz del repositorio; "
              "pasa los ficheros a revisar a mano")
        sys.exit(2)
    ficheros = subprocess.run(["git", "-C", RAIZ, "ls-files"],
                              capture_output=True, text=True).stdout.split()
    ficheros = [os.path.join(RAIZ, f) for f in ficheros]

n_texto = 0
n_binario = 0
encontrados = []
for f in ficheros:
    try:
        texto = open(f, encoding="utf-8").read()
    except UnicodeDecodeError:
        n_binario += 1
        continue
    except (IsADirectoryError, FileNotFoundError):
        continue
    n_texto += 1
    for n, linea in enumerate(texto.split("\n"), 1):
        for c in linea:
            nombre = sospechoso(c)
            if nombre:
                encontrados.append((f, n, c, nombre, linea.strip()[:72]))

print("%d ficheros de texto revisados, %d binarios omitidos."
      % (n_texto, n_binario))
if not encontrados:
    print("Ningun caracter de alfabeto extranjero. Todo el texto es el que debe ser.")
else:
    print("%d linea(s) con caracteres sospechosos:\n" % len(encontrados))
    for f, n, c, nombre, txt in encontrados:
        print("  %s:%d  U+%04X  %s" % (f, n, ord(c), nombre))
        print("      %s" % txt)
sys.exit(1 if encontrados else 0)