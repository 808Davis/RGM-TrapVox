# TrapVox

Plugin **VST3** de cadena vocal para trap, hecho con JUCE. Piensa en la idea del *CLA Vocals* (pocas perillas "macro" que hacen mucho), pero con una cadena más moderna y con efectos incluidos: doubler estéreo, delay con ping-pong sincronizado al tempo, reverb de calidad y *ducking* de efectos para que la voz siempre quede adelante.

## Cadena de señal

```
Input → High-Pass → Compresor → EQ (Mud Cut · Body · Presence · Air) → Drive
      → De-Esser → Doubler → [ Delay + Reverb con ducking ] → Output → Limitador
```

| Sección | Controles | Qué hace |
|---|---|---|
| **Clean** | High-Pass, De-Ess | Quita graves innecesarios y controla las "s" |
| **Dynamics** | Compress, Punch | Compresión macro (umbral + ratio + makeup juntos). Punch = ataque (más alto = pasa más transiente) |
| **Tone** | Mud Cut, Body, Presence, Air | Recorte de 300 Hz, shelf de graves (150 Hz), presencia (3.2 kHz) y aire (11 kHz) |
| **Character** | Drive, Double | Saturación con antialiasing (ADAA) y doubler estéreo con modulación |
| **Delay** | Mix, Feedback, Time, Ping-Pong | Sincronizado al BPM del host (1/16 … 1/2, tresillo y con puntillo); las repeticiones salen oscuras para no tapar la voz |
| **Reverb** | Mix, Size, Damp, Pre-Delay | Reverb FDN de 8 líneas con difusión y modulación; entra la voz y parte del delay |
| **Output** | FX Duck, Output, Limiter | Los efectos bajan mientras canta la voz y suben en los espacios |

Incluye 6 presets: *Init, Melodic Trap Lead, Dark Trap Verse, Clean Rap Vocal, Ad-Libs Wide, Lo-Fi Telephone*. Funciona en pistas mono y estéreo, sin latencia.

## Cómo obtener el .vst3 para FL Studio (Windows)

### Opción A — GitHub Actions (no necesitas instalar nada)
1. Crea un repositorio en GitHub y sube esta carpeta.
2. Ve a la pestaña **Actions → Build TrapVox (VST3) → Run workflow** (también corre solo en cada `push`).
3. Cuando termine, descarga el artefacto **TrapVox-VST3-Windows** y descomprímelo.
4. Copia la carpeta `TrapVox.vst3` a `C:\Program Files\Common Files\VST3\`.
5. En FL Studio: **Options → Manage plugins → Find installed plugins** (con *Verify plugins* activado). TrapVox aparece en *Installed → Effects*.

### Opción B — Compilar en tu PC
Necesitas Visual Studio 2022 (carga de trabajo "Desarrollo para el escritorio con C++"), CMake y Git.

```bat
cmake -S . -B build -A x64
cmake --build build --config Release --target TrapVox_VST3
```

El resultado queda en `build\TrapVox_artefacts\Release\VST3\TrapVox.vst3`. La primera compilación descarga JUCE automáticamente.

## Pruebas

El DSP vive en `Source/DSP` y no depende de JUCE, así que se prueba por separado:

```bash
cmake -S . -B build -DTRAPVOX_BUILD_TESTS=ON -DTRAPVOX_BUILD_PLUGIN=OFF
cmake --build build
ctest --test-dir build --output-on-failure
```

Las pruebas comprueban: estabilidad con parámetros extremos, transparencia con todo en neutro, tiempo exacto del delay, ping-pong, decaimiento de la reverb, compresor, de-esser, ducking e independencia del tamaño de bloque.

## Estructura

```
Source/
  DSP/Primitives.h     biquads, delay, compresor, saturador ADAA, limitador, reverb FDN
  DSP/VocalChain.*     la cadena completa (parámetros → audio)
  PluginProcessor.*    parámetros, presets, tempo del host, estado
  PluginEditor.*       interfaz (perillas, medidores IN / GR / OUT)
Tests/ChainTest.cpp    pruebas offline del DSP
```

## Ideas para la siguiente versión

- Afinación (pitch correction) y efecto de *vocal chop* / formantes
- Oversampling opcional en el Drive y limitador con lookahead
- Analizador de espectro en la interfaz y modo "Mix" paralelo global
- Versión macOS en el workflow (mismo CMake, solo agregar un job)

## Licencia

El código de TrapVox es tuyo. **JUCE** se usa bajo AGPLv3 o bajo una licencia comercial: si vas a vender o distribuir el plugin sin publicar el código fuente, revisa las condiciones de licencia de JUCE (https://juce.com/juce-licence/).
