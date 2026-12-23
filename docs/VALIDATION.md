# Validación (2026-12-22, Apple M5, macOS)

## Requisitos
| # | Requisito | Resultado | Evidencia |
|---|---|---|---|
| R1 | Cualquier audio, mono o estéreo | ✅ | Buses mono→estéreo y estéreo→estéreo; modo Source *Mono Sum* / *Stereo* |
| R2 | 1–16 voces | ✅ | Parámetro *Voices* 1..16 |
| R3 | Detune en cents con curva y reparto | ✅ | Error medido ≤ 0,07 ct a ±5/20/50 ct (FFT 2^19) |
| R4 | Filtro de voces y crossover | ✅ | SVF LP/HP/BP/Notch solo en las voces; crossover LR4 de 3 bandas con unison por banda |
| R5 | Volumen por voz | ✅ | 5 curvas + 16 barras manuales dibujables |
| R6 | Sin cancelaciones graves | ✅ | Ajuste por defecto: suma mono −0,5 dB respecto a estéreo, correlación 0,78 (ruido rosa y supersaw) |
| R7 | ≤ 3 % de un núcleo (16 voces, 48 kHz, 256) | ✅ | 0,42 % en el peor caso (16 voces estéreo + crossover + filtro + drive + tilt + 8 modulaciones) |
| R8 | Sin clics, latencia 0 | ✅ | Latencia 0; automatización brusca de 13 parámetros: paso máx 0,032 vs 0,013 estático (señal 0,3 de pico) |
| R9 | Estado/presets, auval, pluginval | ✅ | auval PASS; pluginval nivel 10 PASS (VST3 y AU); estado restaurado |

## CPU (peor caso, un núcleo)
| Frecuencia | 64 | 256 | 1024 |
|---|---|---|---|
| 44,1 kHz | 0,40 % | 0,39 % | 0,39 % |
| 48 kHz | 0,44 % | 0,42 % | 0,43 % |
| 96 kHz | 0,90 % | 0,88 % | 0,87 % |

## Cómo reproducir
```
./build.sh
./build/ThickrBench_artefacts/Release/ThickrBench      # pruebas + renders WAV en renders/
pluginval --strictness-level 10 --validate-in-process ~/Library/Audio/Plug-Ins/VST3/Thickr.vst3
auval -v aufx Thk1 Thka
```
En Windows, GitHub Actions ejecuta las mismas pruebas y pluginval sobre el VST3 de Windows en cada push.

## Pendiente (requiere el equipo con Windows)
- Prueba manual en FL Studio: carga, automatización, guardar/reabrir proyecto, render offline.
