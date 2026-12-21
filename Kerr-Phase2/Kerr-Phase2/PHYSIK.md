# Rechenmodell und Architektur

Die wichtigsten Entscheidungen für die Umsetzung ergeben sich aus der Szene. In Phase 1 genügte die Frage, ob ein Strahl den Himmel, die Scheibe oder den Horizont erreicht. Jetzt kann schon eine kleine Kugel **vor** dem Horizont das Licht abfangen. Nach jeder Wechselwirkung entsteht ein neuer Abschnitt. Das Material entscheidet mit, welche Gleichung auf diesem Abschnitt gilt.

Verweise [1] bis [18] sind in QUELLEN.md aufgelöst. Die konkreten Formeln für die Tests, die Suchschranke und die GPU-Strategie sind Herleitungen bzw. Entwurfsentscheidungen für dieses Projekt.

## 1 · Szene und Größenverhältnis

Verwende eine einzige Abbildung vom Engine-Raum zum Loch. Für Weltposition $W$, festes Zentrum $B$, Weltlänge $s$ pro $r_g=GM/c^2$ und Achswechsel $U$ gilt $X=U(W-B)/s$. Im Rechensystem ist $+Z$ die Spinachse. Bei rechtshändigem Y-up ist beispielsweise $(x,-z,y)$ eine orientierungserhaltende Wahl. Prüfe Rechts-/Linkshändigkeit, Spiegelungen, Kreuzprodukte, Normalen und Vorzeichen des Spins am tatsächlichen Kameracode. Stelle die Transformation auch für Dreiecke und deren lokale Koordinaten bereit. Führe die Koordinatenverschiebung vor großen FP32-Operationen aus.

Ein Objekt ist mit seiner räumlichen Gleichung über die ganze Zeit vorhanden. Eine Koordinatenkugel $|X-C|^2-R^2=0$ ist damit eine stationär festgehaltene Weltfläche. Ihr lokal gemessener Radius ist in der Nähe des Lochs richtungsabhängig. Das definiert präzise, was Erhalt der geometrischen Szene bedeutet. Die Masse der Testkörper und die Kräfte ihrer Aufhängung werden ignoriert. In einem realen Zimmer mit einem solchen Loch könnten Boden, Glas und Mensch so nicht bestehen.

**Automatische Wahl des Lochs**

1. Nutze räumlich verteilte freie Kandidaten im zentralen Drittel des Feldes bei geeigneter Höhe. Bestimme den kleinsten Abstand $d$ zu Festkörpern und Flächen, mit exakten Radien, endlichen Dreiecken und Prüfung auf Innenlage. Verwerfe Punkte in Körpern. Prüfe die blaue Lichtquelle am Ursprung gesondert.
2. Probiere $s=\min(1.3 R_\mathrm{median}/\sqrt{27},d/4)$ und nahe Varianten, die den Abstand zum nächsten Körper im regulären Kugelfeld bei mindestens vier Längeneinheiten halten. Der Fernwert $3\sqrt3\,r_g$ des Schwarzschild-Stoßparameters ist nur eine Größenheuristik [5]. Der tatsächliche Bildradius hängt von Blickpunkt, FOV, Spin und endlicher Entfernung ab. Entscheide nach Strahltests und sichtbarer Größe im echten Bild.
3. $|X|\ge4$ impliziert $r\ge\sqrt{16-a^2}>3.87$ für $|a|\le0.99$. Das schafft eine garantiert materialfreie zentrale Region und hält die Körper außerhalb der statischen Grenze. Wähle für den tatsächlichen Augenpunkt z. B. $|X|\ge3$ mit Bewegungspuffer. Prüfe die ganze Kamerafahrt, auch Zoom, Bob, Sprung, Landung und Kollisionskorrektur. Diese Puffer sind Designwerte. Mathematisch entscheidend für den statischen Beobachter ist $A>0$ weiter unten. Schiebe beim Aktivieren des Modus eine ungültige Pose auf eine ausgewiesene sichere Position. Keine unbemerkte Verschiebung zwischen A/B-Aufnahmen.
4. Bewerte freie Blickkorridore zu realen Ziel-IDs vor und hinter dem Zentrum durch wenige echte Probestrahlen. Bevorzuge eine Pose, von der aus sich beim seitlichen Laufen ein Mehrfachbild öffnet. Bei ungeeigneter Zufallsverteilung zuerst Standort, Kamerapose und Maßstab variieren. Keine heimliche Änderung der Szene. Liefere einen festen Vorführseed.

## 2 · Eindeutige Referenzkoordinaten

Signatur $(-,+,+,+)$, $G=c=1$. In den Kerr-Fällen $M=1$, $a=J/M=a_* M$ und $r_g=M$. Die flache Kontrolle setzt $M=a=0$ bei weiter festem Längenmaßstab. Auch $M=1,a=0$ lenkt Licht ab. Alle Testkoordinaten sind **ausgehende kartesische Kerr-Schild-Koordinaten** $(T,X,Y,Z)$ [1,2]. Diese Wahl vermeidet die Polsingularität und eignet sich für die hier zur Vergangenheit verfolgten Einfangstrahlen. Die Tests setzen keine bestimmte interne Integrationsmethode voraus.

$$
b=X^2+Y^2+Z^2-a^2,\quad
r^2=\tfrac12\bigl(b+\sqrt{b^2+4a^2 Z^2}\bigr),\quad
Q=\frac{2Mr^3}{r^4+a^2 Z^2},\quad A=1-Q .
$$

$$
\ell=\left(\frac{-rX+aY}{r^2+a^2},
\frac{-rY-aX}{r^2+a^2},-\frac{Z}{r}\right),\quad
L_\mu=(1,\ell),\quad L^\mu=(-1,\ell).
$$

$$
g_{\mu\nu}=\eta_{\mu\nu}+Q L_\mu L_\nu,\qquad
g^{\mu\nu}=\eta^{\mu\nu}-Q L^\mu L^\nu .
$$

$|\ell|=1$. Für flache Tests direkt Minkowski verwenden, auch am Ursprung. $Q$ bezeichnet hier den Kerr-Schild-Faktor, **keine Carter-Konstante**. $r$ ist der Kerr-Radius, im Allgemeinen verschieden von $|X|$. Der Horizont liegt bei $r_+=M+\sqrt{M^2-a^2}$. Die Schattenkontur ergibt sich aus der Bahn, die Horizontfläche ist keine schwarze Bildschirmkugel. Keine Oberfläche, kein statisches Glas und keine statische Kamera bei $A\le0$. Ein Vakuumstrahl darf diese Grenze passieren und unter Umständen wieder austreten.

**Anschluss an Phase 1.** Für BL-Koordinaten $(t,r,\theta,\phi)$, $\varphi=\arg(X+iY)$ und $\Delta=r^2-2Mr+a^2$ gilt in der hier benutzten Konvention

$$
X+iY=\sqrt{r^2+a^2}\sin\theta\,e^{i\varphi},\quad Z=r\cos\theta,\quad
dT=dt-\frac{2Mr}{\Delta}dr,\quad
d\varphi=d\phi-\frac{2Mar}{(r^2+a^2)\Delta}dr .
$$

Konsistente Integrationskonstanten festlegen. Impulse als Kovektoren per Jacobi-Matrix transformieren. Mit dem Pullback in `gegenprobe.py` das Vorzeichen von $g_{t\phi}$ kontrollieren. Die alte BL-Laufzeit muss für die neue Ausgabekoordinate umgerechnet werden. Nahe $\Delta=0$ einzeln divergente Terme nicht blind in FP32 subtrahieren. Bei Bedarf direkt im regulären Chart integrieren. Ein ZAMO aus Phase 1 und ein ortsfester Beobachter dieser Szene besitzen verschiedene Vierergeschwindigkeiten.

## 3 · Eine Gleichung für Vakuum und Glas

Verfolge vom Auge in die Vergangenheit. Der Kovektor $p_\mu=(p_T,\mathbf p)$ hat hier **$p_T=+1$**. Diese Normierung bleibt an allen stationären, elastischen Flächen erhalten. Die positive lokale Frequenz ist $\omega=u^\mu p_\mu$ für diesen vergangenheitsgerichteten Kovektor. Bei anderer Zeitrichtung alle Vorzeichen konsistent drehen. Nutze im Material sein eigenes Ruhesystem, hier $u^\mu=(1,0,0,0)/\sqrt A$.

Im transparenten, isotropen, nichtdispersiven Medium mit Brechzahl $n$ ist die inverse Gordon-Metrik $\bar g^{\mu\nu}=g^{\mu\nu}+(1-n^2)u^\mu u^\nu$ [7,8]. Die Phasennormale und der Tangentialvektor unterscheiden sich im Medium. Im Vakuum setze $n=1$ und lasse den gesamten Mediumterm **vor** jeder Division durch $A$ weg.

$$
P=\ell\cdot\mathbf p-p_T,\qquad
\mathcal H=\tfrac12\left(-p_T^2+|\mathbf p|^2-QP^2+
\frac{(1-n^2)p_T^2}{A}\right)=0 .
$$

Bei innerhalb des Abschnitts konstantem $n$ liefern die Hamilton-Gleichungen mit fortschreitendem Bahnparameter $\lambda$ und $D=T_\mathrm{Auge}-T$ die Form

$$
\dot{\mathbf X}=\mathbf p-QP\ell,\quad
\dot D=p_T-QP+\frac{(n^2-1)p_T}{A},\quad
\dot{\mathbf p}=\tfrac12\nabla Q\left(P^2+\frac{(n^2-1)p_T^2}{A^2}\right)
+QP\,J_\ell^T\mathbf p .
$$

Dabei ist $(J_\ell)_{ij}=\partial_j\ell_i$. Für GPU-Ableitungen nutze z. B.
$\nabla r=(rX,rY,(r^2+a^2)Z/r)/(2r^2-b)$ und Produkt- und Quotientenregel. Prüfe gegen komplexe Ableitungen der CPU-Referenz. Keine symbolische Singularität durch Auswertung eines abgeschalteten Terms. An den Grenzflächen wird der Impuls separat aktualisiert.

Ein konstanter Glasindex rechtfertigt im rotierenden Feld im Allgemeinen keine Vakuumpropagation. Im **statischen Schwarzschild-Sonderfall** sind bei gleicher lokaler Anfangsrichtung die Raumkurven in einem überall homogenen ruhenden Medium gleich denen im Vakuum. Die BL-Laufzeit wird mit $n$ multipliziert. Das folgt dort aus dem konstant skalierten optischen Wegelement. Für unsere KS-Zeit muss man erst die radiale Zeitverschiebung berücksichtigen. Das ist ein zusätzlicher Test.

## 4 · Lokale Kamera und Materialien

Für statische Beobachter ist die räumliche Ruhemessung in KS-Koordinaten $h=I+(Q/A)\ell\ell^T$. Ihre symmetrische inverse Wurzel ist $B=I+(\sqrt A-1)\ell\ell^T$. Ein lokaler Einheitsvektor $d$ aus der Kamerabasis wird zum räumlichen Phasenkovektor

$$
\mathbf p=\frac{n}{\sqrt A} B^{-1}d-\frac{Q}{A}\ell,\qquad
B^{-1}=I+(1/\sqrt A-1)\ell\ell^T .
$$

Das ist die im Test verwendete Achsenwahl. Lokale Richtung zurückgewinnen durch $d=(\sqrt A/n)\,B(\mathbf p+Q\ell/A)$. Eine Flächennormale im lokalen Orthonormalsystem ist $\mathrm{normalize}(B\nabla F)$. Im flachen Grenzfall muss das bisherige Bild richtig orientiert sein. Für eine gezielte Ausrichtung auf einen Weltvektor erst dessen Komponenten in die lokale Basis umrechnen. Die Testvektoren `d0` sind bereits lokal. Kein doppelter Basiswechsel.

**Exakte Grenzfläche im gewählten Modell.** Bei einer stationären Fläche $F(\mathbf X)=0$ mit $m=\nabla F$ ist

$$
N_\mu=\frac{(0,m)}{\sqrt{m\cdot m-Q(\ell\cdot m)^2}},\quad
q=g^{\mu\nu}p_\mu N_\nu,\quad \omega=1/\sqrt A .
$$

Die Phase muss tangential stetig sein. Ersetze nur die Normalkomponente durch $p'_\mu=p_\mu+(q'-q)N_\mu$. Für Reflexion ist $q'=-q$. Bei Transmission gilt

$$
q'=\mathrm{sgn}(q)\sqrt{q^2+(n_2^2-n_1^2)\omega^2}.
$$

Ein negativer Radikand bedeutet Totalreflexion. Im numerischen Unsicherheitsband erneut genauer rechnen. Bearbeite echte Berührung ohne Seitenwechsel gesondert. Beim Eintritt und Austritt Glasstatus über Objekt-ID, Seitenwechsel und Pfadhistorie verwalten. Bei Reflexion bleibt das Medium unverändert. Einfall und Ausfall im lokalen System haben $c_i=|q|/(n_1\omega)$ und $c_t=|q'|/(n_2\omega)$. Für nichtmagnetisches Glas und unpolarisiertes Licht [9,10] gilt

$$
R=\tfrac12\left[\left(\frac{n_1c_i-n_2c_t}{n_1c_i+n_2c_t}\right)^2+
\left(\frac{n_2c_i-n_1c_t}{n_2c_i+n_1c_t}\right)^2\right].
$$

Bei TIR ist $R=1$, bei gleichen Indizes $R=0$. Das unpolarisierte Modell vernachlässigt Polarisationsgeschichte. Bei ungeordnet übereinanderliegenden Glaskörpern keine willkürliche Stack-Reihenfolge. Prüfe die echten Daten. Für disjunkte und korrekt geschachtelte Volumina genügt eine Medienhistorie. Definiere Überlappungen bei gleichem Material z. B. als Vereinigung ohne innere Trennfläche. Bei verschiedenen Materialien muss das besetzte Medium räumlich eindeutig definiert werden. Beschreibe die Entscheidung und prüfe sie mit einer eigenen Szene.

## 5 · Lichttransport und Farbwerte

- Verwende lokale BSDFs und lokale Raumwinkel. Für Lambert gilt $f=\rho/\pi$ und bei Cosinus-Sampling $p=\cos\theta/\pi$, der Durchsatzfaktor ist $\rho$. Für Metall achte auf Energieerhaltung und die zugehörige PDF, bei Rauigkeit z. B. GGX mit sichtbaren Normalen. Trenne ideale Testspiegel von rauen Metallen. Der alte zufällige Fuzz ist keine kalibrierte Materialmessung.
- Beim Glas gewichte Reflexion mit $R$, Transmission mit $1-R$ und dividiere durch die Auswahlwahrscheinlichkeit. Wer direkt mit $R$ auswählt, darf den Anteil nicht noch einmal multiplizieren. Bei Radiance-Transport von der Kamera enthält Transmission zusätzlich $(n_\mathrm{alt}/n_\mathrm{neu})^2$ [9]. Alternativ mit der reduzierten Größe $I_\nu/(n^2\nu^3)$ arbeiten und bei den Endpunkten umrechnen [10,11]. Wähle **eine** Konvention. Keine Doppelzählung.
- Die messbare Frequenz ist der Betrag der Kontraktion $u^\mu p_\mu$. Für ruhende Kamera und ruhende Quelle mit elastischer Streuung ist $g=\nu_\mathrm{obs}/\nu_\mathrm{em}=\sqrt{A_\mathrm{em}/A_\mathrm{obs}}$. An den statischen Grenzflächen bleibt $p_T$ konstant. Für Endpunkte im Vakuum gilt entlang eines ungestörten Wegs $I_{\nu,\mathrm{obs}}(\nu)=g^3 I_{\nu,\mathrm{em}}(\nu/g)$ und bolometrisch $I_\mathrm{obs}=g^4 I_\mathrm{em}$. Bei segmentweiser Rechnung teleskopieren die Frequenzfaktoren für diese ruhenden Körper. Bei mehreren Emissionsbeiträgen jeden genau einmal gewichten. Kein zusätzlicher pauschaler Linsen-Helligkeitsfaktor. Das veränderte Bildraummaß erzeugt bereits die Flussvergrößerung.
- Für die vorhandenen RGB-Farben zunächst ein offengelegtes graues Modell, etwa lineares RGB als drei passive Kanäle mit bolometrischem Helligkeitsfaktor. Eine spektrale Farbverschiebung erfordert Spektren. Bezeichne einen RGB-Farbfilter nicht als spektrale Simulation. Lineares HDR akkumulieren, einheitliche Belichtung und Tonemapping erst am Ende. A/B mit festen Einstellungen.
- Am verlässlichsten als erste Lösung ist lokales, unidirektionales BSDF-Path-Tracing mit realen Emissionsflächen und Umgebung. Keine euklidischen Visibility-Rays zu einer Punktlichtquelle. Für direktes Licht mit gezieltem Sampling müssten die gekrümmten Verbindungswege, ihre Mehrdeutigkeit und der Raumwinkel-Jacobian in PDF und MIS stimmen. Eine effiziente Alternative sind Vorschläge im **lokalen Richtungsraum** mit bekannter PDF und voller Unterstützung durch eine BSDF-Mischung. Auch diese Wege bis zum ersten Ereignis verfolgen. Russisches Roulette mit Kompensation, Mediumskalierung beachten. Einen erreichten Ressourcen- oder Tiefendeckel von einer zufälligen Terminierung unterscheiden [15].
- In den Messszenen ist der Himmel eine endliche Diagnosekugel. In der Originalszene muss die bisherige Umgebung mit der nach außen propagierten Richtung abgefragt werden. Bei einem Himmel im Unendlichen die Asymptote aus dem Vakuumlöser oder eine konvergierte Fernfortsetzung verwenden. Für eine statische Quelle im Unendlichen gilt $A_\mathrm{em}=1$. Eine leere BVH oder der erste Austritt aus ihrem Wurzelknoten beweist allein keine Flucht.

## 6 · Sichere Suche entlang einer Kurve

**Wesentliches Gegenbeispiel.** Ein Strahl tritt innerhalb eines Schrittes in eine kleine Kugel ein und wieder aus. Beide Endwerte von $F$ sind positiv. Auch die gerade Verbindung der Endpunkte kann die Kugel verfehlen. Ein genauer Geodätenlöser zusammen mit einer gewöhnlichen `TraceRay`-Abfrage pro Sehne ist damit noch kein korrekter Schnittalgorithmus [12,13,16].

### Eine konservative Schranke aus der Metrik

In genau den obigen KS-Koordinaten gilt für jede kausale Strecke

$$
0\ge ds^2=-dT^2+|d\mathbf X|^2+Q(dT+\ell\cdot d\mathbf X)^2 .
$$

Daraus folgt $|d\mathbf X|\le |dT|$ bei $Q\ge0$. Für unseren Gordon-Strahl mit $n\ge1$ ist die Tangente ebenfalls kausal in der physikalischen Metrik, denn $\bar g(v,v)=g(v,v)+(1-1/n^2)(u\cdot v)^2=0$. $T$ ist hier monoton. Für Endpunkte $A_0,A_1$, $D=|\Delta T|$, $L=|A_1-A_0|$ liegt jeder Punkt des Bogens im Ellipsoid

$$
|X-A_0|+|X-A_1|\le D .
$$

Dessen maximale Entfernung zum **endlichen** Verbindungssegment ist höchstens

$$
\rho=\tfrac12\sqrt{(D-L)(D+L)}.
$$

Zum Nachrechnen sei $s$ der verstrichene Anteil der Koordinatenlaufzeit. Dann sind die Endabstände höchstens $sD$ und $(1-s)D$. Das gewichtete Quadrat ihrer Abstände minus $s(1-s)L^2$ ist genau das Abstandsquadrat zur linearen Interpolation. Also ist es höchstens $s(1-s)(D^2-L^2)$. Die Schranke folgt unmittelbar. Das ist eine eigene Ableitung für diese Einbettung.

**Numerik.** Verwende eine obere Grenze für $D$ und eine untere für $L$, addiere Fehler der Endpunkte und Rundung zum Radius. Lokale Differenzen nutzen. Bei unmöglichem $D<L$ jenseits der Fehlergrenzen genauer lösen. Nie durch blindes Klemmen auf Radius null Kandidaten verwerfen. Ein lokaler Fehlerschätzer allein ist kein formaler Intervallbeweis. Benenne die tatsächlich erreichte Sicherheit, validiere per Brute Force und nutze in Grenzfällen konservativere Hüllen oder Unterteilung. Die Schranke nutzt KS-Zeit, keine Mino-Zeit, BL-Zeit oder euklidische Schrittweite. Sie kann insbesondere in Glas sehr locker sein.

### Praktische Umsetzung

1. Starte mit einem CPU-erstellten, kompakten BVH über alle vorhandenen Weltflächen in einheitlichen Koordinaten. Für ein dichtes, nahezu ebenes Kugelfeld auch ein Grid gegenmessen. Prüfe jede BVH-Box gegen die um $\rho$ und Fehler aufgeweitete Segmenthülle oder teste Abstand zur Kapsel. Sehr kurze Sehnen einschließlich geschlossener Umläufe als Kugelbereich behandeln. Wenn zu viele Kandidaten übrig bleiben, unterteile zeitlich.
2. In einem Kandidatenintervall die **tatsächliche** Bahn benutzen. Für Kugeln $F=|X-C|^2-R^2$ und $F'=2(X-C)\cdot X'$. Isoliere mögliche lokale Minima und mehrere Nullstellen, z. B. über Unterteilung, Intervallgrenzen oder eine fehlerbeschränkte dichte Interpolation. Beim Verdacht auf Eintritt und Austritt erst die frühere Hälfte prüfen. Geklammertes Newton-Verfahren mit Bisektion als Rückfall. Für Dreiecke zuerst alle möglichen Ebenendurchgänge im Intervall bestimmen, dann baryzentrisch innerhalb der endlichen Fläche prüfen. Behandle gemeinsame Kanten und Tangentialfälle konsistent.
3. Verarbeite Zeitintervalle in physikalischer Reihenfolge. Innerhalb eines Intervalls gewinnt die kleinste gültige Pfadposition unter **allen** Kandidaten, Horizont und ggf. Scheibe. Der erste vom BVH gemeldete Kandidat ist zufällig bezüglich der Bahnreihenfolge. Ein global als eingefangen erkannter Vakuumstrahl kann noch vorher einen Spiegel treffen.
4. Bei einem Treffer Pfadzustand dort neu auswerten. Verwirf hinter dem Ereignis vorhergesagte Punkte. Unterdrücke nur den gerade verlassenen Kontakt innerhalb des lokalen Fehlerbands, abhängig von Seite und Bewegungsrichtung. Keine komplette Objekt-ID sperren. Der nächste Treffer kann der Glasaustritt oder ein späteres Wiedersehen derselben Fläche sein. Offset in Bezug auf lokale Genauigkeit und Objektmaß prüfen. Kein pauschales altes `TMin`.
5. Sind keine Treffer möglich, übernimm den Abschnitt und seine Laufzeit. Überläufe von Stack, Queue, Schritten oder Kandidaten explizit zählen, mit sicherem Pfad nachrechnen oder als ungelöst ausweisen. In Diagnosen niemals als Himmel oder Horizont tarnen.

## 7 · Performance auf DX12

**Erste Wahl zum Messen.** Eigenständiger Compute-Pfad mit gemeinsamem GPU-Szenenpuffer, softwareseitigem BVH und adaptivem kartesischem Hamilton-Löser, zunächst mit wenigen gut prüfbaren Stufen und dichter Ausgabe. Verwende die elliptische Phase-1-Lösung im Vakuum dort, wo sie sich bewährt. Die Kosten einer vollständigen elliptischen Auswertung von Ort, Tangente und Laufzeit an jedem Kandidaten gegen einen adaptiven Integrator messen. Eine einzige durchgängige Lösung ist vorzuziehen, sofern die Messungen sie tragen.

**Der größte geometrische Hebel.** Ermittle die garantiert leere **Kerr-Radialschale** um das Loch aus allen Geometrien. Aus dem konservativen Mindestabstand $d=d_\mathrm{Welt}/s$ in KS-Einheiten folgt $r\ge\sqrt{\max(0,d^2-a^2)}$. Bestimme diese Grenze für jede Szene getrennt. Die Testflächen bei $Z=-3.2$ erlauben z. B. keinen pauschalen Sprung bis $r=4$. Sobald ein Vakuumstrahl in diesen leeren Bereich eintritt oder dort startet, kann der validierte Löser von Phase 1 den Abschnitt zum Horizont oder zur nächsten auswärts gerichteten Randkreuzung überspringen, samt Winkel, Laufzeit und Impuls. Berücksichtige alle Umkehrpunkte und eine eventuell dort aktive Scheibe. Das überspringt gerade die teuersten Umläufe, ohne einen Lichtweg geradezubiegen. Außerhalb aller Objekte ist bei **bewiesener** auswärts gerichteter Flucht der direkte Sprung zur Himmelsasymptote möglich. Eine Kamera-zum-Himmel-Routine aus Phase 1 muss hierfür beliebige Startpunkte, Vorzeichen und Konstanten beherrschen. Neu aufgebaute Strahlen können nach außen zeigen.

**Option DXR.** `RayDesc` beschreibt eine Gerade mit Parameterintervall [13]. Prüfe Tier, Shader Model, DXC und Geräteunterstützung. Bei geeigneter Hardware zusätzlich einen separaten Index über vorab **aufgeweitete prozedurale AABBs** messen. Benutze Größenklassen mit festem Puffer $p\ge\rho+\epsilon$, bei Bedarf Teilung oder Softwarepfad. Per Inline-RayQuery die Sehne von 0 bis 1 abfragen, alle Kandidaten prüfen, keinen geraden Treffer vorzeitig festschreiben, Duplikate tolerieren und den frühesten echten Treffer im Shader selbst führen. Für degenerierte Sehnen Softwarepfad. Die bisherige BLAS mit exakt passenden Kugelboxen oder opaken Dreiecken ist dafür nicht automatisch sicher. Treiber- oder Compilerumrüstung nur, wenn der Aufwand sich nachweislich lohnt.

**GPU-Betrieb.** Vergleiche einen einfachen integrierten Shader mit einer kurzen schnellen Schleife plus Arbeitslisten für seltene schwierige Bahnen, Glas und hohe Tiefen [14]. Messe Registerdruck, Speicherverkehr, Auslastung und Queue-Längen. Einträge kompakt halten. Zufallsfolgen müssen vom Pixel, Sample, Bounce und Zweck abhängen, nicht von der Reihenfolge der Queue. Rechne sensible Klassifikationen, Beinahetangenten und fast doppelte Nullstellen bei Bedarf in höherer Präzision nach. Kontrolliere FP32 gegen die tatsächlich kompilierten Shader. Keine optimale Mischung voraussetzen.

**Wiederverwendung.** Pro Pixel darf ein deterministischer Primärtreffer bei gleicher Pose und Abtastung gecacht werden. Die Folgepfade und ihr Rauschen brauchen weiterhin frische Samples. Subpixel-Jitter, wechselnde Linsenposition, FOV, Zeitabhängigkeit, bewegte Objekte, Spin oder Rendererwechsel können den Cache ungültig machen. Keine über Frames eingefrorenen Primärstrahlen als echtes Supersampling zählen. Bewegungsmodus mit 1 spp, progressive Ruhe und ein klar gekennzeichneter schnellerer Modus sind sinnvoll. Wenn das Budget eng ist, zuerst die Anzahl der Samples oder die Auflösung offen reduzieren. Die Lichtgleichungen bleiben dieselben.
