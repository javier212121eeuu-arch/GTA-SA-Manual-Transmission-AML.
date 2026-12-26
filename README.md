# GTA-SA-Manual-Transmission-AML

Mod experimental de transmisión manual secuencial para GTA San Andreas Android mediante AML / AML-PSDK.

## Funciones en desarrollo

- Cinco marchas hacia adelante, limitadas al número de marchas nativas del vehículo.
- Punto muerto (N).
- Reversa (R), disponible únicamente a velocidad casi cero.
- HUD táctil vertical: botón `+`, indicador de marcha y botón `-`.
- HUD visible solo cuando el jugador conduce un automóvil.
- Posición y tamaño ajustables desde el modo de edición y guardados en configuración.
- Recorte breve de par durante el cambio.
- Integración en progreso con el cálculo nativo de aceleración de la transmisión GTA.

## Controles del HUD

- Toque en `+`: subir una marcha.
- Toque en `-`: bajar una marcha.
- Mantener pulsado el indicador central durante medio segundo: entrar en modo de edición.
- En edición, arrastrar el conjunto para moverlo.
- En edición, tocar `+` para aumentar el tamaño y `-` para reducirlo.
- Tocar el indicador central para salir del modo de edición.

La configuración se guarda en `configs/ManualTransmission/config.ini` dentro de la ruta de configuración de AML.

## Plataforma objetivo

- GTA San Andreas Android 2.10 ARM64 (arm64-v8a).
- Android Mod Loader (AML).
- AML-PSDK y cabeceras de AML.
- C++17 y Android NDK.

## Arquitectura

- `src/main.cpp`: plugin AML, HUD, entrada táctil e integración del hook de transmisión.
- `src/Transmission.h` y `src/Transmission.cpp`: estado de la caja, secuencia y bloqueo de reversa.
- `tests/transmission_tests.cpp`: pruebas automáticas de la lógica independiente.
- `Android.mk`, `Application.mk`: compilación ARM64 con NDK.
- `.github/workflows/build-android.yml`: pruebas y compilación automática.

## Estado y validación

La lógica independiente de la caja ya cuenta con pruebas automáticas. La primera biblioteca ARM64 se compiló correctamente. La integración del HUD y del hook nativo está en validación de compilación y requiere prueba dentro del juego.

No se considera funcional hasta comprobar en el teléfono que los controles responden, que la caja modifica la aceleración del automóvil correcto y que no afecta a vehículos NPC ni provoca cierres.

El audio personalizado se incorporará después de validar la transmisión.
