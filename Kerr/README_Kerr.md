# Kerr-Modus (Schwarzes Loch)

Interaktiver Modus im bestehenden DX12-Renderer: rückwärts verfolgte Nullgeodäten in der Kerr-Raumzeit,
pro Pixel, mit ZAMO-Kamera, Umkehrpunkten und höheren Bildordnungen. Die ursprüngliche DXR-Szene bleibt
unverändert; der Modus wird mit **K** umgeschaltet.

## Verfahren

- Einheiten G = c = M = 1, Boyer-Lindquist-Koordinaten, Signatur (−,+,+,+); Konventionen wie in
  `Kerr-Auftrag/PRUEFUNG.md` (rechts = +e_φ, oben = −e_θ, Kamera blickt radial nach innen).
- Semi-analytische Lösung in Mino-Zeit τ (Gralla & Lupsasca 2020, arXiv:1910.12881):
  - Radiale Wurzeln über die Resolvente; Kubik und Klassifikation in double.
  - r(τ) und θ(τ) über Jacobi-Funktionen.
  - φ- und t-Integrale: polar geschlossen (Carlson R_F/R_D/R_J). Radial geschlossen für umkehrende Strahlen
    (vier reelle Wurzeln). Eingefangene Strahlen (komplexes Wurzelpaar, oder r₄ < r₊) laufen über
    Gauss-Legendre in Mino-Zeit, mit Panels proportional zum Polabstand; die Legendre-Reduktion legt dort
    Hauptwertstellen auf den physikalischen Pfad.
- Keine Schrittweite, keine Integrationsfehler-Akkumulation: Jede Äquatorkreuzung wird direkt aus τ_n berechnet.
- Gemischte Genauigkeit: Kamerakonstanten, Resolventen-Newton und Wurzelabstände in FP64, der Rest in FP32.
  Alle dabei gefundenen Auslöschungsstellen sind auf stabile Formen umgestellt (Kommentare in `KerrMath.hlsli`).
- Rohdaten (r, φ_rel, g, Δt) bzw. (−1, Länge, Breite, 0) liegen in einem RGBA32F-Array. Die Darstellung
  (`KerrShade.hlsl`) liest sie nur und wird jeden Frame neu ausgewertet; Rohdaten und Diagnosefarben bleiben getrennt.

## Dateien

| Datei | Inhalt |
|---|---|
| `KerrMath.hlsli` | Geodätenlöser `KerrTrace` (Spezialfunktionen, Wurzeln, Integrale) |
| `KerrGeodesic.hlsl` | Compute-Shader: ein Strahl pro Pixel und Supersampling-Lage → RGBA32F |
| `KerrShade.hlsl` | Ansichten, Emissionsmodell, Tonemapping, Farbbalken |
| `KerrRenderer.h/.cpp` | D3D12-Ressourcen, Cache, Capture, Snapshot, Selbsttest, Benchmark |

Die Shader werden beim Start aus diesem Ordner kompiliert (eigener DXC-Aufruf, cs_6_0, FP64-Fähigkeit wird geprüft).
`Kerr-Auftrag/` ist nicht Teil des Builds.

## Bedienung (im Kerr-Modus)

| Taste | Wirkung |
|---|---|
| K | Kerr-Modus an/aus (Originalszene bleibt erhalten) |
| 1 / 2 / 3 / 4 | Hauptansicht · Himmelsgitter ohne Scheibe · Frequenzverhältnis g · Laufzeit Δt |
| ← / → | Spin a* (0 … 0,99), Shift = fein |
| ↑ / ↓ | Inklination (3° … 89°), Shift = fein |
| R oder Pos1 | Referenzpose (a* = 0,94, i = 74°, Phase 3,8) |
| P | Pause der Fleckbewegung; bei Pause verschieben `,` / `.` die Empfangsphase |
| T | Fleck zur Emissionszeit t_em = t_obs − Δt ↔ eingefroren (gleiche Empfangsphase) |
| O | Diagnosefarbe (Magenta) für numerisch offene Strahlen |
| B | Farbbalken in g-/Δt-Ansicht |
| + / − | Belichtung der Hauptansicht |

Die Fensterzeile zeigt Spin, Inklination, Ansicht, Phase, Anzahl Supersampling-Lagen und GPU-Zeiten.

**Ansichten**
- **Hauptansicht:** leuchtende undurchsichtige Scheibe von r_ISCO bis 12 r_g plus Fleck (Gauß, σ = 0,7 r_g)
  bei r = 8. Fluss F ∝ (1 − √(r_in/r))/r³; Farbtemperatur T_em ∝ F^¼; beobachtet g·T_em; Intensität g⁴·F.
  Im Hintergrund linsenverzerrte Sterne.
- **Himmelsgitter:** Nordhalbkugel warm, Süd kalt, Äquator gelb, Länge 0 weiß.
  Asymmetrische Marken: rot (160°, −15°), grün (−160°, −15°), weiß (180°, +5°). Das Primärbild von Rot liegt rechts
  vom Schatten, Grün links; die Sekundärbilder im Einsteinring sind gespiegelt. Weiß liegt innerhalb des
  Einsteinrings des Gegenpunkts: Sichtbar ist nur sein invertiertes Sekundärbild unter dem Schatten.
- **g- und Δt-Ansicht:** g logarithmisch divergierend (0,35 … 2,83; Linien bei g = ½, 1, 2 und r = 4, 8, 12).
  Δt sequenziell 5 … 65 t_g mit Isochronen alle 5 t_g.

## Kommandozeile (Prüf- und Messmodi, Exit-Code 0 = ok)

```
D3D12HelloTriangle.exe --kerr                                    Start im Kerr-Modus
D3D12HelloTriangle.exe --kerr-capture <dir>                      s0.bin, s94.bin, disk.bin (PRUEFUNG.md)
D3D12HelloTriangle.exe --kerr-capture-pose <file> <a> <i> <disk 0|1> [w h]
D3D12HelloTriangle.exe --kerr-shots <dir>                        Ansichten als BMP (alle 8 Lagen)
D3D12HelloTriangle.exe --kerr-selftest <dir>                     Umschalten/Posen/Reset + Cache-Vergleich
D3D12HelloTriangle.exe --kerr-bench <dir>                        Zeitmessung → kerr-bench.txt/.csv
```

Das Arbeitsverzeichnis muss der Repo-Ordner sein, oder die exe liegt unter `bin\x64\<Config>\`.
Im Debug-Build schreibt die Umgebungsvariable `MAMAS_D3D_LOG=<datei>` alle Debug-Layer-Meldungen in eine Datei;
`MAMAS_GPU_VALIDATION=1` schaltet GPU-basierte Validierung ein.

Prüfung der Captures: `python Kerr-Auftrag/check_gpu.py <dir>`.

## Cache

Die Lage 0 (Pixelmitte) wird nach jeder Änderung von Spin, Inklination, Ansicht mit/ohne Scheibe oder
Auflösung sofort neu berechnet. Danach kommen im Leerlauf bis zu 7 weitere Lagen hinzu (R2-Jitter).
Jede Änderung verwirft alle Lagen. Die Schattierung läuft jeden Frame neu über alle gültigen Lagen, daher
bleibt kein Nachleuchten alter Daten. `--kerr-selftest` vergleicht nach vielen Wechseln Lage 0 bitgenau mit
einer erzwungenen Neuberechnung.

## Bekannte Grenzen

- Genauigkeit gegen FP64 (semi-analytisch und unabhängiger DOP853-Löser), 12 Posen × mit/ohne Scheibe,
  12,4 Mio. Pixel: max. Abweichung r 1,8·10⁻⁴, φ 3,5·10⁻⁵, g 2,4·10⁻⁶, Δt 5,1·10⁻⁴, Himmelsrichtung
  3,4·10⁻⁵ rad (Toleranz 3·10⁻³ bzw. 10⁻⁴ für g).
- Scheibenkante: Liegt der Treffer sehr nahe an r = 12, kann die FP32-Rechnung Scheibe/Himmel anders
  entscheiden als FP64 (2 von 6,2 Mio. Scheibenpixeln, Abstand 1,3·10⁻⁶ bzw. 1,3·10⁻⁵). Der r-Fehler am Rand
  ist unverzerrt (Median ≤ 1 ulp(12) ≈ 10⁻⁶); bei fast seitlicher Sicht erreicht er dort bis 1,6·10⁻⁴, also
  kann die Bande bei a ≈ 1, i ≈ 90° so breit sein.
- Nahe der kritischen Kurve (r₃ ≈ r₄) ist die Mino-Zeit-Parametrisierung schlecht konditioniert. Die
  stabilen Umformungen in `KerrMath.hlsli` halten den Fehler dort klein; er wächst aber mit Annäherung an die Kurve.
- Kameraradius fest bei 20 r_g; Scheibe geometrisch dünn und undurchsichtig. Das Emissionsmodell der
  Hauptansicht ist ein gesetztes Modell, keine Plasmasimulation; die Sättigung der Hauptansicht ist
  eine reine Darstellungsentscheidung.
- FP64-Shaderoperationen sind Pflicht; ohne sie bleibt der Kerr-Modus deaktiviert (die Originalszene läuft weiter).
- Speicher: 8 RGBA32F-Lagen in Fensterauflösung (≈ 265 MB bei 1080p). Sie werden erst beim ersten Einsatz
  des Kerr-Modus angelegt.
