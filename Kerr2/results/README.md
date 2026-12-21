# Kerr im Kugelfeld · Prüfbericht

**Stand 21. Dezember 2026** · Windows x64, Visual Studio 2022 Community, MSBuild 17.11, MSVC 14.41, GeForce RTX 3070, Treiber 621.47. [Build- und Shader-Hashes](SHA256.txt) beziehen sich auf die lokal ausgeführten Dateien einschließlich ihrer Zeilenenden. [Startanleitung](../../README.md) und [verbindliche Tests](../../Kerr-Phase2/Kerr-Phase2/PRUEFUNG.md).

## Abnahme

Alle hier als bestanden aufgeführten Programm- und Checker-Läufe endeten mit Exitcode 0. Die gesonderten Grenzen stehen in der letzten Spalte.

| Prüfung | Implementiert | Ausgeführt | Bestanden | Offen |
| --- | --- | --- | --- | --- |
| Release x64 und Debug x64 | ja | beide | ja | vorhandene Compilerwarnungen, u.a. float-Konversionen |
| Referenzwerkzeuge | unverändert | Selbsttest, Oracle normal und fein, Gegenprobe, Ringe | 5/5 | keine globale Fehlergarantie |
| GPU-Capture | ja | [Release](check.txt), [Debug](debug-check.txt), [GPU-Validierung](gbv-check.txt) | je 40 Pfade, 64 Ereignisse und 2 × 518.400 Pixel | – |
| D3D12 | ja | [Debug](debug-d3d.txt) und [GBV](gbv-d3d.txt) getrennt | 0 Warnungen, 0 Fehler | GBV auf Capture, normale Debug-Schicht zusätzlich im Spieltest |
| Freie Bahnen | ja | [81 RK4](vacuum.txt) und [60 DOP853](sweep.txt) | ja | Rückintegration bezieht sich auf CPU-Endzustände |
| Geometrie | ja | 1.080 Starts, 2.631 Abschnitte, drei Posen, drei Spins, zwei FP64-Sweeps | keine abweichende ID | GPU-Einzelthread-Vollscan mit 21.205 Primitiven überschritt das Windows-Zeitlimit |
| Grenzflächen | ja | [35 unabhängige Fälle](boundary.txt), [Energie](energy.txt) | ja | Startwerte auf FP32 gerundet |
| Controller und Reset | ja | [1234](inputs.txt), [42](seed42.txt), [8675309](seed8675309.txt) | Start ohne Referenzordner, Kamera- und Moduswechsel, reproduzierbarer Reset | geskriptete Eingabehandler, kein manuelles Alt-Tab. Fenstergröße wie bisher fest |
| DXR vor und nach | ja | 64 und 720 Frames, gleiche Hardware und Pose | RGBA bitgleich | – |
| Phase 1 | erhalten | [Checker](old.txt), alle Ansichten, [330 Testschritte](kerr-selftest.txt), [Benchmark](kerr-bench.txt) | 0 fehlerhafte Cachepixel | – |
| Leistung | ja | [Rohdaten](times.csv) | reduzierte Auflösung interaktiv | 60 FPS bei nativen 1080p verfehlt |

## Echte Szene und Pfade

Der Seed 1234 liefert 1.003 Kugelinstanzen mit Translation und gleichförmiger Skalierung. Der Maßstab der Einheitskugel wird einmal als Radius übernommen. Hinzu kommen zwei Bodendreiecke über [−5,101]² und das blaue Netz um (0,6 / 0,01 / 0) mit Radius 0,2. Der Ursprung liegt auf dem Boden. Nach Wegfall kollabierter Dreiecke bleiben 21.205 Primitive. 801 Materialien sind diffus einschließlich Boden, 151 metallisch, 52 Glas, eines emittiert. Der FNV-1a-Wert über die unsortierten Weltprimitive einschließlich IDs vor der Umrechnung lautet `ab22593627805be2`. Der Controller protokolliert denselben gespeicherten Wert vor und nach dem Umschalten. Die statischen Puffer bleiben bestehen. Der Bildvergleich nach Reset ist eine zusätzliche unabhängige Prüfung.

Die linkshändige Kamera blickt entlang +Z, rechts ist +X und oben +Y. Die Abbildung (x,z,y) überführt die physische Basis ins rechtshändige KS-System. Positionen werden vor der Skalierung relativ zum Zentrum (45,8 / 0,9555 / 46,2) gebildet. Bei Seed 1234 entspricht ein Gravitationsradius 0,085 Welteinheiten. Die Suche prüft fünf Kandidaten auf der Sichtlinie zu 1001. Die Bodenhöhe begrenzt den freien Raum konservativ, das Netz liegt weit außerhalb aller Kandidaten. Der Augenpunkt wird nach den Kameraeffekten auf mindestens 3,1 Einheiten Abstand begrenzt. Die Lichtwege dürfen diese Grenze passieren.

**[Pfadprotokoll](scene.txt)** mit 640 × 360, Pixel (320,180), Sample 0, keine Verschiebung der Kamera zwischen flach und Kerr. In A trifft er flach auf 1001, mit Kerr auf den Horizont. Entlang Zeile 180 zeigt die ID-Ansicht im Kerr-Bild 1001 auf x=188…253 und 405…460. Bei den seitlichen Posen D/E/F belegt diese ID 37.828 / 38.447 / 38.133 Pixel. Die im [README](../../README.md) gezeigte Sequenz verwendet parallele Blickrichtungen.

| Pose | Flach | Kerr a*=0,94 |
| --- | --- | --- |
| B | [1002](../images/B-0-1.png) → 430 bei D=136,305 | [1002](../images/B-2-1.png) → 394 bei D=286,924 |
| C | [1000](../images/C-0-1.png) Eintritt 12,3955 → Austritt 47,6895 → Himmel | [1000](../images/C-2-1.png) Eintritt 12,3954 → Austritt 48,4701 → Boden 1003 bei 107,8050 |

In B ändert sich der räumliche Kovektor nach der Reflexion von (−0,8131 / −0,5810 / −0,0374) bis zum zweiten Kontakt auf (−0,9178 / −0,4473 / −0,0249). In C verändert er sich im Glas von (−1,0756 / −1,0753 / 0,0821) auf (−1,0983 / −1,0907 / 0,0792). Die flachen Kontrollen zeigen jeweils konstanten Impuls im freien Abschnitt. Die großen D-Werte am unendlichen Himmel messen nur die Integration bis zur Fernschwelle 65.536, keine endliche Laufzeit aus dem Unendlichen.

## Flacher Materialvergleich

Die Originalszene verwendet 16 Samples pro Frame und Gamma 2. Der gemeinsame Pfad verwendet ein Sample, progressive HDR-Mittelung, Belichtungsfaktor 1,5, x/(1+x) und Gamma 2,2. Der Schalter G behält diese Einstellungen bei. Lambert mit normierter Summe aus Normale und gleichverteilter Einheitsrichtung im alten Shader und Cosinus-Sampling im neuen liefern dieselbe lokale Verteilung. Das ursprüngliche Glas nutzt Schlick, das neue die unpolarisierten Fresnel-Gleichungen und den Indexfaktor bei Transmission.

Der [GPU-Materialtest](../audit/K2Energy.cpp) prüft Metall unabhängig von der Anzeige. Bei senkrechtem Einfall trifft ein Strahl bei x=−1 auf Metall. Ein schwarzer Absorber bei x=−6 mit Radius 0,5 deckt einen Kegel mit sin θ=0,1 um die ideale Reflexion ab. Der alte [DXR-Ausdruck](../../SphereHit.hlsl) addiert einen Vektor der Länge höchstens 0,09 zur Einheitsreflexion. Alle reflektierten Richtungen liegen deshalb im Kegel, der Rotwert ist analytisch null. GGX mit α=0,09 streut über diesen Kegel hinaus. Eine unabhängige Quadratur mit einer Million Intervallen ergibt 0,395805 für F0=0,7 und Himmelsrot 0,75. Der Produktionsshader liefert [0,395725 bis 0,396747](energy.txt) bei drei Seeds mit je 16.384 Pfaden und Standardfehlern um 0,00176.

## Numerik und Grenzen

- [GPU-Rohereignisse](paths.json) mit festem p_T=+1. Maxima für x / p / D in den regulären Fällen 4,12·10⁻⁵ / 7,19·10⁻⁵ / 1,11·10⁻⁴. Kritische Fälle 0,002859 / 0,0001041 / 0,000403. Null falsche Maskenpixel. Die Prüfungen nutzen rtol=2·10⁻⁷ und atol=10⁻⁷, das Spiel 2·10⁻⁶ und 2·10⁻⁷.
- Die schnelle Hülle basiert auf dem dichten Polynom. Gegenüber der Sehne ist der Versatz t(1−t)[rc3+t rc4+t(1−t)rc5]. Damit genügt ¼ max(|rc3|, |rc3+rc4|) + |rc5|/16 plus numerischer Puffer. Der Vergleich mit KS-Zeithülle, feinerer Schrittweite und unabhängigem CPU-Scan steht im [Audit](../audit/README.md). Der Puffer ist kein formaler Intervallbeweis. Frühere Vollscans auf der GPU scheiterten mit 0x887A0006. Die Windows-Zeitlimits blieben unverändert.
- Pro Segment werden bis zu 1.024 Versuche zugelassen, bis zu 126 Ereignisse pro Spielpfad. Nach fünf Interaktionen beginnt kompensiertes Roulette. Kein magenta markierter Pixel in den gespeicherten Endbildern. Das ist keine Zählung aller Zwischenframes. Ein einzelner Compute-Dispatch verfolgt alle Bounces. Es gibt keine separate Arbeitsliste und keine Messung ihres potenziellen Nutzens.
- Lambert verwendet Cosinus-Sampling. Die Metallfarbe liefert F0, Fuzz wird als GGX-Alpha interpretiert. Glas ist verlustfrei. In überlappenden Glasvolumen gewinnt die kleinste ID. Transmission erhält einmal (n_alt/n_neu)². Die statische Quelle wird einmal mit g⁴ gewichtet. Die drei Schätzungen für die Plattentransmission liegen zwischen 0,92371 und 0,92853 bei Standardfehlern um 0,002 und Soll 12/13. Die unabhängigen Teilprüfungen stehen in [Energie](energy.txt) und [Grenzfälle](../independent/README.md).
- Die Kontaktsuche isoliert Vorzeichenwechsel und innere Extrema in acht Teilintervallen des akzeptierten Schritts. Extrem nahe benachbarte Mehrfachnullstellen und subpixelbreite Bildordnungen bleiben empfindlich. Die Glasansicht zeigt bei 64 spp noch Rauschen. Die Ausgabe ist keine Spektralsimulation.

## Laufzeiten


Release, Seed 1234, vertikales Sichtfeld 45° außer beim Zoom, Ausgabe 1920 × 1080, Present(0), verstecktes Fenster. Je Zelle Median / p95 in ms. GPU-Zeitstempel über Queue-Frequenz, Gesamtzeit inklusive CPU-Arbeit, Present und Fence. Die gemeinsame Szene rechnet 1 spp je Frame, DXR 16 spp. Interne Auflösung 480 × 270 für die Zeilen 1–6. 120 Aufwärmbilder und 600 Messbilder. Für die native Pose A wurden wegen über 200 ms pro Bild 8 Aufwärmbilder und 64 Messbilder verwendet. Daten stehen in [times.csv](times.csv), negative Sampleindizes kennzeichnen das Aufwärmen.

| Lauf | GPU | Gesamt | Present |
| --- | --- | --- | --- |
| 0 · Original DXR 1080p | 9,95 / 12,04 | 10,49 / 12,53 | 0,26 / 0,47 |
| 1 · A flach | 5,29 / 6,54 | 6,09 / 7,90 | 0,34 / 0,57 |
| 2 · A seitlich mit Zoom | 16,59 / 21,17 | 17,52 / 22,15 | 0,38 / 0,57 |
| 3 · B Spiegel | 6,45 / 11,34 | 7,56 / 12,37 | 0,36 / 0,56 |
| 4 · C Glas | 24,33 / 27,18 | 25,19 / 28,19 | 0,39 / 0,61 |
| 5 · A progressiv | 15,51 / 19,46 | 16,49 / 21,70 | 0,40 / 0,58 |
| 6 · A immer Sample 0 | 15,31 / 18,26 | 16,21 / 19,34 | 0,41 / 0,60 |
| 7 · A nativ 1080p | 208,63 / 221,87 | 209,56 / 222,58 | 0,41 / 0,61 |

A benötigt für die ersten 16 / 64 Samples 0,262 / 1,039 s bei 480 × 270 und 3,339 / 13,435 s bei nativer Auflösung. Der Renderer speichert nur den HDR-Mittelwert. Die erste Wechselwirkung wird mit jedem Sample neu berechnet. Das Fenster skaliert kleinere Bilder per Nearest Neighbour. Eine höhere Bildschirmauflösung oder mehr akkumulierte Samples erhöhen die Bildrate nicht.

Die rekonstruierte Ausgangsversion vor der Integration benötigte für DXR 11,04 / 12,13 ms GPU und 11,61 / 12,72 ms Gesamtzeit. Das Phase-1-Schwenkszenario lag bei 4,40 / 5,04 ms GPU und 4,88 / 5,85 ms gesamt. Auf dem abschließenden Build waren es 4,56 / 5,22 und 5,21 / 7,43 ms. [Phase-1-Protokoll](kerr-bench.txt) und [Rohdaten](kerr-bench.csv). Die Läufe erlauben keine Aussage über die Signifikanz dieser Zeitunterschiede. Die Diagnoseläufe mit 16 Samples vor und nach der Hülländerung liefen teilweise neben anderen Prüfungen. Sie eignen sich nicht für einen belastbaren Beschleunigungsfaktor.

## Wiederholen

Zusätzlich zu den Befehlen im [README](../../README.md) nach dem Release-Build in PowerShell 7 aus dem Repo-Ordner ausführen. Für die eigenständigen Programme werden MSVC, für die beiden unabhängigen CPU-Verfahren zusätzlich uv, NumPy und SciPy benötigt.

```powershell
Invoke-KerrRun "--kerr2-bench $out/bench"
Invoke-KerrRun "--kerr-capture $out/phase1"
python Kerr-Auftrag/check_gpu.py "$out/phase1"
Invoke-KerrRun "--kerr-selftest $out/oldtest"
Invoke-KerrRun "--kerr-bench $out/kerrbench"
pwsh -File Kerr2/Probe.ps1 -Python python
python Kerr2/independent/run.py
python Kerr2/independent/vacuum.py
pwsh -File Kerr2/audit/energy.ps1
.\Kerr2\audit\build.cmd
.\Kerr2\audit\sweep.cmd
pwsh -File Kerr2/audit/run.ps1 -Scene "$out/bilder"
```

Debug mit getrenntem Ausgabeordner bauen. Für das Debug-Programm MAMAS_D3D_LOG auf eine frische Datei setzen. Für den getrennten GPU-Validierungslauf zusätzlich MAMAS_GPU_VALIDATION=1 setzen. Instrumentierte Läufe gehen nicht in die Leistungstabelle ein.
