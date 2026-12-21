# Unabhängige GPU-Kontrolle

Vom Repo aus nach Release-Build und Bau von K2Probe.exe über Kerr2/Probe.ps1 ausführen. Die Python-Tests brauchen nur die Standardbibliothek und übernehmen die aktuellen HLSL-Dateien unverändert in jeweils ein eigenes Verzeichnis unter ../k2runs. Die erste Zeile der Protokolle nennt den jeweiligen Ordner mit Eingaben und Rohdaten. Die eingefrorenen Daten bleiben unberührt.

```powershell
$py="$HOME/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe"
& $py Kerr2/independent/run.py
& $py Kerr2/independent/vacuum.py
$dest="../k2runs/independent_$(Get-Date -Format yyyyMMddHHmmssfff)"
Start-Process -FilePath bin/x64/Release/D3D12HelloTriangle.exe -ArgumentList "--kerr2-capture $dest" -WindowStyle Hidden -Wait
& $py Kerr-Phase2/Kerr-Phase2/check_gpu.py $dest
```

Die Spiel-EXE lieferte vor und nach der Korrektur (independent und independent2) 40 Fälle, 64 Ereignisse und beide Masken ohne Abweichung der Klassen. Aktuelle Fehlerwerte in [check.txt](../results/check.txt). Nachtest mit EXE, Checker und beiden Skripten jeweils Exit 0.

## Flache analytische Gegenproben

Die erste Messung zeigte vor der Korrektur in Fall 0 und 1 sechs Reflexionen bei dt=8. Die zwei Dreiecke des Spiegels bei z=0 teilen sich die Diagonale. Von (0,0,-8) in Richtung +Z muss es genau eine Reflexion bei 8 geben und danach den Himmel bei 72. Für achsenparallele Strahlen seitlich versetzt ist die Endzeit 8 + sqrt(64²-x²-y²). Bei x=10.00001 (Fall 8) liegt der Kontakt bereits außerhalb der endlichen Fläche, ein früherer Fehltreffer. Der Nachtest bestätigt die Korrekturen von beiden Seiten und an der Außenkante. Zwei Glaskugeln mit gleicher Brechzahl und gemeinsamem Berührpunkt oder Lücke von 0.00001 bis 0.01 führen bei zentralem Durchgang zu 72 + 4 × 0.5 = 74.

Alle 35 Fälle bestehen. Bei einer Einheitskugel aus Glas mit n=1,5 und lokalem Start entlang +X bei (0,y,0) gilt sin(Einfallswinkel)=y an jedem Innentreffer. Alle zehn Werte je Seite ab ±1e-7 um y=2/3 stimmen mit der analytischen Klassifikation überein. Das auf FP32 gerundete 2/3 liegt knapp darüber. Zuvor wechselte die Entscheidung nach wenigen Reflexionen. Für aufeinanderfolgende innere Reflexionen an derselben Kugel in flacher Raumzeit bleibt bei unverändertem Außenindex der Transmissionsdiskriminant erhalten. Der [Nachtest](../results/boundary.txt) verlangt sechs Totalreflexionen und streng wachsende Kontaktzeiten. Geometriewechsel oder eine andere Grenzfläche beenden die Wiederverwendung.

## Neue Kerr-Vakuumstrahlen

vacuum.py prüft 81 Strahlen bis Horizont oder zur Himmelskugel bei 32, darunter auch auswärts gerichtete Strahlen. Spins 0, 0.94 und 0.99, drei Paare aus Azimut und Höhe und neun Richtungen. Keine Geometrie in diesen Kontrollszenen. Die CPU rechnet in doppelter Genauigkeit mit klassischem RK4 bei Schrittweite 0.008 r und komplexer Ableitung des skalaren Hamiltonians nach der Position. Sie halbiert das letzte Intervall 40-mal und integriert zur Kontrolle mit negierten Schritten zurück. Der Rücklauftest prüft die Referenz. Die GPU liefert die verglichenen Endzustände. p_T=1 ist im Modell fest eingebaut.

[vacuum.txt](../results/vacuum.txt) enthält die Maxima. Null Klassenfehler. Größter Komponentenfehler x 1.08021e-4, p 3.87331e-6, dt 4.29907e-5. Rückkehrfehler 1.49841e-6. Hamiltonian normiert mit 1+|p|², Lz und Carter-Konstante mit 1+Absolutwert des jeweiligen Startwertes. Die größten Abweichungen liegen bei 3.442e-7, 7.674e-7 und 1.138e-6. Die Skriptschwellen von 1e-5 für Rücklauf und Invarianten sind eigene Kontrollwerte.
