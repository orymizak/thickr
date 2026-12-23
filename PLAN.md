# Plan de trabajo — Plugin de Unison para cualquier audio

**Objetivo:** efecto VST3/AU que toma cualquier señal, la duplica hasta 16 voces, desafina cada una con precisión y con control al nivel de Serum, filtra qué partes se procesan, evita cancelaciones de fase y consume poca CPU.

**Nombre provisional:** `Thickr` (se puede cambiar).

---

## Entorno detectado (2026-12-22)
| Elemento | Estado |
|---|---|
| CPU | Apple M5 (arm64), compilación universal arm64 + x86_64 |
| CMake | 4.4.5 ✅ |
| Compilador | Command Line Tools ✅ (no hace falta Xcode.app; se compila con Ninja/Make) |
| JUCE | ❌ falta: se descarga como submódulo git en `libs/JUCE` |
| FL Studio | en **Windows** (otro equipo); el plugin se lleva por USB |
| Formato final | **VST3 x64 para Windows**; el Mac sirve para desarrollar y probar |
| Licencia JUCE | AGPLv3 gratis para uso personal; licencia comercial si se vende |

---

## Estrategia de desarrollo multiplataforma
- **En el Mac:** escribir el código y probarlo con la app Standalone (audio en vivo o archivo), el VST3 y AU de Mac en pluginval y pruebas DSP offline (renderizar WAV y analizarlos).
- **Build para Windows** (elegir una vía):
  - A) **GitHub Actions** (recomendada): repositorio privado; cada push compila `Thickr.vst3` para Windows x64 y lo deja como descarga. No hace falta tocar el PC con Windows salvo para probar.
  - B) **Compilar en Windows:** pasar el código por USB e instalar Visual Studio Build Tools 2022, CMake y git; se ejecuta `build.bat`.
  - C) Compilación cruzada desde el Mac (clang-cl + xwin): posible pero frágil, solo como último recurso.
- **Instalación en Windows:** copiar `Thickr.vst3` a `C:\Program Files\Common Files\VST3\`, luego en FL: *Options → Manage plugins → Find plugins*.
- **Ciclo de prueba:** cada etapa se valida primero en el Mac (DSP y estabilidad) y luego en FL en Windows (integración). Las pruebas en FL se agrupan por hitos para no pasar el USB en cada cambio.

---

## Requisitos (verificar al cerrar cada etapa)
- R1. Entra cualquier audio, mono o estéreo, en un canal o bus del mixer.
- R2. De 1 a 16 voces.
- R3. Detune en cents (0–100) con curva y reparto.
- R4. Filtro solo para las voces y crossover para elegir qué bandas procesar.
- R5. Volumen por voz (curva o 16 barras).
- R6. Sin cancelaciones graves: graves en mono, correlación > 0 con el ajuste por defecto.
- R7. Ligero: ≤ 3 % de un núcleo con 16 voces a 48 kHz y buffer de 256 (objetivo, se mide en la etapa 6).
- R8. Sin clics ni zipper noise al mover parámetros; latencia 0 o declarada al host.
- R9. Se guardan los presets y el estado del proyecto; pasa auval y pluginval.

---

## Etapa 0 — Andamiaje
**Tareas**
- `git init`, añadir JUCE como submódulo y crear `CMakeLists.txt` con `juce_add_plugin` (formatos VST3 y AU, modo Standalone para pruebas rápidas).
- Estructura del proyecto:
  ```
  src/
    PluginProcessor.{h,cpp}   // host, parámetros, estado
    PluginEditor.{h,cpp}      // UI (genérica al inicio)
    dsp/
      UnisonEngine.{h,cpp}    // voces y mezcla
      PitchDelayVoice.h       // retardo de ritmo constante (detune)
      Crossover.h             // Linkwitz-Riley de 4.º orden
      VoiceFilter.h           // filtro SVF (TPT)
      Smoothers.h
  tests/                      // pruebas DSP offline (Catch2)
  ```
- Script `build.sh` que compila en Release y copia el plugin a `~/Library/Audio/Plug-Ins/{VST3,Components}`.

- `.github/workflows/build.yml` (vía A) o `build.bat` (vía B) para generar el VST3 de Windows.

**Hecho cuando:** el plugin vacío que deja pasar el audio funciona como Standalone en el Mac y pasa pluginval y `auval -v aufx Thk1 Thka`. Hito en Windows: el `.vst3` carga en FL Studio.

---

## Etapa 1 — Motor de unison (primera versión)
**DSP**
- Por voz: línea de retardo circular con 2 lecturas en diente de sierra y fundido cruzado. Para un cambio de tono constante, la velocidad de lectura vale `2^(cents/1200)`.
  - Ventana de 20–40 ms (ajustable, se elige por oído) e interpolación Hermite de 4 puntos.
  - Fase inicial distinta en cada voz para que los fundidos no coincidan (evita el pulso rítmico).
- Reparto del detune: voces simétricas alrededor de 0; `curve` deforma la posición normalizada `x∈[-1,1] → sign(x)·|x|^curve`.
- Blend: ganancia de la voz central frente a las laterales. Dry/Wet aparte.
- Compensación de volumen: `1/√N` para que el nivel no cambie al subir voces.
- Width y Pan Spread: paneo de potencia constante por voz.
- Drift: ruido suavizado muy lento (0.05–1 Hz) sumado a los cents de cada voz.

**Parámetros:** Voices, Detune, Detune Curve, Spread Mode, Blend, Dry/Wet, Width, Drift Amount, Drift Rate, Output.

**Rendimiento:** sin reservar memoria en `processBlock`, buffers creados en `prepareToPlay`, voces apagadas sin procesar y parámetros suavizados (`SmoothedValue`).

**Hecho cuando:** R1, R2, R3 y R8 se cumplen; un seno de 440 Hz con 16 voces muestra en el analizador los picos a los cents esperados (±0.5 cents).

---

## Etapa 2 — Control de fase y graves
- **Bass Mono:** crossover Linkwitz-Riley de 4.º orden (20–500 Hz). Los graves pasan sin unison y en mono; los LR4 suman con respuesta plana.
- **Fase por voz:** aleatoria (con semilla), fija o reiniciada en cada transiente (detector simple de envolvente).
- **Mid/Side:** el unison se aplica solo al canal S, solo al M o a ambos.
- **Medidor de correlación** (RMS, ventana de 300 ms) y botón de **escucha en mono**.

**Hecho cuando:** R6 se cumple. Al pasar a mono, la pérdida de nivel es menor de 3 dB con el ajuste por defecto sobre una prueba de ruido rosa y otra con un sample de supersaw.

---

## Etapa 3 — Filtrado y forma de las voces
- **Filtro de voces:** SVF TPT con modos paso alto, paso bajo, paso banda y notch, más cutoff, resonancia y drive. Actúa solo sobre las voces; la señal seca queda intacta.
- **Crossover de 3 bandas:** 2 puntos de corte y un interruptor por banda (Low/Mid/High) que decide si esa banda recibe el unison.
- **Volumen por voz:** curvas predefinidas (plana, campana, V, rampa) más un modo manual con 16 valores.
- **Tilt EQ y Saturation** (tanh suave con sobremuestreo 2× opcional) en las voces.

**Hecho cuando:** R4 y R5 se cumplen; cada módulo apagado no consume CPU (se comprueba en el profiler).

---

## Etapa 4 — Modulación
- 2 LFO (formas seno, triángulo, sierra y S&H; frecuencia libre o sincronizada al tempo) y 1 seguidor de envolvente con attack y release.
- Matriz de 8 rutas: fuente → destino × cantidad (bipolar).
- Destinos: Detune, Blend, Width, Cutoff, Resonancia, Drift y Dry/Wet.
- La modulación se calcula cada 32 muestras (control rate) e interpola en medio para ahorrar CPU.

**Hecho cuando:** la modulación suena sin clics y el tempo del host se sigue al cambiar el BPM.

---

## Etapa 5 — Interfaz propia
- Estética oscura tipo Serum con las secciones VOICES / DETUNE / STEREO / FILTER / VOICE LEVELS / CROSSOVER / MOD / METER.
- Visor de voces (posición de detune, pan y nivel de cada una), barras editables con el ratón, medidor de correlación y espectro antes/después (FFT solo en el hilo de la UI y solo con la ventana abierta).
- Ventana escalable (100–200 %) y doble clic para restaurar valores.
- Sistema de presets (XML en `~/Music/Thickr/Presets`) con presets de fábrica: *Subtle Double*, *Supersaw Wall*, *Wide Vocal*, *Mono-Safe Thick*.

**Hecho cuando:** todos los parámetros se pueden editar desde la UI y la UI no afecta al audio (CPU del hilo de audio igual con la ventana abierta o cerrada).

---

## Etapa 6 — Optimización y validación
- **SIMD:** procesar las voces de 4 en 4 con `juce::dsp::SIMDRegister` o NEON en M5.
- **Medición:** CPU por instancia a 44.1, 48 y 96 kHz con buffers de 64, 256 y 1024 (comprueba R7).
- **pluginval** en nivel estricto (10), **auval** y pruebas offline: seno, ruido, silencio (sin denormales) y cambios bruscos de parámetros.
- **Pruebas en FL Studio:** varias instancias, automatización, guardar y reabrir el proyecto, cambio de frecuencia de muestreo y renderizado offline idéntico al tiempo real.

**Hecho cuando:** R1–R9 se cumplen y quedan documentados en `docs/VALIDATION.md`.

---

## Etapa 7 — Empaquetado (opcional)
- Build universal (arm64 + x86_64), firma y notarización (requiere Apple Developer ID) e instalador `.pkg`.
- Instalador para Windows (Inno Setup) que copia el VST3 a la carpeta estándar.

---

## Riesgos y cómo mitigarlos
| Riesgo | Mitigación |
|---|---|
| Pulso de los fundidos audible en sonidos sostenidos | Ventana más larga, fases distintas por voz, fundido con ventana Hann |
| Transientes duplicados (efecto flam) en percusión | Ventana corta y modo de reinicio en transiente; recomendar filtro paso alto en las voces |
| Cancelaciones en mono | Bass Mono, M/S, medidor de correlación y presets mono-safe |
| CPU al usar saturación con sobremuestreo | Sobremuestreo opcional y solo sobre la suma de las voces, no sobre cada voz |
| Licencia JUCE si se vende | Uso personal bajo AGPL; licencia comercial antes de distribuirlo |

## Orden de ejecución
Etapa 0 → 1 → (probar en FL) → 2 → 3 → (probar en FL) → 4 → 5 → 6 → 7.
Cada etapa termina con su verificación antes de pasar a la siguiente.

---

## Estado de ejecución (2026-12-22)
| Etapa | Estado | Notas |
|---|---|---|
| 0 Andamiaje | ✅ | JUCE 9.0.7 (submódulo), CMake, VST3/AU/Standalone |
| 1 Motor | ✅ | Error de afinación ≤ 0,07 ct |
| 2 Fase y graves | ✅ | Bass Mono LR4, correlación, Mono Check |
| 3 Filtrado y forma | ✅ | SVF, crossover de 3 bandas, 16 barras, tilt, drive |
| 4 Modulación | ✅ | 2 LFO + seguidor de envolvente, 8 rutas, control rate 32 muestras |
| 5 Interfaz | ✅ | Interfaz propia escalable, visor de voces, analizador, presets |
| 6 Validación | ✅ | Ver `docs/VALIDATION.md` (pluginval 10, auval, CPU 0,42 %) |
| 7 Empaquetado | ✅ | GitHub Actions: zip VST3 de Windows x64 y zip de macOS en cada release `v*` |

### Cambios respecto al plan original (y por qué)
- **Pitch shifter con empalmes por correlación** en lugar de dos lecturas fijas con fundido continuo: con tonos puros, las dos lecturas desfasadas se cancelaban (error de hasta 4,6 ct y batidos). Con el salto elegido por correlación (WSOLA) el error bajó a 0,07 ct y el coste de CPU se redujo (una sola lectura fuera de los empalmes).
- **Voz central = señal original sin retardo**, en una ranura propia: coherencia de fase total con la señal seca y sin saltos al cambiar el número de voces.
- **Drive con ADAA** (antialiasing por antiderivada) en lugar de sobremuestreo 2×: mismo objetivo (menos aliasing) sin latencia ni cambios de latencia al activarlo.
- **"Reinicio en transiente" sustituido por el parámetro Window** (10–60 ms): reiniciar las lecturas en cada transiente provocaba discontinuidades; una ventana corta reduce el *flam* sin saltos.
- **M/S sustituido por Source (Mono Sum / Stereo)**: en Stereo cada voz conserva la imagen estéreo original; en Mono Sum las voces se reparten en el panorama como en un sintetizador.
- **SIMD explícito no necesario**: 0,42 % de CPU en el peor caso (objetivo ≤ 3 %).
- **Presets de usuario** en `Documentos/Thickr/Presets` (más fácil de encontrar en Windows que `~/Music`).
