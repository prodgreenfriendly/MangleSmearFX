# Mangle Smear FX
Efecto granular (stretch + smear + mangle) inspirado en ese tipo de sonido. No es Portal ni usa nada suyo.

## Compilar
Al subir el repositorio a GitHub, la pestaña **Actions** compila Windows y macOS.
Descarga el archivo desde *Artifacts*.

- Windows: copia `Mangle Smear FX.vst3` a `C:\Program Files\Common Files\VST3`
- macOS: copia a `/Library/Audio/Plug-Ins/VST3` (o `Components` para AU)

En local: `cmake -B build && cmake --build build --config Release`

Usa JUCE 8 (AGPLv3 o licencia comercial): si publicas el código, usa AGPLv3.
