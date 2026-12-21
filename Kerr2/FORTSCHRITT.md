# Phase 2 · Fortschritt (Kerr im Kugelfeld)

Auftrag: `Kerr-Phase2/Kerr-Phase2/AUFTRAG.md` (das ZIP wurde eine Ebene tiefer entpackt als im README beschrieben;
die Prüfbefehle laufen deshalb mit `.\Kerr-Phase2\Kerr-Phase2\...`).

## Aktueller Stand

[README und Bedienung](../README.md) · [Prüfbericht und Messdaten](results/README.md) · [Kritische Gegenproben](independent/README.md)

Release und Debug gebaut, integrierte GPU-Prüfung mit und ohne GPU-Validierung grün. ID-Diagnose und beleuchtete Posen A/B/C sowie Seitenschritte D/E/F sind reproduzierbar. Die nachfolgenden Notizen halten den Verlauf einschließlich inzwischen behobener Probleme fest. Das native Leistungsziel bleibt offen.

## Architektur

- Gemeinsame CPU-Instanzen und Material-IDs, eigenes DX12-Compute-Backend, mediangeteilter BVH über sortierte Primitive. Beide alten Pfade bleiben separat erreichbar.
- Ausgehende kartesische KS-Koordinaten und Dormand–Prince 5(4) mit dichter Ausgabe vierter Ordnung. Die schnelle Hülle begrenzt die Abweichung des tatsächlich geschnittenen Polynoms von der Sehne. Flag 64 reaktiviert die KS-Zeithülle zum Vergleich.
- Grenzflächen im örtlichen Ruhesystem, FP64 für die kritische Diskriminante, kompensiertes Roulette und progressive HDR-Mittelung. Keine zeitliche Wiederverwendung bei Bewegung.

## Übernahme 21.12.2026
Branch fix/rng-and-glass, lokale Änderungen gesichert unter ../vor-k2-20261221123143 (Patch, bin und Kerr-Ordner). RTX 3070, Treiber 621.47. CPU-Referenz und Checker-Selbsttest Exit 0. Vorhandene Architektur bleibt, K2Trace korrigiert u.a. Endpunkt- und Ebenendurchgänge. DXR hat 1003 skalierte Einheitskugeln, Boden ID 1003 und blaues Netz ID 1004. J wechselt künftig ins Feld. Als Nächstes GPU-Build und echter Vergleich über --kerr2-shots.

## Erstes Feldbild und GitHub-Zwischenstand
MSBuild 2022 x64 Release Exit 0. bin/x64/Release/D3D12HelloTriangle.exe --kerr2-shots ../k2runs/preview Exit 0. Seed 1234, Welt-FNV64 ab22593627805be2, 21205 Primitive nach Entfernen kollabierter Dreiecke, Zentrum (45.8, .9555, 46.2), Maßstab .085. Trefferfarben flach 1.40 ms, Schwarzschild 5.66 ms, Kerr .94 6.51 ms bei 640x360 (Einzelbilder). ID 1001 wird zum Ring. Standalone-GPU-Lauf 40/64 und beide Masken bestanden. Offen sind integrierte Abnahme, Gegenproben und Performance. Nachträgliche ausdrückliche Nutzerfreigabe für Branch-Push.

## Integration, Lichttransport, Gegenbeispiele
Branch codex/kerr-phase2, GitHub-Zwischenstand 3cae3d8. Spätere Änderungen lokal. ../k2runs/lit und dense (16 spp) enthalten echte A/B-Aufnahmen, jeweils Exit 0. Mitte B Spiegel 1002 zu 430 flach bzw. 394 Kerr. C Glas 1000 TT, Himmel bzw. Boden. Neue Hülle über dichte Interpolation statt extrem loser Ellipsoidhülle in Glas. ../k2runs/123927961 integrierte GPU 40/64, null Maskenfehler, Exit 0. Gegenprobe: 1080 Strahlen, 2631 Segmente, CPU ohne BVH keine ID-Abweichung. Weitere Funde: identischer Spiegelkontakt auf Dreieckdiagonale wiederholt (Kerr2/independent/run.py) und 49 offene Pixel in Sample 16 von C (interne Reflexionen, ../k2runs/inspect/scene.txt). Orientierte Kanten und Startseite des Nachbarn korrigiert, Ressourcenlimit auf 126 mit kompensiertem Roulette angehoben. Erneute Abnahme folgt.

## Spielbuild und README
GitHub 669d6da, danach Infoleiste, F1, kritischer Fresnel-Diskriminant in FP64 und reproduzierbare DXC-Auslieferung. Frisches git-Archiv in ../k2runs/clean mit MSBuild x64 Release gebaut, Exit 0. Laufzeitordner ohne Referenzen, --kerr2-test mit Seeds 1234/42/8675309 je Exit 0. ../k2runs/final enthält 64-spp-Aufnahmen (kein offener Pixel in den gespeicherten Endbildern), integrierten Release-, Debug- und GPU-Validierungsvergleich 40/64 und beide Masken, Phase-1-Checker und 330 Schritte Selbsttest, Energieaudit, Benchmarks. Alle Exit 0. D3D12 je eine Warnung 1328 für alten Scratchbuffer, kein Fehler. Restfall: y=2/3 führt im flachen Glas nach mehreren internen Reflexionen zu einem Klassifikationswechsel. Nächster Schritt ist der Erhalt des Stoßparameters.

## Abschließende Wiederholung
README-Zwischenstand 6a41519. Danach die wiederholte TIR im flachen kugelförmigen Medium über die Erhaltung des tangentialen Impulses stabilisiert, 35/35 Zusatzfälle bestanden. Scratchbuffer auf COMMON umgestellt, Debug und GPU-Validierung jetzt 0 Fehler und 0 Warnungen. Endgültige Ausgaben lokal ../k2runs/verified und ../k2runs/audit-125021504, Ausgangsvergleich ../Baseline-124131/pre. Original nach 64 und 720 Frames bitgleich. Prüfergebnisse und Reproduktion in results/README.md. 208,63 ms GPU-Median bei nativer Berechnung. Für den nächsten Optimierungsschritt lohnt sich eine Aufteilung der langen Glaspfade in eigene Dispatches mit kompakten Arbeitslisten. Bei weiteren Änderungen zuerst gegen die archivierten Pfade und den CPU-Scan prüfen.

## Flacher Metallvergleich
Der ergänzte Test in Kerr2/audit/K2Energy.cpp misst die GGX-Streuung außerhalb des alten Fuzz-Kegels mit einem Absorber. Drei GPU-Mittelwerte innerhalb eines Standardfehlers der Quadratur, Exit 0. Renderer und Shader gegenüber 98ee933 unverändert. Messungen und Grenzen in results/README.md.
