# Historial de cambios

El formato sigue [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/)
y el [versionado semántico](https://semver.org/lang/es/).

## [1.0.0] - 2026-10-16

### Añadido

- Versión inicial pública del firmware: radio por internet sobre ESP32-S3, con
  interfaz web, configuración por portal cautivo, gestión de emisoras (alta,
  borrado, import/export `.m3u`), noticias, alarmas y temporizador de sueño.
- Perfil de compilación reproducible `estable` en `sketch.yaml` (arduino-cli).
- Banco de pruebas del firmware en `pruebas/` (seis comprobaciones).
- Integración continua para comprobar que el sketch compila en cada push.
