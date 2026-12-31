# nxx client (version 0.1)

Para Minecraft Bedrock en Windows 10/11 de 64 bits.

## Compilar en tu PC
1. Instala Visual Studio Community con "Desarrollo para el escritorio con C++".
2. Abre "Developer PowerShell" en esta carpeta y ejecuta:

       cmake -B build -A x64
       cmake --build build --config Release

3. El resultado queda en `build\Release`.

## Compilar sin instalar nada (GitHub)
Sube esta carpeta a un repositorio, incluida `.github`. En la pestana Actions,
abre la ejecucion "build" y descarga el archivo `nxx`.

## Usar
1. Deja `nxxLauncher.exe` y `nxx.dll` en la misma carpeta.
2. Abre el launcher y pulsa JUGAR.
3. En el juego: pausa con Esc y pulsa Shift derecho para abrir el menu.

## Incluye
Keystrokes, CPS, reloj, fecha, sesion, cronometro (F6 inicia/pausa, F7 reinicia),
RAM, CPU, bateria, mira en cruz o punto, zoom (mantener C) y guardado de ajustes.

## Aun no incluye
FPS, fullbright ni distancia tipo Distant Horizons: requieren
engancharse al motor del juego.

El antivirus puede alertar por la inyeccion de la DLL.
