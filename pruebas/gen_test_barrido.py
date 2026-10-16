"""Extrae del .ino la funcion avanzarEmisoraCircular (y el indiceValido del que
se sirve) y genera un .cpp autocontenido que comprueba el barrido circular.

Motivo: el barrido es el requisito mas facil de romper sin que se note. Con
ocho emisoras funciona casi cualquier formula; el fallo aparece al cambiar el
tamano de la lista (importar un .m3u o borrar una emisora) o al ir hacia atras,
que es donde el modulo de C++ se lleva mal con los negativos. Reproducirlo a
mano en Python seria volver a escribir la formula, y entonces el test y el
firmware podrian equivocarse de la misma manera. Aqui se compila el codigo real.
"""

import sys

SKETCH = sys.argv[1]
OUT = sys.argv[2]

src = open(SKETCH, encoding="utf-8").read()
lineas = src.split("\n")


def bloque(primera_linea, desde, hasta):
    """Copia desde `desde` hasta la linea `hasta` (o la llave de cierre)."""
    i = next(k for k, l in enumerate(lineas) if primera_linea in l)
    if hasta == "}":
        j = next(k for k in range(i + 1, len(lineas)) if lineas[k].rstrip() == "}")
    else:
        j = next(k for k in range(i, len(lineas)) if hasta in lineas[k])
    cuerpo = "\n".join(lineas[i:j + 1])
    return cuerpo[cuerpo.index(desde):]


# Las dos funciones, tal cual estan en el firmware. Si alguna desaparece o
# cambia de forma, la extraccion falla y el banco lo dice: no se puede estar
# comprobando una copia que ya no es la del sketch.
#
# indiceValido esta escrita en una sola linea y sin llave de cierre propia, asi
# que se copia la linea entera. Si algun dia se parte en varias lineas, lo que
# se copie no compilara y el paso 5 fallara: se entera quien la cambie.
i = next(k for k, l in enumerate(lineas) if "bool indiceValido(int i)" in l)
indice = lineas[i].strip()
if "return" not in indice:
    raise SystemExit("no se ha podido extraer indiceValido: revisa su forma en el sketch")

barrido = bloque("int avanzarEmisoraCircular(int paso) {", "int avanzarEmisoraCircular", "}")
if "return" not in barrido or "listaEmisoras" not in barrido:
    raise SystemExit("no se ha podido extraer avanzarEmisoraCircular: revisa su forma en el sketch")

plantilla = r'''// Generado por gen_test_barrido.py -- no editar a mano.
// Compila la funcion de barrido del sketch real y la somete a casos limite.
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

// --- stand-in minimo de Arduino --------------------------------------------
// El barrido no usa las cadenas de Emisora (solo el tamano de la lista), asi
// que basta con un tipo con el mismo nombre.
struct Emisora {};
static std::vector<Emisora> listaEmisoras;
static int emisoraActual = 0;

// Serial.printf se traga los avisos sin imprimirlos: aqui solo interesa que la
// aritmetica devuelva el indice correcto.
struct SerialClass {
  int printf(const char*, ...) { return 0; }
};
static SerialClass Serial;

%(indice)s

%(barrido)s

// --- comprobaciones ---------------------------------------------------------
static int fallos = 0;

static void esperar(const char* que, int obtenido, int esperado) {
  if (obtenido != esperado) {
    printf("  FALLO  %-52s dio %d, se esperaba %d\n", que, obtenido, esperado);
    fallos++;
  } else {
    printf("  ok     %-52s %d\n", que, obtenido);
  }
}

static void conLista(int total, int actual) {
  listaEmisoras.assign(total, Emisora());
  emisoraActual = actual;
}

int main() {
  printf("=== casos fijos ===\n");

  conLista(0, 0);
  esperar("lista vacia, +1  -> -1", avanzarEmisoraCircular(1), -1);
  esperar("lista vacia, -1  -> -1", avanzarEmisoraCircular(-1), -1);

  conLista(1, 0);
  esperar("una sola emisora, +1 -> 0", avanzarEmisoraCircular(1), 0);
  esperar("una sola emisora, -1 -> 0", avanzarEmisoraCircular(-1), 0);

  conLista(5, 4);
  esperar("5 emisoras, en la ultima, +1 -> 0", avanzarEmisoraCircular(1), 0);
  conLista(5, 0);
  esperar("5 emisoras, en la primera, -1 -> 4", avanzarEmisoraCircular(-1), 4);

  conLista(8, 7);
  esperar("8 emisoras, en la ultima, +1 -> 0", avanzarEmisoraCircular(1), 0);
  conLista(8, 0);
  esperar("8 emisoras, en la primera, -1 -> 7", avanzarEmisoraCircular(-1), 7);

  conLista(200, 199);
  esperar("200 emisoras, en la ultima, +1 -> 0", avanzarEmisoraCircular(1), 0);
  conLista(200, 0);
  esperar("200 emisoras, en la primera, -1 -> 199", avanzarEmisoraCircular(-1), 199);

  conLista(5, 1);
  esperar("paso mayor que la lista (+7) -> 3", avanzarEmisoraCircular(7), 3);
  esperar("paso negativo grande (-7) -> 4", avanzarEmisoraCircular(-7), 4);

  printf("\n=== la lista cambia por debajo (importar o borrar) ===\n");
  // Diez emisoras con la nº 8 en uso; llega un .m3u nuevo de 3 y el indice
  // guardado (7) se queda fuera de rango. El barrido debe partir de la primera.
  listaEmisoras.assign(10, Emisora());
  emisoraActual = 7;
  listaEmisoras.assign(3, Emisora());          // la lista encoge mientras tanto
  int nuevo = avanzarEmisoraCircular(1);
  esperar("indice 7 sobre una lista de 3, +1 -> 1", nuevo, 1);
  emisoraActual = nuevo;                       // como hace el llamador
  esperar("y el siguiente paso sigue la cuenta -> 2", avanzarEmisoraCircular(1), 2);
  emisoraActual = 2;
  esperar("y hacia atras -> 1", avanzarEmisoraCircular(-1), 1);

  // Indice negativo (no deberia ocurrir, pero el modulo tiene que aguantarlo).
  conLista(4, -1);
  esperar("indice -1 sobre 4 emisoras, +1 -> 1", avanzarEmisoraCircular(1), 1);

  printf("\n=== la vuelta entera cierra el circulo ===\n");
  int tamanos[] = {1, 2, 3, 8, 200};
  for (int t = 0; t < 5; t++) {
    int total = tamanos[t];
    // Hacia delante: `total` pasos deben devolver a la primera, sin salirse.
    conLista(total, 0);
    bool fuera = false;
    for (int i = 0; i < total; i++) {
      int n = avanzarEmisoraCircular(1);
      if (n < 0 || n >= total) { fuera = true; break; }
      emisoraActual = n;
    }
    char etiqueta[80];
    snprintf(etiqueta, sizeof(etiqueta), "%d emisoras: %d pasos hacia delante vuelven al inicio", total, total);
    if (fuera)
      esperar(etiqueta, -1, 0);
    else
      esperar(etiqueta, emisoraActual, 0);
    // Hacia atras: lo mismo en el otro sentido.
    conLista(total, 0);
    fuera = false;
    for (int i = 0; i < total; i++) {
      int n = avanzarEmisoraCircular(-1);
      if (n < 0 || n >= total) { fuera = true; break; }
      emisoraActual = n;
    }
    snprintf(etiqueta, sizeof(etiqueta), "%d emisoras: %d pasos hacia atras vuelven al inicio", total, total);
    if (fuera)
      esperar(etiqueta, -1, 0);
    else
      esperar(etiqueta, emisoraActual, 0);
  }

  printf("\n");
  if (fallos == 0) {
    printf("barrido circular: todas las comprobaciones pasan\n");
    return 0;
  }
  printf("barrido circular: %d fallo(s)\n", fallos);
  return 1;
}
'''

plantilla = (plantilla.replace("%(indice)s", indice)
                      .replace("%(barrido)s", barrido))
open(OUT, "w", encoding="utf-8").write(plantilla)

print("indiceValido extraida (%d lineas)" % len(indice.split("\n")))
print("avanzarEmisoraCircular extraida (%d lineas)" % len(barrido.split("\n")))
print("generado:", OUT)
