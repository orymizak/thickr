# Thickr — Unison Engine

Plugin de efecto (VST3 / AU) que engrosa **cualquier sonido**: lo duplica hasta 16 voces, desafina cada una con precisión de centésimas de cent y controla fase, estéreo y graves para que la mezcla no se cancele en mono.

![UI](docs/ui.png)

## Características
- **Hasta 16 voces** con desafinado exacto en cents, curva de reparto (lineal/exponencial), modo Even/Random y *drift* analógico.
- **Motor ligero**: un único historial compartido por todas las voces + *pitch shifter* de retardo variable con empalmes por correlación (estilo WSOLA). Sin FFT, latencia 0, ~0,4 % de CPU con 16 voces.
- **Fase y mono**: voz central coherente con la señal original, *Bass Mono* con crossover Linkwitz-Riley, medidor de correlación y *Mono Check*.
- **Crossover de 3 bandas**: elige qué bandas reciben unison.
- **Filtro solo para las voces** (LP/HP/BP/Notch), *Drive* con antialiasing ADAA, *Tilt EQ*.
- **Volumen por voz**: curvas o 16 barras dibujables.
- **Modulación**: 2 LFO (sincronizables al tempo) + seguidor de envolvente, matriz de 8 rutas.
- Presets de fábrica y de usuario; interfaz escalable 70–200 %.

## Descarga
Ver [Releases](../../releases). Windows: copia `Thickr.vst3` a `C:\Program Files\Common Files\VST3\`.

## Compilar
```
git clone --recursive <repo>
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
Requiere CMake ≥ 3.22 y un compilador C++20 (Xcode CLT / Visual Studio 2022). JUCE se incluye como submódulo.

## Documentación
- [PLAN.md](PLAN.md): plan por etapas y decisiones.
- [docs/VALIDATION.md](docs/VALIDATION.md): pruebas y mediciones.

## Licencia
AGPLv3 (por JUCE en su licencia gratuita). Ver [LICENSE](LICENSE).
