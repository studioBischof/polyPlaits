# Archiv: `--param-text`-Helfer

Kleiner Entwickler-Helfer, mit dem sich die hostseitige Textdarstellung aller
Parameter ohne DAW prüfen lässt. Wurde für die Anzeige-Korrektur in 1.0.4
verwendet und danach aus `src/RenderTest.cpp` entfernt.

## Aufruf

```powershell
.\build\MacroSixRender_artefacts\Release\MacroSixRender.exe --param-text
```

Gibt pro Parameter `id = text` aus, z. B.:

```text
cutoff = 813 Hz
tuning = 0 st
filterEnvAmount = 52.40 %
ampVolume = 0.0 dB
compReleaseMid = 601 ms
flutterRate = 0.79 Hz
```

Der Dump zeigt den Init-/Default-Zustand, nicht ein geladenes Preset und keine
Live-Werte während des Drehens.

## Snippet für `src/RenderTest.cpp`

Direkt nach `juce::ScopedJuceInitialiser_GUI` einfügen:

```cpp
    // Development helper: print every parameter's host-facing value text.
    if (argc > 1 && juce::String(argv[1]) == "--param-text")
    {
        auto processor = std::make_unique<MacroSixAudioProcessor>();

        for (auto* parameter : processor->getParameters())
        {
            if (auto* withId =
                    dynamic_cast<juce::AudioProcessorParameterWithID*>(parameter))
            {
                std::cout << withId->paramID << " = "
                          << parameter->getText(parameter->getValue(), 64)
                          << "\n";
            }
        }

        return 0;
    }
```

Danach `MacroSixRender` neu bauen.
