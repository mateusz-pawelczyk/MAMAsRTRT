# Kerr in MAMAsRTRT

Implementiere einen interaktiven Kerr-Modus im bestehenden DirectX-12-Renderer. Ich will zwischen meiner ursprünglichen Szene und einem rotierenden Schwarzen Loch umschalten können. Im Kerr-Modus möchte ich an denselben Bildpunkten sehen und messen, welche Lichtwege zu welchem Bild führen.

## Arbeitsweise

Baue auf dem aktuellen optimierten Stand auf. Halte den Zustand des Arbeitsverzeichnisses, den funktionierenden Build-Befehl und einen kurzen vergleichbaren Lauf der ursprünglichen Szene fest. Erhalte laufende und fremde Änderungen. Kein Push oder Reset. Die Dateien in diesem Auftragsordner dienen zur Prüfung und gehören nicht in die Produktiv-Binärdatei.

Nutze Ultracode dort, wo getrennte Arbeit einen Vorteil bringt. Lass einen Prüfer unabhängig die Physikkonventionen und schwierige Testfälle herleiten. Ein weiterer kann parallel die D3D12-Ressourcen, Synchronisation und Messmöglichkeiten prüfen. Die Verantwortung für Integration und Ergebnis bleibt bei dir. Pro Datei gibt es jeweils nur einen Bearbeiter. Entscheide die Architektur anhand des jetzigen Codes. Erkläre sie kurz und gehe direkt zur Implementierung über.

Prioritäten in dieser Reihenfolge

1. Korrekte Lichtwege und reproduzierbare Messungen.
2. Erhalt der bisherigen Szene und zuverlässige Bedienung.
3. Flüssige Darstellung bei Bewegung und überzeugende Bildqualität.

## Erste interaktive Fassung

- Verfolge pro Pixel Nullgeodäten rückwärts in der stationären Kerr-Vakuummetrik. Berücksichtige eine lokale orthonormale Kamerabasis, Umkehrpunkte und höhere Bildordnungen. Schatten und Linsenwirkung ergeben sich aus der Bahn. Verzichte auf gemalte Ringe und Bildschirmverzerrungen als Ersatz für die Integration.
- Beginne mit der festen Testkamera aus PRUEFUNG.md. Erlaube danach interaktive Änderungen von Spin und Inklination, eine Rückkehr zur Referenzpose und einen Wechsel der Ansichten. Verwende für die erste Fassung den Bereich a* von 0 bis 0,99 und i von 3° bis 89°. Der Kameraradius darf zunächst fest sein.
- Zeige ein beschriftetes oder eindeutig orientiertes Himmelsgitter ohne Scheibe, eine leuchtende opake Testscheibe mit umlaufendem Leuchtfleck und getrennte Ansichten für Frequenzverhältnis und Laufzeit. Stelle bei Bedarf numerisch offene Strahlen in einer Diagnosefarbe dar. Die Scheibenemission ist ein erklärtes Modell. Schaffe eine attraktive Hauptansicht mit sauberer Belichtung und ruhigen Kanten. Halte Diagnosefarben und Rohdaten davon getrennt.
- Der Fleck hat sein Zentrum bei 8 r_g. Werte ihn bei der Emissionszeit aus. Erlaube Pause und einen direkten Vergleich mit eingefrorener Emission bei derselben Empfangsphase. Vermeide Geisterbilder durch alte Akkumulationsdaten.
- Für diesen ersten Auftrag bleiben die ursprünglichen Kugeln im ursprünglichen Modus. Eine gemeinsame Szene mit gekrümmten reflektierten und gebrochenen Strahlen ist eine eigene Erweiterung. Dasselbe gilt für freie Fallkameras und die numerische Evolution von Plasma.

## Umsetzung und Abnahme

1. Prüfe bei Spin null zunächst die Schattenmaske. Integriere danach Kerr und die Scheibe. Erzeuge die drei echten Shader-Ausgaben nach PRUEFUNG.md und vergleiche sie mit dem gelieferten Prüfprogramm. Halte Referenzdaten und Grenzwerte unverändert. Untersuche Abweichungen physikalisch und numerisch. Keine fallbezogenen Sonderwerte.
2. Prüfe das native Release-Programm und betrachte die gerenderten Bilder selbst. Teste mehrfaches Umschalten, Änderungen der Kamera und die Rückkehr zur Referenzpose. Prüfe in einem separaten Lauf mit D3D12-Debug-Layer auf neue Fehler. Optimiere erst nach einem korrekten Ausgangsbild. Vergleiche jede wesentliche Optimierung gegen dieselben Tests.
3. Miss auf der tatsächlich verfügbaren Hardware nach Warm-up die Bildzeiten bei einer reproduzierbaren Änderung der Inklination und bei fester Kamera mit animierter Quelle. Trenne vollständige Neuberechnung und Wiederverwendung. Nenne interne Auflösung, GPU, Messmethode, Stichprobengröße, Median und p95. 1080p60 ist ein Ziel. Dokumentiere die erreichte Leistung auch dann, wenn sie darunter liegt.
4. Lass einen frischen Prüfer die Änderungen gegen diese Anforderungen prüfen. Er soll konkrete Gegenbeispiele und reproduzierbare Fehler suchen. Behebe bestätigte Probleme und wiederhole die betroffenen Prüfungen.

Arbeite bis zum ausführbaren Ergebnis. Zeige im Abschlussbericht die Bedienung, Build- und Testbefehle mit Exitcodes, die Ausgabe von check_gpu.py, die Bilder bzw. ihre Pfade, Messungen und offene Grenzen. Wenn ein Test an fehlender Hardware oder Umgebung scheitert, erledige alle unabhängigen Schritte und nenne die fehlende Evidenz ausdrücklich. Unterscheide implementiert, ausgeführt und bestanden.
