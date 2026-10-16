# Cómo colaborar

¡Gracias por el interés! Este proyecto es software y hardware libre (licencia
MIT) y las aportaciones son bienvenidas: informes de fallos, mejoras en la
documentación, correcciones de código o nuevas ideas.

## Antes de empezar

- Lee el [`README.md`](./README.md): contiene el manual completo (hardware,
  configuración, compilación y arquitectura del firmware).
- Revisa los *issues* abiertos por si tu asunto ya está tratado.

## Informar de un fallo

Abre una *issue* con la plantilla de **informe de fallo** e incluye:

- Qué hacías, qué esperabas y qué ocurrió.
- Versión del núcleo ESP32 y de las bibliotecas (README §3).
- Salida del puerto serie (115200 baudios) si el fallo deja rastro en el log.

## Proponer un cambio

1. Haz un *fork* del repositorio y trabaja en una rama con un nombre corto y
   descriptivo.
2. Compila y pasa el banco de pruebas (abajo) antes de enviar el *pull request*.
3. Abre el *pull request* explicando el qué y el porqué. Si toca varios asuntos,
   mejor en *pull requests* separados.

## Compilar y probar

Sigue el README:

- Compilar con arduino-cli o con Arduino IDE: §10.
- Perfil de versiones fijadas (recomendado para reproducir):
  `arduino-cli compile --profile estable ESP32_radio_web`
- Banco de pruebas del firmware (necesita `python3`, `g++` y `node`, no la placa):

  ```bash
  cd pruebas
  ./correr.sh
  ```

  Los seis pasos deben pasar. El paso 4 rompe el firmware a propósito para
  comprobar que el banco detecta el fallo: es lo esperado.

## Estilo y convenciones

- Comentarios, documentación y mensajes en **castellano**.
- Respeta la **invariante de encendido** descrita en la cabecera del `.ino`: una
  radio apagada solo se enciende por acción explícita del usuario o de la alarma.
- Al tocar el HTML embebido, cuidado con la trampa de *ctags*: no escribas
  `function nombre() {` en el JavaScript (README §11).
- Mantén las líneas del `.ino` y del README legibles; si añades código en línea
  largo, comprueba que no rompe el documento.

## Licencia de las aportaciones

Al enviar un *pull request* aceptas que tu contribución se publique bajo la
misma licencia del proyecto, **MIT** (ver [`LICENSE`](./LICENSE)).
