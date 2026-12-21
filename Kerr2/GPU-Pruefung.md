# Phase 2 · Compute und GPU-Prüfung

## Stand 21.12.2026, 12:38 lokal

Die separate Konsole K2Probe.cpp verwendet K2GPU.cpp und K2BVH.cpp aus dem Spiel. Beide Modi kompilieren K2Render.hlsl mit DXC cs_6_0 und -O3 beim Start. Der Host liest nur faelle.json und setzt für die Masken die Kamera gemäß PRUEFUNG.md. JSON-Zahlen werden über Windows.Data.Json in double gelesen und für die Shader auf float gerundet. Das lokale d0 wird im Shader normalisiert. Der produktive Integrator erhält für die Messung rtol=2e-7 und atol=1e-7, maximal 4096 Versuche pro Segment. Ereignisse werden nach dem Fence aus einem strukturierten UAV gelesen, maximal 127 plus Endmarkierung.

Vom Repo-Ordner aus nach einem Release-Build mit DXC-DLLs in bin/x64/Release ausführen.

```powershell
& Kerr2/Probe.ps1
$env:MAMAS_GPU_VALIDATION='1'
& Kerr2/Probe.ps1 -DebugBuild
```

Der Schalter -Python erlaubt einen anderen Python-Interpreter. Jeder Lauf erzeugt einen eigenen Unterordner in kerr-captures mit hashes.csv, probe.txt und check.txt. Die Konsolenprüfung ersetzt weder die Spielintegration noch die abschließende Abnahme.

| Lauf in kerr-captures | Ergebnis |
|---|---|
| gpu123653849 | Erste Debug-Prüfung mit 136 Warnungen wegen ignorierter Anfangszustände der Default-Buffer |
| gpu123709165 | Nach Wechsel auf COMMON mit impliziter Promotion 0 Warnungen, Exit 0 |
| gpu20261221-123803710 | Debug und GPU-basierte Validierung inklusive 3 Frames mit Skalierung von 16×9 auf 63×37, 0 Warnungen oder Fehler, Exit 0 |
| gpu20261221-123816644 | Release-Konsolentest, Exit 0 |

Die letzten beiden Läufe liefern bitgleiche JSON- und Maskendateien. Alle 40 Fälle und 64 Ereignisse bestanden. Beide Masken haben null Fehlpixel. Größte absolute Fehler regulär x=4,1184e-5, p=7,1881e-5, dt=1,1112e-4. Kritisch x=0,002859, p=0,0001041 und dt=0,0004029. Rohwerte siehe check.txt.

## Grenzen

Die eigene Direct-Queue-Befehlsliste läuft synchron auf der bestehenden Queue. Jeder Aufruf wartet auf den eigenen Fence und liest zwei Zeitstempel. GPU-Zeiten umfassen Dispatch und ggf. Skalierung, ohne Kopien, Present oder CPU-Wartezeit. Die Struktur vermeidet überschriebenen Readback und Allocator-Reuse vor dem Fence, verhindert jedoch die Überlappung mehrerer Frames. Die Backbuffer-Kopie erwartet RGBA8 im Zustand PRESENT und stellt ihn wieder her. Über eine UAV-Barriere wird die Reihenfolge der HDR- und Pixelzugriffe gesichert. Display-Skalierung erfolgt per nächstem Nachbarn mit ausgerichtetem Zeilenabstand. Bei jeder Pose- oder Größenänderung muss der Aufrufer cFrame wieder auf null setzen. Nach Capture muss vor interaktivem Rendern die Spielszene erneut hochgeladen werden.
