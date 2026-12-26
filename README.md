# GTA-SA-Manual-Transmission-AML

Mod experimental de transmisión manual secuencial para GTA San Andreas Android mediante AML / AML-PSDK.

## Objetivo

- Cinco marchas hacia adelante: 1, 2, 3, 4 y 5.
- Punto muerto (N).
- Reversa (R), protegida para impedir su selección mientras el vehículo se mueve.
- Controles táctiles verticales: subir (+), indicador central y bajar (-).
- Tamaño y posición del HUD configurables y persistentes.
- Simulación de relación de marcha, RPM, aceleración y retención.
- Audio de motor por estados, que se incorporará después de validar la transmisión.

## Plataforma objetivo

- GTA San Andreas Android 2.10 ARM64 (arm64-v8a).
- Android Mod Loader (AML).
- AML-PSDK y cabeceras de AML.
- C++17 y Android NDK.

## Estado del desarrollo

Este repositorio comienza como una base limpia. La estructura y la lógica independiente de la caja se preparan antes de conectar controles del juego. No se considera funcional hasta compilar y superar pruebas dentro del juego.

## Etapas

1. Núcleo de caja secuencial y reglas de seguridad.
2. Integración con el estado real del vehículo y el acelerador.
3. HUD táctil (+ / marcha / -), detección de pulsación y guardado de ajustes.
4. Relación marcha-RPM-par, limitador y retención.
5. Audio, mezcla y transiciones.
6. Pruebas en GTA SA Android.

## Estructura

- `src/main.cpp`: entrada del plugin AML e integración con el juego.
- `src/Transmission.h`: estado y reglas de la caja manual.
- `src/Transmission.cpp`: lógica de cambios y cálculo de transmisión.
- `tests/transmission_tests.cpp`: pruebas del núcleo independiente.
- `Android.mk`, `Application.mk`: compilación ARM64 con NDK.
- `.github/workflows/build-android.yml`: compilación automática.

## Seguridad de cambios

La reversa no debe entrar si la velocidad absoluta supera el umbral configurado. Cada pulsación táctil debe producir como máximo un cambio, incluso si el dedo permanece sobre el botón.

La lógica del juego (velocidad, acelerador, RPM y audio) se conectará después de verificar las APIs exactas disponibles en AML-PSDK. No se usarán offsets inventados ni funciones de CLEO mezcladas con el plugin nativo.
