# MELT

Plugin VST3 granular, stil Portal: topește loop-uri în granule mici pe care le
întinde, le împrăștie și le inversează. Interfață Lava (negru cu roșu-portocaliu
topit), XY pad mare în centru.

## Controale

- **XY pad** — tragi punctul cu mouse-ul: orizontal = STRETCH, vertical = SMEAR.
- **STRETCH** — cât de mult se întinde sunetul în timp (0% = normal, 100% = ~10x mai lent).
- **SMEAR** — mărimea și densitatea granulelor: mic = tăiat/crocant, mare = topit/difuz.
- **PITCH** — înălțimea granulelor, -12..+12 semitonuri.
- **CHAOS** — împrăștiere aleatorie: poziție, detune, granule inversate, stereo.
- **MIX** — dry/wet.
- **FREEZE** — îngheață bufferul; sunetul capturat continuă să se topească la nesfârșit.
- **REVERSE** — toate granulele merg invers.
- **RANDOM** — valori aleatorii muzicale.
- **Preseturi:** Dark Melt, Frozen Void, Reverse Portal, Chaos Grain, Half Melt, Rage Stretch.

Toate macro-urile + FREEZE/REVERSE sunt automatizabile în FL Studio, iar
setările se salvează în proiect.

## Instalare pe Windows (FL Studio)

1. Descarcă artefactul `MELT-Windows-VST3` din GitHub Actions și dezarhivează-l.
2. Copiază folderul `MELT.vst3` în `C:\Program Files\Common Files\VST3`
   (dacă cere permisiune de administrator, acceptă).
3. În FL Studio: **Options → Manage plugins → Find installed plugins**.
4. Bifează steaua la **MELT**, apoi adaugă-l dintr-un slot de mixer.

MELT apare ca plugin nou, separat de VENOM.

## Build

JUCE 8.0.4 + CMake. Pe Windows se construiește automat prin GitHub Actions
(`.github/workflows/build-windows.yml`, MSVC + Ninja, runtime static `/MT`),
iar artefactul conține folderul `MELT.vst3` gata de copiat.

Local:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target MELT_VST3
```

(JUCE trebuie să existe în `./JUCE` — workflow-ul îl clonează automat dacă lipsește.)
