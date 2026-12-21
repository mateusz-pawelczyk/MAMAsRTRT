# Abnahme der gemeinsamen Szene

Die numerischen Prüfungen sind ein reproduzierbarer Mindestnachweis. Sie ersetzen weder eine laufende interaktive Szene noch einen unabhängigen Gegenversuch. Verändere die eingefrorenen Fälle, Referenzen, Toleranzen und alten Prüfprogramme nicht, um einen Test zu bestehen. Bei einem belegbaren Fehler in der Referenz separat das Gegenbeispiel, unabhängige Rechnung und Rohabweichung melden.

## 1 · Zuerst die Werkzeuge prüfen

Pfade ab dem Repo-Ordner, in dem `Kerr-Phase2` liegt. Der Vergleich benötigt nur Python 3 mit Standardbibliothek. Die FP64-Nachrechnungen benötigen NumPy und SciPy. Nutze eine geeignete vorhandene Python-Umgebung oder eine lokale virtuelle Umgebung. Keine Zuschaltung von `python -O`, da die Physiktests auch `assert` verwenden.

```powershell
python .\Kerr-Phase2\check_gpu.py --selftest
python .\Kerr-Phase2\Referenz\oracle.py --check
python .\Kerr-Phase2\Referenz\oracle.py --fine --check
python .\Kerr-Phase2\Referenz\gegenprobe.py
python .\Kerr-Phase2\Referenz\ringe.py
```

- `oracle.py` löst die Hamilton-Gleichungen mit DOP853, komplexen räumlichen Ableitungen, dichter Ausgabe, Suche nach Minima und geklammerten Schnittstellen. `--fine` verkleinert die maximale Schrittlänge von 0,24 auf 0,065 und verschärft die Toleranzen.
- `gegenprobe.py` propagiert separat mit RK45 in Koordinatenlaufzeit, kovarianter optischer Metrik, analytischen Ableitungen, Christoffel-Beschleunigung und einer über Eigenvektoren konstruierten lokalen Basis. Es sucht eigene Ereignisse und nutzt lokale Richtungen für Snell. Nur die separaten Funktionstests rufen Formeln der ersten Implementierung für den Vergleich auf.
- `ringe.py` löst den rotationssymmetrischen Test über eine weitere, unabhängige eindimensionale Quadratur. Die Abbildung in diesem Dokument zeigt die berechneten Klassen. Sie ist kein Screenshot aus MAMAsRTRT.
- Diese kleinen CPU-Programme decken die vorgegebenen Fälle ab. Keines ist ein allgemein zertifizierter Schnittlöser. Insbesondere können gewöhnliche Solver-Ereignisse mehrere Durchgänge innerhalb eines Schrittes übersehen [16]. Härtefälle eigens verfeinern und zusätzliche Fälle unabhängig erzeugen.
- Bei Erstellung mit NumPy 2.3.5 und SciPy 1.17.0 wurden 40 Fälle und 64 Ereignisse geprüft. Verschärfte Integration änderte die geloggten Komponenten maximal um rund $1.21\cdot10^{-9}$. Die zweite Methode ergab dieselben Ereignisse, maximal $2.17\cdot10^{-9}$ Positionsdifferenz in Norm, $7.65\cdot10^{-11}$ Impulsdifferenz und $3.60\cdot10^{-10}$ Laufzeitdifferenz. Diese Zahlen sind CPU-Konsistenzmessungen auf festen Fällen, keine globalen Fehlergrenzen. **Für Phase 2 liegen im Paket keine GPU-Messungen vor.**

## 2 · Echte GPU-Ausgaben

Implementiere eine lokale Exportoption im Renderer, z. B. `--kerr2-capture <Pfad>`. Ein Hostadapter darf die endliche Szenenliste, Teststrahlen und branchenspezifischen Samplingvorgaben bereitstellen und rohe Ergebnisse nach GPU-Fence serialisieren. Der eigentliche Produktionspfad muss dieselben Bahngleichungen, lokalen Basen, BVH-Kandidaten, Schnittverfahren und Grenzflächenroutinen verwenden. Ein reiner Testshader mit eigener Lichtwegberechnung, CPU-Nachberechnung fehlender Daten, Kopieren von Sollwerten oder Fallnamen im Physikcode entwerten die Prüfung. Testeingabe ist ausschließlich `Referenz/faelle.json` und die unten definierte Kamera. Prüfe mindestens einmal, dass der Produktionsbuild ohne die Referenzdateien interaktiv läuft.

Im frisch geleerten **eigenen Ausgabeordner** müssen `paths.json`, `flat.u8` und `ring.u8` entstehen. Keine fremden Dateien löschen. Bei fehlgeschlagenem Lauf keine alten Ausgaben verwenden. Prüfe Zeitstempel bzw. Lauf-ID, Build- und Shader-Hash.

```powershell
python .\Kerr-Phase2\check_gpu.py .\captures-phase2
$LASTEXITCODE
```

Exitcode 0 im normalen Vergleich bedeutet bestanden, 1 bedeutet Abweichungen, 2 fehlerhafte Eingaben. `--selftest` überprüft nur den Checker mit konstruierten Eingaben. Wiederhole mit dem finalen Release und einem getrennten Lauf mit D3D12-Debug-Layer.

### Eingabe der 40 Strahlen

- `M` und `a` wie in PHYSIK.md. `x0` ist die räumliche Position im ausgehenden KS-System. `d0` ist ein vor dem Start zu normierender lokaler Vektor in Richtung der Rückwärtsverfolgung. Dabei $p_T=+1$. Ohne `inside` beginnt der Strahl im Vakuum, sonst in dem angegebenen Glas. Zeitbeginn ist null.
- Die Objektliste enthält Koordinatenkugeln `C`, `radius` oder ein endliches Quadrat `plane_z` mit $|X|,|Y|\le$ `extent`. Das Quadrat kann aus zwei Dreiecken bestehen, in beiden Fällen gleiche ID. Die Familie `stop` markiert einen absorbierenden Messtreffer, `mirror` den idealen Spiegel und `glass` verlustfreies Glas mit `ior`. Der Rand `sky` ist hier eine endliche, zentrierte **euklidische Koordinatenkugel** mit Radius 32. `bh` entsteht erst am Kerr-Horizont. Der Horizont lässt sich als $ (X^2+Y^2)/(r_+^2+a^2)+Z^2/r_+^2=1 $ lokalisieren. Auch ein analytisch bekannter Einfang muss für den Test Ort, kovarianten Impuls und Laufzeit dort angeben. Bei $M=0$ existiert kein Horizont.
- `branches` bestimmt nur an Glasgrenzen die gewünschte Wahl (T Transmission, R Reflexion). Pro Glaskontakt genau ein Zeichen verbrauchen. Totalreflexion erzwingt I, auch bei vorgegebenem T. Im normalen Spiel bleiben echte Samplinggewichte und Wahrscheinlichkeiten aktiv. `max_events` beendet die absichtlich eingefangene flache TIR-Probe nach zwei Kontakten. Sonst bis zum ersten terminalen Treffer.
- Jeder Pfad verwendet dieselbe Skalierung und dieselben Achsen wie in PHYSIK.md. Führe für den Test keine beliebige Impulsrenormierung pro Segment ein. Bei abweichender interner Darstellung die Ausgaben auf $p_T=+1$ und die vereinbarten Achsen zurücktransformieren.

### Ausgabe der Strahlen

`paths.json` ist eine UTF-8-Liste von Objekten mit `name` und `events` analog zur Struktur von `Referenz/soll.json`. Reihenfolge der Fälle beliebig, Ereignisse in lückenloser zeitlicher Reihenfolge. Jedes Ereignis enthält folgende Felder.

| Feld | Inhalt |
|---|---|
| `id` | Tatsächliche Objekt-ID als String, alternativ `sky` oder `bh` |
| `action` | H für terminal, M für idealen Spiegel, T oder R für Glas, I für Totalreflexion |
| `x` | Drei KS-Raumkoordinaten am Ereignis, vor numerischem Offset |
| `pin`, `pout` | Je drei **räumliche kovariante** Impulskomponenten davor und danach. Bei H identisch |
| `dt` | Kumulative positive KS-Laufzeit ab Auge, in $GM/c^3$ bzw. gleicher Einheit im flachen Test |
| `n` | Brechzahl nach der Entscheidung |
| `R` | Lokale unpolarisierte Fresnel-Leistungsreflexion auch beim erzwungenen T. M und I geben 1, H gibt 0 |
| `g` | Frequenzverhältnis Auge zu hypothetischer statischer Quelle am Trefferort. Bei H am Horizont JSON `null` |

**Absolute Toleranzen** für die jeweiligen Komponenten. Kein falscher Treffer, keine fehlende oder zusätzliche Wechselwirkung, keine ungültige Zahl.

| Fälle | x | pin / pout | dt | n | R | g |
|---|---:|---:|---:|---:|---:|---:|
| 38 reguläre Fälle | 0,003 | 0,0005 | 0,005 | 0,000001 | 0,0001 | 0,0001 |
| `ring-higher` und `ring-high-gap` | 0,04 | 0,004 | 0,04 | 0,000001 | 0,0001 | 0,0005 |

Die beiden empfindlichen Strahlen liegen nahe der kritischen Kurve. Die größeren Toleranzen berücksichtigen die starke Verstärkung von Richtungsfehlern. Dies sind technische Budgets für diesen Messsatz. Gib die Rohfehler an und verkleinere sie nach Möglichkeit. Übertrage Richtungen für empfindliche Fälle mit hinreichender Präzision und dokumentiere die Rundung beim Upload.

### Zwei Bildmasken

Je Datei 960 × 540 = 518.400 Bytes, ein Byte pro Pixel, oben links beginnend, ohne Header und Zeilenpadding. `0` Himmel, `1` Horizont, `2` Zielkugel. Jede andere Zahl führt zum Fehler. Ein Strahl pro Pixelzentrum, kein Jitter, kein AA, keine zeitliche Mittelung. Kamera bei $(20,0,0)$, Blick $-X$, Bildrechts $+Y$, oben $+Z$. Diese Festlegung der Bildachsen gilt explizit für die symmetrische Maske. $f=270\sqrt3$ Pixel. Das lokale `d0` ist der normierte Vektor $(-f,\;x+0.5-480,\;270-y-0.5)$. Genau eine opake Kugel bei $(-10,0,0)$ mit Radius 1. Himmelskugel wie oben. Keine weiteren Objekte. `flat.u8` verwendet $M=a=0$, `ring.u8` verwendet $M=1,a=0$.

![Zwei unabhängige Sollmasken und vergrößertes Radialprofil](Referenz/Ringtest.png)

| Messgröße | Erwartung |
|---|---:|
| Flach, Bildradius | 15,59712475 px |
| Flach, Kugelpixel | 772 |
| Schwarzschild, Schattenradius | 118,93424796 px |
| Schwarzschild, Schattenpixel | 44.464 |
| Schwarzschild, großer Ring | 158,75619740 bis 171,91220700 px |
| Schwarzschild, Kugelpixel | 13.656 |
| Nächste Bildordnung | 118,99718273 bis 119,01371458 px |

Das Programm prüft jeden Bildpunkt beider Masken. Ziel sind null Fehlpixel. Keine Pixelzentren des gewählten Rasters liegen im nächsten Ring oder den noch engeren höheren Ordnungen. Deshalb sind `ring-higher` und `ring-high-gap` wichtig. Die Masken sind rotationssymmetrisch und prüfen keine Bildspiegelung. Nutze dafür die asymmetrischen Pfade und einen markierten Kameraschwenk im echten Feld.

**Herleitung.** Für eine Schwarzschild-Nullgeodäte mit Perizentrum $p>3$ und einer statischen Kamera bei 20 gilt $b=p/\sqrt{1-2/p}$ und $\sin\alpha=b\sqrt{0.9}/20$. Der Bildradius ist $f\tan\alpha$. Substituiert man $z=\sqrt{1-p/r}$ in die exakte Bahngleichung, erhält man für den Winkel vom Perizentrum bis zum Radius $R$

$$
\Psi(p,R)=2\int_0^{\sqrt{1-p/R}}\!\!
[1+w-(2/p)(1+w+w^2)]^{-1/2}\,dz,\quad w=1-z^2 .
$$

Für einen Punkt auf dem Kugelmeridian gilt $R=\sqrt{101-20\cos q}$ und $\delta=\mathrm{atan2}(\sin q,10-\cos q)$. Löse $\Psi(p,20)+\Psi(p,R)=(2k+1)\pi\pm\delta$ und extremiere den Bildradius über $q\in[0,\pi]$. Genau das tut `ringe.py`. Die Kugel hat endliche Entfernung und endliche Ausdehnung. Eine Dünnlinsenformel wäre hier ungeeignet [5,6].

## 3 · Prüfungen jenseits der eingefrorenen Daten

Die reale Szene enthält viel mehr mögliche Pfade als die Mikrotests. Ein neuer Prüfer soll konkrete Widerlegungen suchen. Prüfe mindestens die folgenden Punkte am ausführbaren Programm. Halte die automatisch reproduzierbaren Eingaben mit den gefundenen Fehlern fest.

1. **Geometrie und Beschleunigung.** Vergleiche auf einer reproduzierbaren Auswahl realer Primär- und Sekundärstrahlen eine schnelle Kandidatensuche mit einer Variante ohne räumliche Aussortierung und mit feinerer Intervallzerlegung. Berichte Anzahl, Verteilung, Abweichungen und unsichere Kontakte. Prüfe mindestens 1.000 verteilte Startstrahlen über mehrere Posen und Spins, dazu gezielte Grenzfälle. Separiere Fehler der Kandidatensuche von Integrationsfehlern. Prüfe echte Dreieckskanten, schmale Lücken, doppelte Durchgänge, stark vergrößerte Silhouetten, Beinahetangenten, nahe Horizontumläufe, seitliche Verdeckung und erneut getroffene Objekte. Suche ausdrücklich einen Fall, bei dem eine gewöhnliche Gerade das Objekt verfehlt und der Bogen trifft. Umgekehrten Fall ebenfalls testen.
2. **Physik.** Prüfe zusätzlich neu erzeugte, vorab nicht für die Optimierung benutzte Pfade. Variiere Spin 0, 0,94 und 0,99, Azimut und Kamerahöhe, beide Seiten des Lochs, auswärts gestartete Bahnen und achsennahe Richtungen. Vergleiche Integrator mit verschärften Toleranzen bzw. mehr Präzision. Pro freiem Abschnitt Hamilton-Residual, $p_T$, $L_z=Xp_Y-Yp_X$ und im Vakuum möglichst die Carter-Konstante messen. Normiere Residuen gegenüber den Größen der beteiligten Terme. Bei nicht achsensymmetrischer Reflexion dürfen $L_z$ und die Carter-Konstante springen. Rekonstruiere einzelne Pfade auch rückwärts durch echte Umkehr der Hamilton-Zustände oder des Integrationsparameters. Bloßes Negieren eines räumlichen Dreiervektors im rotierenden Feld ist kein allgemeiner Inversionstest.
3. **Glas und Energie.** `flat-TT` erreicht Vorder- und Rückfläche bei Zeiten 7 und 10, danach die Zielkugel bei 13. Normale Glasgrenze mit $n=1.5$ hat $R=0.04$. Ohne PDF-Korrektur ist der direkte Leistungsanteil des TT-Pfads $0.96^2=0.9216$. Mit allen inkohärenten Innenreflexionen einer planparallelen Platte beträgt der transmittierte Anteil $0.96^2/(1-0.04^2)=12/13$. Prüfe den eigentlichen Zufallsschätzer separat mit konstantem Umfeld, einfacher Lambert-Fläche, Spiegel und Glas, mehreren Seeds, Mittelwert und Unsicherheit. Die erzwungenen Branchentests prüfen keinen Monte-Carlo-Bias. Prüfe eine Beobachtung im Glas oder einen einzelnen Übergang, damit sich falsche $n^2$-Faktoren nicht gegenseitig aufheben. Teste Glas nach Vakuum knapp ober- und unterhalb des Grenzwinkels von 41,810315° bei Index 1,5. Prüfe für durchgelassene Strahlen auch den reziproken Weg. Bei Eintritt aus Vakuum in Glas darf selbst bei streifendem Einfall keine Totalreflexion auftreten. Prüfe das statische Frequenzverhältnis an zwei Radien und die bolometrische Intensität vor dem Tonemapping.
4. **Anwendung.** Gleiche echte Szene mit und ohne Gravitation aus identischer Perspektive. Speichere pro Vorführpose A/B-Bilder und eine Diagnose mit markierter Objekt-ID. Zeige bei A mehrere getrennte Treffergebiete derselben ID oder beim Ausrichten den Ringschluss. Zeige bei B den zweiten und bei C den weiteren Weg numerisch mit und ohne Gravitation. Das gekrümmte Verhalten muss auch nach dem ersten Oberflächenkontakt nachgewiesen sein. Dokumentiere eine kurze seitliche Bildfolge oder einen Clip. Bewege Maus und Kamera, teste Springen, Zoom, Resize soweit unterstützt, Fokusverlust, Umschalten, neue Seeds und Rückkehr. Vergleiche nach jeder Parameteränderung den Cache gegen eine erzwungene Neuberechnung bei identischen Samples.
5. **Regressionen.** Wiederhole die relevanten Prüfungen aus Phase 1 mit dem alten Checker und den alten Ansichten. Vergleiche die ursprüngliche Szene auf identischer Hardware bei gleicher Pose und gleichen Samples, einschließlich der blauen Leuchtkugel, Bodenränder und der Glasaustritte. Prüfe auf doppelt angewandte Radien, verdeckte AABBs und gespiegelte Sicht. Untersuche neue D3D12-Meldungen, Ressourcenbarrieren, Descriptor-Bereiche, UAV-Zustände, Fence und Readback. Trenne bereits vorher vorhandene Warnungen durch Belege von neuen.

## 4 · Effizienz und Abschlussbericht

Release mit wirklich erneuerten Shadern. D3D12-Debug-Layer und GPU-basierte Validierung separat von den Leistungsmessungen [17]. Mit festem Szenenseed und geskripteten Posen statt FPS-abhängiger Bewegung messen. Ziel für die gemeinsame Szene ist 1920 × 1080 bei 60 FPS, entsprechend 16,67 ms pro Bild. Das ist ein Optimierungsziel. Bei Unterschreitung die korrekte Version behalten und das beste erreichte messbare Verhältnis von Bildqualität und Geschwindigkeit liefern.

| Lauf | Was separat ausgewiesen wird |
|---|---|
| Original und alter Kerr-Modus | Vergleich vor und nach dem Eingriff, identische alte Einstellungen |
| Gemeinsame Szene flach | Gleiche Samples und Materialentscheidungen wie im Vergleichslauf, soweit dieselben Wege auftreten |
| Kamerafahrt im Feld | Vollständige Neuberechnung, inklusive Seitwärtsschritt und Zoom |
| Schwierige Pose | Großes Loch im Bild, Reflexion und Glas, lange Pfade und Engstellen |
| Stillstand | Zeit pro zusätzlichem Sample, Akkumulation, Zeit bis 16 und 64 spp, Vergleich mit deaktiviertem Cache |

Starte pro Messlauf mit etwa 120 Aufwärmbildern, erfasse dann mindestens 600 Bilder, soweit auf der Hardware praktikabel. Bei Abweichung Stichprobenumfang und Grund nennen. Miss per D3D12-Zeitstempel und Queue-Frequenz die GPU-Anteile, separat CPU-/Gesamtbildzeiten, Present-Limit, VSync und Stottern. Berichte Median und p95 in Millisekunden. Nenne GPU, Treiber, Build, interne und ausgegebene Pixelzahl, Samples, Pfadlängen, Szene, Spin, Seed und FOV. Dokumentiere Anteil schwerer Pfade, maximale Queues, Überlauf, offene Bahnen, Kandidaten und Geodätenauswertungen je Strahl, soweit messbar. Teure Diagnosezähler in einem separaten Durchgang erheben.

Vergleiche vor und nach wesentlichen Optimierungen mit identischer Eingabe, unveränderten Tests und Rohfehlern. Keine Umdeutung von geringer Auflösung, weniger Folgepfaden, temporaler Wiederverwendung oder Frame Generation in native Vollberechnung. Prüfe bei unterschiedlichem Rauschen auch gleiche Zeitbudgets. Bewerte das Ergebnis anhand der ungeschönten Bilder und der Messdaten. Gib konkrete Restgrenzen an, wenn etwa starke Vergrößerung Subpixelbilder oder Nachlaufartefakte sichtbar macht.

