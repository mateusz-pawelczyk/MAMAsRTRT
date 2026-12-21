# MAMAsRTRT · Kerr im Kugelfeld

**Ein Auftrag für Claude Code, zwei unabhängige CPU-Rechenwege und ein GPU-Prüfprogramm.** Das Paket enthält die Nachweise, die eine künftige Implementierung erbringen soll. Es enthält keine geänderte ausführbare Datei.

1. Entpacke die ZIP direkt im lokalen Ordner `C:\Users\Trunt\source\repos\MAMAsRTRT\repo`. Sie enthält schon den Unterordner `Kerr-Phase2`. Neben `Kerr-Auftrag` soll nun `Kerr-Phase2\AUFTRAG.md` liegen. Die Dateien der ersten Phase bleiben erhalten.
2. Lass einen laufenden Auftrag der ersten Phase mit seinem Prüfbericht abschließen. Du kannst im selben Claude-Code-Projekt bleiben. Der Inhalt von `PROMPT.txt` ist der einzige Startprompt. Füge ihn als eine Nachricht ein. Ein neues `/goal` ersetzt ein aktives Ziel und beginnt sofort. Siehe [Claude Code · Ziele](https://code.claude.com/docs/en/goal) und [Workflows](https://code.claude.com/docs/en/workflows).
3. Für dich sind die ersten Absätze von [AUFTRAG.md](AUFTRAG.md) und die Abbildung unten der schnellste Einstieg. [PHYSIK.md](PHYSIK.md) erklärt Modell und Beschleunigung. [PRUEFUNG.md](PRUEFUNG.md) beschreibt Referenzfälle, Export, Gegentests und Abnahme. [QUELLEN.md](QUELLEN.md) verknüpft Literatur und Entscheidungen.

## Was als Erstes sichtbar werden soll

Ein markiertes Objekt in der Mitte des Kugelfelds erscheint bei abgeschalteter Gravitation an seiner normalen Stelle. Mit Loch kann das Licht desselben Objekts auf mehreren Wegen zum Auge gelangen. Exakte axiale Ausrichtung bei Spin null liefert einen besonders gut messbaren Sonderfall. Beim seitlichen Gehen entstehen daraus getrennte Bilder. Die reale Verteilung kann einzelne Bilder verdecken.

![Analytisch und numerisch berechnete Sollwerte des Kugeltests](Referenz/Ringtest.png)

Die Grafik zeigt Trefferklassen einer einzelnen Testkugel, ohne Beleuchtung oder Materialschattierung. Das ist ein Größenvergleich zum Prüfen der Mathematik. Das fertige Ergebnis soll die komplette begehbare Szene mit ihren Materialien sein.

## Bewusste Modellgrenze

Das Loch beeinflusst den Lichttransport. Der Boden und die Kugeln werden festgehalten. Der Spieler wählt eine Folge sicherer Blickpositionen. Die Gravitation bewegt in dieser Phase keine Körper. Die Akkretionsscheibe ist in der gemeinsamen Szene zunächst abgeschaltet, damit die Linsenwirkung auf deine Kugeln sichtbar bleibt. Der bestehende Scheibenmodus bleibt erhalten. Die Leistung der gemeinsamen Szene wird erst auf deiner tatsächlichen GPU gemessen.
