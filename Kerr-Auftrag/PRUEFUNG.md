# Vergleich des HLSL-Renderers mit unabhängigen Referenzen

## Konventionen

- G = c = M = 1. Radien in GM/c², Zeiten in GM/c³. Signatur (−,+,+,+). Die Vergleichswerte sind Boyer-Lindquist-Koordinaten. Bei anderer interner Darstellung für den Vergleich korrekt umrechnen.
- Lokaler Beobachter mit L_z = 0 (ZAMO), Radius 20, Inklination 74° von +z, Azimut bei Empfang null. Blick radial einwärts, rechts +e_phi, oben −e_theta. Vertikales Sichtfeld 60°, zentrierte perspektivische Lochkamera.
- 960 × 540. Index (0,0) links oben. Pro Pixel genau eine Bahn durch das Zentrum. Kein Jitter, kein zeitliches Mittel, keine Tiefenunschärfe im Messlauf. HLSL-Pixelindizes brauchen den Versatz 0,5. Der GLSL-Prototyp arbeitet mit gl_FragCoord und unterem Ursprung.
- Testscheibe äquatorial, beidseitig opak, r_ISCO prograd bis einschließlich 12. Das erste gültige Ereignis beim Rückwärtsverfolgen zählt. Durchgänge durch den freien Innenbereich erlauben weitere Treffer. Im Referenzfall ist r_ISCO rund 2,0235931.
- g = ν_obs / ν_em. Δt = t_obs − t_em in BL-Koordinatenzeit. Hier gilt im Vakuum für die spezifische Intensität I_obs(ν) = g³ I_em(ν/g), für die bolometrische Intensität I_obs = g⁴ I_em. Der Fleck rotiert mit Ω(8) = 1/(8^(3/2)+a). Bei einer ZAMO-Kamera ändert sich die relative Phase mit Ω(8) − ω_cam in Koordinatenzeit.

## Messdaten aus dem Renderer

Erzeuge einen wiederholbaren lokalen Testlauf, der die Rohdaten des echten Geodätenpfads ausliest. Bei alternativer interner Struktur darf ein kleiner Exportadapter die Daten umpacken. Keine zweite Implementierung nur für den Export. Lies nach der GPU-Fence aus dem Readback-Buffer, entferne eventuelles Zeilenpadding und schreibe jede Datei ohne Header als vier Float32-Werte je Pixel, Little Endian, erste Zeile oben. Erwartete Dateigröße jeweils 8.294.400 Bytes.

| Datei | Spin | Quelle |
|---|---|---|
| s0.bin | 0 | Himmel ohne Scheibe |
| s94.bin | 0,94 | Himmel ohne Scheibe |
| disk.bin | 0,94 | Opake Testscheibe und Himmel |

| Ereignis | R | G | B | A |
|---|---|---|---|---|
| Treffer | Radius | relativer Azimut in rad | g | Δt |
| Himmel | −1 | Länge in rad | Breite in rad | 0 |
| Schatten | 0 | 0 | 0 | 0 |
| Numerisch offen | −2 | 0 | 0 | 0 |

Alle Werte müssen endlich sein. Winkel werden beim Vergleich zyklisch behandelt. Ein erschöpftes Schrittbudget gilt als offen. Die drei Dateien werden jeweils aus derselben Ausrichtung und mit festem Sichtfeld erzeugt.

## Befehle

Vom Projektstamm aus, wenn die Messdateien beispielsweise im lokalen Verzeichnis kerr-captures liegen

```powershell
python Kerr-Auftrag/check_gpu.py kerr-captures
```

Der Prüfer benötigt nur die Python-Standardbibliothek. Er prüft für s0 und s94 alle Pixelzentren auf Schatten oder Himmel. Bei s0 ist der Durchmesser 237,8684959 Pixel. Bei s94 nutzt er das Minimum des radialen Potentials zwischen Kamera und Horizont in doppelter Genauigkeit. Für disk vergleicht er 36 ausgewählte Strahlen, davon 27 Scheibentreffer, mit der FP64-Referenz und prüft das gesamte Bild auf ungültige und ungelöste Werte.

Exitcode 0 bedeutet bestanden, 1 bedeutet Abweichungen und 2 bedeutet Eingabefehler. Zielwerte für diese festen Tests sind null Maskenabweichungen, 36 übereinstimmende Klassen und maximale absolute Abweichungen von 0,003 r_g, 0,003 rad, 0,0001 in g und 0,003 t_g. Diese technischen Grenzen wurden für diese Stichprobe gewählt. Sie liefern keine globale Genauigkeitsgarantie. Untersuche einzelne randnahe Fehlklassifikationen mit höherer Genauigkeit. Zeige die Rohabweichung auch bei plausiblen Erklärungen.

Die CPU-Referenz lässt sich bei installiertem SciPy erneut prüfen

```powershell
python -m unittest discover -s Kerr-Auftrag/Referenz -v
```

Zur Orientierung dient der dritte Äquatordurchgang des Pixels (419,255). Er ergibt r ≈ 5,25013738, g ≈ 0,93461690 und Δt ≈ 72,87244836. Für solche Fälle die Schnittstelle innerhalb des Integrationsschritts genau lokalisieren.

## Grenzen des Checks

Ein bestandenes Maskenbild prüft noch keine Himmelsrichtungen. Die Stichprobe garantiert auch keine korrekten Animationen oder Farbräume. Prüfe separat mindestens eine weitere Kamerapose und die Orientierung anhand asymmetrischer Himmelsmarken. Vergleiche Schritthalbierung oder verschärfte Toleranzen, Frequenz und Laufzeit weiterer Strahlen sowie die Fleckposition bei bekannter Emissionsphase. Prüfe die Cache-Invalidierung, indem du nach einer Parameteränderung das Ergebnis mit einer erzwungenen Neuberechnung vergleichst.

Die GLSL-Dateien in Referenz zeigen eine mögliche Umsetzung. Die Python-Referenz nutzt einen separaten Hamilton-Löser mit DOP853. Beide sind Vergleichshilfen. Prüfe strittige Annahmen anhand der Literatur.

- [Gralla und Lupsasca, Null Geodesics of the Kerr Exterior, Gleichungen 6–9](https://arxiv.org/pdf/1910.12881)
- [White, Blacklight, Kapitel 2 und 4.3](https://arxiv.org/pdf/2203.15963)
- [Perlick und Tsupko, Calculating Black Hole Shadows](https://arxiv.org/pdf/2105.07101)
- [Gates, Hadar und Lupsasca, Photon Emission from Circular Equatorial Kerr Orbiters](https://arxiv.org/pdf/2010.07330)

Die beiden PNGs zeigen die GLSL-Referenz bei a = 0,94 und i = 74°. Die Testscheibe wurde bei Empfangsphase 3,8 rad mit Laufzeit berechnet. Verwende die Bilder zur Orientierung bei der Prüfung der Geometrie. Eigene Farbgebung und ein verbessertes Erscheinungsbild sind willkommen. Die PNGs dienen ausschließlich als externe Vergleichsbilder.
