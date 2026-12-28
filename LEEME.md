# Twin Clean: ampli estilo Twin Reverb + 5 pedales

Cadena: Overdrive > Distortion > Ampli + gabinete > Chorus > Delay > Reverb

## Compilar sin instalar nada (GitHub)
1. Crea un repositorio en github.com y sube todo el contenido de esta carpeta.
   La carpeta `.github` está oculta: si no se sube, crea en la web el archivo
   `.github/workflows/build.yml` y pega su contenido.
2. En la pestaña Actions, espera a que termine "Compilar plugin".
3. Descarga TwinClean-Windows o TwinClean-macOS.

## Compilar en tu computadora
Instala CMake, Git y Visual Studio (C++) o Xcode, y ejecuta:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

## Instalar
Copia `Twin Clean.vst3` a:
- Windows: C:\Program Files\Common Files\VST3
- Mac: /Library/Audio/Plug-Ins/VST3

En Ableton: Preferencias > Plug-Ins > activa VST3 y pulsa Rescan.
En Mac, si lo bloquea: xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Twin Clean.vst3"
