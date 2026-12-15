# TrapVox

Plugin **VST3** de cadena vocal para trap, hecho con JUCE. Piensa en la idea del *CLA Vocals* (pocas perillas "macro" que hacen mucho), pero con una cadena más moderna y con efectos incluidos: doubler estéreo, delay con ping-pong sincronizado al tempo, reverb de calidad y *ducking* de efectos para que la voz siempre quede adelante.

## Cadena de señal

```
Input → Align (sidechain) → High-Pass → Tune → Compresor → EQ + Bright → Drive
      → Crisp (excitador) → Smash (compresión paralela) → De-Esser → Doubler
      → [ Delay + Reverb con ducking ] → Output → Limitador
```

| Sección | Controles | Qué hace |
|---|---|---|
| **Clean** | High-Pass, De-Ess | Quita graves innecesarios y controla las "s" |
| **Tune** | Key, Scale, Speed, Amount | Afinación en tiempo real a una tonalidad y escala (cromática, mayor, menor, pentatónicas, menor armónica). Speed 100 % = efecto robótico; más bajo = natural. Muestra la nota detectada y la nota objetivo |
| **Dynamics** | Compress, Punch, Smash | Compresión macro (umbral + ratio + makeup juntos). Punch = ataque. Smash = compresión paralela agresiva para densidad y presencia |
| **Tone** | Mud Cut, Body, Presence, Air, Bright | Recorte de 300 Hz, shelf de graves, presencia (3.2 kHz), aire (11 kHz). Bright inclina todo el espectro hacia los agudos con una sola perilla |
| **Exciter** | Drive, Crisp, Crisp Freq, Color | Drive = saturación con antialiasing. Crisp = excitador de armónicos: satura solo la banda alta y suma únicamente los armónicos nuevos. Color: *Tube* (armónicos pares, cálido) ↔ *Transistor* (impares, agresivo) |
| **Voices** | Double, Align | Doubler estéreo y alineación en el tiempo de una toma con una voz guía (sidechain) |
| **Delay** | Mix, Feedback, Time, Ping-Pong | Sincronizado al BPM del host (1/16 … 1/2, tresillo y con puntillo); las repeticiones salen oscuras para no tapar la voz |
| **Reverb** | Mix, Size, Damp, Pre-Delay | Reverb FDN de 8 líneas con difusión y modulación; entra la voz y parte del delay |
| **Output** | FX Duck, Output, Limiter | Los efectos bajan mientras canta la voz y suben en los espacios |

Incluye 8 presets: *Init, Crispy Melodic, Hard Trap Tuned, Melodic Trap Lead, Dark Trap Verse, Clean Rap Vocal, Ad-Libs Wide, Lo-Fi Telephone*. Funciona en pistas mono y estéreo.

### Latencia
El plugin informa **48 ms** de latencia al host (18 ms del afinador + 30 ms del alineador, que necesita margen para poder adelantar una toma). FL Studio la compensa solo en reproducción y mezcla; para grabar escuchándote en directo conviene ponerlo después de grabar.

### Alineación de voces (Align)
Pensada para dobles y coros: la toma pasa por TrapVox y la **voz guía** entra por el *sidechain*. Con *Align* activado, el plugin mide el desfase entre las dos (±30 ms) y retrasa o adelanta la toma para que caiga en tiempo con la guía. Corrige desfases de tiempo, no estira palabras una por una. Si no hay sidechain conectado, no hace nada.

En FL Studio: manda la pista guía a la pista donde está el TrapVox de la toma y en ese envío usa *Sidechain to this track*; luego elige esa entrada en las opciones de entrada del plugin. El panel mostrará *Guide: OK* cuando llegue la señal.

### Afinación (Tune)
Detector de tono YIN y desplazamiento de tono sincronizado al periodo de la voz. Está pensado para voz **monofónica** (una sola voz a la vez). Con *Amount* en 0 la señal pasa sin tocar.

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

Hay tres suites (cadena, afinador y alineador). Comprueban: estabilidad con parámetros extremos, transparencia con todo en neutro, tiempo exacto del delay, ping-pong, reverb, compresor, de-esser, ducking, armónicos pares/impares del excitador, Smash, Bright, que el afinador caiga en la nota correcta a 44,1/48/96 kHz y que el alineador corrija desfases de +12, +25 y -18 ms.

## Estructura

```
Source/
  DSP/Primitives.h     biquads, delay, compresor, saturador ADAA, limitador, reverb FDN
  DSP/PitchCorrector.* afinador (YIN + cambio de tono pitch-sincrónico)
  DSP/VoiceAligner.*   alineación por correlación de envolventes
  DSP/VocalChain.*     la cadena completa (parámetros → audio)
  PluginProcessor.*    parámetros, presets, tempo del host, estado
  PluginEditor.*       interfaz (perillas, medidores IN / GR / OUT)
Tests/                pruebas offline del DSP (ChainTest, PitchTest, AlignTest)
```

## Ideas para la siguiente versión

- Preservación de formantes en el afinador y modo de corrección por MIDI
- Oversampling opcional en el Drive y limitador con lookahead
- Analizador de espectro en la interfaz y modo "Mix" paralelo global
- Versión macOS en el workflow (mismo CMake, solo agregar un job)

## Licencia

El código de TrapVox es tuyo. **JUCE** se usa bajo AGPLv3 o bajo una licencia comercial: si vas a vender o distribuir el plugin sin publicar el código fuente, revisa las condiciones de licencia de JUCE (https://juce.com/juce-licence/).
