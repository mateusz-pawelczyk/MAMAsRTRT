# MAMAsRTRT

Ein begehbares Kugelfeld mit einem rotierenden Schwarzen Loch, gerendert in C++ und HLSL unter DirectX 12. Lauf seitlich am Loch vorbei, suche es im Spiegel oder schau durch Glas. Mit **G** kannst du an derselben Stelle die Gravitation abschalten.

| Flache Raumzeit | Kerr, Spin 0,94 |
| --- | --- |
| ![Matte Kugel im ursprünglichen Feld](Kerr2/images/A-0-0.png) | ![Die gleiche Kugel umgibt den Schatten](Kerr2/images/A-2-0.png) |

Beide Bilder stammen aus dem gemeinsamen Renderer. Kamera, Instanzen, Materialien, Belichtung und Samplesequenz sind gleich. Das braune Band rechts im Vergleich ist das verzerrte Bild der matten Kugel **1001**. Die Objektansicht macht ihre Herkunft sichtbar.

| Flach | Schwarzschild, Spin 0 | Kerr, Spin 0,94 |
| --- | --- | --- |
| ![Zielkugel orange](Kerr2/images/A-0-1.png) | ![Ring ohne Rotation](Kerr2/images/A-1-1.png) | ![Ring mit Rotation](Kerr2/images/A-2-1.png) |

## Bauen und starten

Du brauchst Windows x64, Visual Studio 2022 mit **Desktopentwicklung mit C++**, MSVC v143, Windows SDK und eine DXR-fähige Grafikkarte. Die Kerr-Shader benötigen FP64-Unterstützung. Getestet auf einer GeForce RTX 3070. Öffne eine **Developer PowerShell for VS 2022** im Repo-Ordner.

```powershell
msbuild .\D3D12HelloTriangle.vcxproj /m /p:Configuration=Release /p:Platform=x64
if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }
.\bin\x64\Release\D3D12HelloTriangle.exe --kerr2
```

Der historische Dateiname gehört zum Projekt. Starte die EXE aus dem Repo-Ordner. Die Anwendung lädt die HLSL-Dateien zur Laufzeit und verwendet die DXC-DLLs neben der EXE. Python und Prüfdaten brauchst du nur für die Tests.

- **Ohne Argument** startet das ursprüngliche DXR-Kugelfeld mit zufälligem Seed. **J** öffnet dieselbe Welt im gemeinsamen Renderer.
- **`--kerr2`** startet direkt in Pose A mit Seed 1234. Ein anderer Seed lässt sich über `$env:MAMAS_SEED='42'` setzen. Mit `Remove-Item Env:MAMAS_SEED` entfernst du die Vorgabe.
- **`--kerr`** öffnet die [separate Kerr-Simulation](Kerr/README_Kerr.md) mit Akkretionsscheibe, Frequenz- und Laufzeitansichten.

## Erste Runde

Drücke **1**, dann **V**. Orange zeigt alle primären Treffer auf dieselbe Kugel. Mit **0** erhältst du Schwarzschild, mit **9** den Referenzspin 0,94. Gehe mit **A** oder **D** seitlich und beobachte den Ring. **G** wechselt zwischen gekrümmter und flacher Ausbreitung. Für die beleuchtete Ansicht schalte mit **V** weiter bis *Light* und bleib kurz stehen, damit sich das Bild beruhigt.

| Pose | Ohne Gravitation | Mit Kerr |
| --- | --- | --- |
| **2** · Spiegel 1002 | ![Flache Reflexion](Kerr2/images/B-0-0.png) | ![Schwarzes Loch im Metall](Kerr2/images/B-2-0.png) |
| **3** · Glas 1000 | ![Flacher Glasweg](Kerr2/images/C-0-0.png) | ![Gekrümmter Glasweg](Kerr2/images/C-2-0.png) |

Die Pfade lassen sich mit **I** in `k2-inspect.txt` nachlesen. Für den Pixel in der Bildmitte protokolliert der Shader pro Kontakt ID, Aktion, Position, kumulative Kerr-Schild-Zeit, Impulse, Brechzahl, Fresnel-Anteil, Frequenzverhältnis und Schrittzähler. **D** bedeutet diffuse Streuung, **M** Metall, **T** Transmission, **R** Glasreflexion, **I** Totalreflexion und **H** Ende. Die Ereignisklasse unterscheidet Oberfläche (1), Horizont (2), Himmel (3) und ungelösten Weg (4).

### Seitenschritt

Drei parallele Blickrichtungen mit je 0,495 Welteinheiten Abstand. Die kleine Vordergrundkugel verdeckt jeweils einen anderen Teil des Bildes von Objekt 1001.

| Links | Mitte | Rechts |
| --- | --- | --- |
| ![Links](Kerr2/images/D-2-1.png) | ![Mitte](Kerr2/images/E-2-1.png) | ![Rechts](Kerr2/images/F-2-1.png) |

### Steuerung

| Tasten | Funktion |
| --- | --- |
| F1 · Esc | Hilfe · Beenden |
| J · K | Gemeinsames Feld / DXR · separate Kerr-Ansicht an/aus |
| WASD · Maus | Bewegen · Blick drehen |
| Shift · Leertaste · Strg | Sprint · Sprung · Ducken oder Rutschen |
| C halten + Mausrad · F · R | Zoom · Flugmodus · ursprünglicher Startpunkt |
| 1 / 2 / 3 | Zielkugel · Spiegel · Glas |
| G · ← / → · 0 / 9 | Gravitation · Spin in 0,05-Schritten · Spin 0 / 0,94 |
| V · H · I | Licht / IDs / Treffer / Aufwand · Infoleiste · Pixelpfad speichern |
| U | Interne Kantenlänge zwischen ¼, ⅛, voller und halber Bildschirmgröße wechseln |

Das Fenster ist randlos auf dem Hauptmonitor. Standardmäßig wird ein Viertel der Bildschirmbreite und -höhe berechnet. Das entspricht bei 1920 × 1080 intern 480 × 270. Jeder Lichtdurchlauf liefert ein neues Sample pro Pixel. Bei Stillstand mittelt der Renderer lineare HDR-Werte vor der Tonwertabbildung. Magenta kennzeichnet einen aktuell ungelösten Weg.

## Was wird simuliert?

Die DXR- und Compute-Pfade lesen dieselben Instanzen. Die Szene umfasst 1.003 analytische Kugeln, zwei endliche Bodendreiecke und das Netz der blauen Leuchtkugel. Das Loch liegt im zentralen Feld. Seine Achse zeigt nach oben. Der Spieler wählt eine Folge ruhender Beobachterpositionen. Die Körper sind stationär gehalten, ihre Masse und die Kräfte ihrer Aufhängung bleiben unberücksichtigt.

Der Compute-Shader integriert die Hamilton-Gleichungen rückwärts in ausgehenden kartesischen Kerr-Schild-Koordinaten. Im Glas gilt die Gordon-Metrik. Ein BVH liefert mögliche Treffer entlang der gekrümmten Bahn. Die früheste Wechselwirkung bestimmt den nächsten Abschnitt. Dazu gehören auch Strahlen, die zum selben Objekt zurückkehren. Die Farben sind lineare RGB-Kanäle mit bolometrischem Faktor g⁴. Die Simulation enthält keine spektralen Materialdaten.

| Einstieg in den Code | Aufgabe |
| --- | --- |
| [K2World.cpp](Kerr2/K2World.cpp) · [K2BVH.cpp](Kerr2/K2BVH.cpp) | Welttransformation, Kamera, Posen, Szenenindex |
| [K2Physics.hlsli](Kerr2/K2Physics.hlsli) · [K2Trace.hlsli](Kerr2/K2Trace.hlsli) | Metrik, Grenzflächen, adaptive Integration und Schnittsuche |
| [K2Scatter.hlsli](Kerr2/K2Scatter.hlsli) · [K2Render.hlsl](Kerr2/K2Render.hlsl) | Materialmodelle, Lichttransport, Diagnosen |
| [K2GPU.cpp](Kerr2/K2GPU.cpp) | DXC, Ressourcen, GPU-Zeitstempel und Readback |

## Prüfstand und Grenzen

[Messwerte, Rohfehler und Testprotokolle](Kerr2/results/README.md)

Die 40 vorgegebenen GPU-Pfade mit 64 Ereignissen und beide Masken mit jeweils 518.400 Pixeln bestanden in Release, Debug und mit GPU-Validierung. Ein unabhängiger CPU-Scan ohne BVH bestätigte die Objekt-IDs von 2.631 Abschnitten aus 1.080 realen Startstrahlen. Diese Stichproben sind keine globale Fehlergarantie.

Die Bilder oben zeigen 640 × 360 bei 64 Samples pro Pixel, die ID-Ansichten jeweils einen Strahl pro Pixel. Besonders an Glaskanten bleibt sichtbares Rauschen. Die optischen Modelle sind idealisiert. Eine exakte Entscheidung unmittelbar am Grenzwinkel ist durch die gerundeten Startdaten begrenzt. Auf der RTX 3070 dauerte ein Bild in Pose A im Median 16,49 ms bei intern 480 × 270 und 209,56 ms bei nativen 1920 × 1080. Das Ziel von 60 FPS bei nativen 1080p bleibt offen.

## Reproduzieren und prüfen

Die folgenden Befehle verwenden das gebaute Spiel und erzeugen ein frisches Ausgabeverzeichnis. Für den GPU-Checker genügt Python 3 mit Standardbibliothek.

```powershell
$exe = (Resolve-Path .\bin\x64\Release\D3D12HelloTriangle.exe).Path
$out = "../k2runs/run-$(Get-Date -Format yyyyMMdd-HHmmssfff)"
New-Item -ItemType Directory -Path $out | Out-Null
function Invoke-KerrRun([string]$options) {
    $proc = Start-Process $exe -ArgumentList $options -WindowStyle Hidden -Wait -PassThru
    if ($proc.ExitCode -ne 0) { throw "Renderer meldet Exitcode $($proc.ExitCode)" }
}
Invoke-KerrRun "--kerr2-capture $out/gpu"
python .\Kerr-Phase2\Kerr-Phase2\check_gpu.py "$out/gpu"
if ($LASTEXITCODE -ne 0) { throw "GPU-Vergleich fehlgeschlagen" }
Invoke-KerrRun "--kerr2-test $out/controller"
Invoke-KerrRun "--kerr2-shots $out/bilder 64"
```

Ohne Samplezahl liefert `--kerr2-shots` einen schnellen Vergleich der ersten Treffer. Mit Samplezahl entstehen Ansichten A bis C und drei seitlich versetzte Bilder D bis F. Im Dateinamen bezeichnet die mittlere Zahl flach (0), Schwarzschild (1) oder Kerr (2). Die letzte Zahl steht für Licht (0), Objekt-ID (1) oder Trefferfarbe (2). `--kerr2-bench <Ordner>` protokolliert Zeitmessungen separat.

Weitere Details stehen im [Prüfprotokoll](Kerr2/FORTSCHRITT.md), in den [unabhängigen Pfadtests](Kerr2/audit/README.md), den [Grenzfällen](Kerr2/independent/README.md) und im [physikalischen Vertrag](Kerr-Phase2/Kerr-Phase2/PHYSIK.md). Die eingefrorenen [Abnahmekriterien](Kerr-Phase2/Kerr-Phase2/PRUEFUNG.md) bleiben maßgeblich.
