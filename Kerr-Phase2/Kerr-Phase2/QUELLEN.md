# Quellen und Geltungsbereich

Die folgende Auswahl ordnet die Literatur den Entscheidungen im Projekt zu. Die exakten Formeln des Pakets sind durch die Konventionen und Tests in PHYSIK.md und PRUEFUNG.md festgelegt. Bei einer Abweichung zuerst Signatur, Basis, Zeitrichtung und Definition von $a$ prüfen. Die Belege liefern keine Laufzeitprognose für MAMAsRTRT.

## Kerr, Beobachter und endliche Lichtwege

**[1] Mädler & Winicour, Kerr Black Holes and Nonlinear Radiation Memory.** [Volltext, Abschnitt über ein- und ausgehende Kerr-Schild-Koordinaten](https://arxiv.org/pdf/1811.04711#page=6), insbesondere Gleichungen 6–12. Die räumlichen Vorzeichen in der ausgehenden Variante bestimmen das Frame Dragging relativ zur Szene. Hier wird der gesamte Nullkovektor aus Gl. 12 mit minus eins multipliziert, was sein äußeres Produkt unverändert lässt. Die BL-Rücktransformation wird im Paket separat geprüft.

**[2] Visser, The Kerr spacetime.** [Volltext, insbesondere Abschnitte 4–5](https://arxiv.org/pdf/0706.0622). Verschiedene Darstellungen derselben Metrik, abgeplattete Koordinaten, Horizont und stationäre Grenze. Die Einbettung des Kugelfelds ist eine Modellwahl. Das Übertragen gleicher Zahlenwerte zwischen zwei Charts definiert im Allgemeinen andere Ereignisse.

**[3] White, Blacklight.** [Volltext, Abschnitte 2 und 4](https://arxiv.org/pdf/2203.15963). Praxisbeispiel für kartesische Kerr-Schild-Rechnung, Kamera, kanonischen Impuls, Integration und Strahlungstransport. Vorzeichen der dortigen Karte nicht ungeprüft mit [1] kombinieren.

**[4] Gralla & Lupsasca, Null Geodesics of the Kerr Exterior.** [Volltext, Gl. 6–14 und spätere Fallunterscheidungen](https://arxiv.org/pdf/1910.12881). Separierte Vakuumgleichungen und elliptische Lösungen. Wichtig für Wiederverwendung des Phase-1-Lösers. Die Klassifikation an einer festen, einwärts blickenden Kamera umfasst nicht alle neuen Startzustände nach Spiegelung. Die Arbeit löst keinen allgemeinen Glaspfad und keinen BVH-Schnitt.

**[5] Perlick & Tsupko, Calculating black hole shadows.** [Volltext](https://arxiv.org/pdf/2105.07101). Winkelgröße des Schwarzschild-Schattens bei endlichem Kameraradius und Unterschiede zwischen Horizont, Schatten und kritischem Stoßparameter.

**[6] Frittelli, Kling & Newman, Spacetime perspective of Schwarzschild lensing.** [Volltext](https://arxiv.org/pdf/gr-qc/0001037). Exakte Linsengleichung und Bildordnungen ohne Dünnlinsenannahme. Die endliche Koordinatenkugel, ihre Silhouettenextremierung und die Pixelzahlen in diesem Paket sind eine eigene Anwendung.

## Glas, Frequenz und Energie

**[7] Chen & Kantowski, Cosmology With A Dark Refraction Index.** [Volltext, Abschnitt II, Gl. 3–4](https://arxiv.org/pdf/0802.1728#page=3). Kovariante und inverse Gordon-Metrik. Verwendet wird der allgemeine geometrisch-optische Teil für ein lineares isotropes transparentes Medium. Die kosmologische Anwendung der Autoren ist für die Szene ohne Bedeutung.

**[8] Pfeifer, Bezděková & Tsupko, Light deflection in axially symmetric stationary spacetimes filled with a moving medium.** [Volltext, Abschnitt III](https://arxiv.org/pdf/2510.01326). Allgemeiner Hamilton-Ansatz für Medien, Frequenz und Beobachter. Hier auf einen ortsfesten, stückweise homogenen, nichtdispersiven Index spezialisiert. Keine Anwendung der späteren Störungsentwicklung auf die starken Felder im Spiel.

**[9] Pharr, Jakob & Humphreys, Physically Based Rendering, 4. Auflage.** [Abschnitt 9.5, Dielectric BSDF](https://www.pbr-book.org/4ed/Reflection_Models/Dielectric_BSDF). Speziell der Unterschied zwischen Radiance- und Importance-Transport und der quadratische Indexfaktor bei Transmission. Die Modelle werden im lokalen Materialsystem ausgewertet.

**[10] Dieselben Autoren, [Abschnitt 9.3, Specular Reflection and Transmission](https://www.pbr-book.org/4ed/Reflection_Models/Specular_Reflection_and_Transmission).** Snell, exakte dielektrische Fresnel-Koeffizienten und Totalreflexion. Die kovariante Aktualisierung von $p_\mu$ im Paket setzt diese lokalen Gesetze über die stetige tangentiale Phase um.

**[11] Munirov & Fisch, Radiation in equilibrium with plasma and plasma effects on cosmic microwave background.** [Volltext, Gl. 22](https://arxiv.org/pdf/1903.05616#page=5). Beziehung der reduzierten spektralen Intensität. Hier nur zusammen mit den Modellannahmen aus [7–10] verwenden. Ein Plasma hat im Allgemeinen eine andere Dispersion als unser ideales Glas.

## Gekrümmte Schnittsuche, GPU und Verifikation

**[12] Mandal, Ayush & Chaudhuri, [Non-linear Monte Carlo Ray Tracing for Visualizing Warped Spacetime](https://www.cse.iitb.ac.in/~paragc/publication/2021-ivapp/).** Direkt verwandte Aufgabe mit vertrauter Umgebung, spiegelnden und diffusen Flächen. Ergänzend Müller, Boblest & Weiskopf, [Visualization Showcase, General-Relativistic Visualization](https://diglib.eg.org/server/api/core/bitstreams/a769976b-cf7d-4cfb-acbe-d46dd490e266/content) sowie Vincent et al., [GYOTO](https://arxiv.org/pdf/1109.4769). Diese Arbeiten motivieren explizite Objektwechselwirkungen und die Trennung von Lichtweg und Objekt. Die zeitbasierte KS-Hülle in diesem Paket ist eine eigene Ableitung und muss mit den realen numerischen Fehlern geprüft werden.

**[13] Microsoft, [DXR Functional Spec](https://microsoft.github.io/DirectX-Specs/d3d/Raytracing.html) und [RayDesc](https://learn.microsoft.com/en-us/windows/win32/direct3d12/raydesc).** Inline Raytracing, prozedurale Kandidaten, Ray-Intervalle, Reihenfolge und Commit-Verhalten. Eine lineare Hardware-Abfrage kann eine Kandidatenliste für eine gekrümmte Bahn liefern, sofern die Geometriehüllen geeignet erweitert werden. Den Schnitt ermittelt in diesem Design der Shader.

**[14] Laine, Karras & Aila, [Megakernels Considered Harmful](https://research.nvidia.com/sites/default/files/pubs/2013-07_Megakernels-Considered-Harmful/laine2013hpg_paper.pdf).** Ergänzend [PBRT, Mapping Path Tracing to the GPU](https://www.pbr-book.org/4ed/Wavefront_Rendering_on_GPUs/Mapping_Path_Tracing_to_the_GPU). Registerdruck und Divergenz sprechen für Arbeitslisten bei ungleich teuren Pfaden. Dagegen stehen zusätzlicher Speicherverkehr und Dispatch-Kosten. Auf der tatsächlich vorhandenen GPU beide Varianten messen.

**[15] PBRT, [A Better Path Tracer](https://www.pbr-book.org/4ed/Light_Transport_I_Surface_Reflection/A_Better_Path_Tracer).** Monte-Carlo-Gewichte, Multiple Importance Sampling und Russian Roulette. Die geraden Schattenverbindungen dieser Standardimplementierung benötigen im Kerr-Raum eine neue Herleitung.

**[16] SciPy, [solve_ivp](https://docs.scipy.org/doc/scipy/reference/generated/scipy.integrate.solve_ivp.html).** Dokumentierte Einschränkung der Ereignissuche bei mehreren Nullstellen pro Schritt. Das ist der Grund für kleine Testobjekte, Suche nach Extrema, unabhängige Gegenrechnung und verschärfte Wiederholung.

**[17] Microsoft, [Timing in D3D12](https://learn.microsoft.com/en-us/windows/win32/direct3d12/timing) und [GPU-based validation](https://learn.microsoft.com/en-us/windows/win32/direct3d12/using-d3d12-debug-layer-gpu-based-validation).** Zeitstempel, Queue-Frequenzen und ein separater GPU-Validierungslauf. Instrumentierte Shader nicht für Performancewerte verwenden.

**[18] James, von Tunzelmann, Franklin & Thorne, [Gravitational Lensing by Spinning Black Holes](https://arxiv.org/pdf/1502.03808).** Bündel statt einzelner zentraler Strahlen, endliche Pixel und mehrfach abgebildete Quellen. Motiviert gezieltes Supersampling im Darstellungsmodus, wenn sich Nachbarpfade stark unterscheiden. Ein schmaler Ring kann auch völlig zwischen primären Abtastpunkten liegen. Im maskenbasierten Abnahmetest ist absichtlich genau ein zentraler Strahl definiert.

## Eigene Entscheidungen des Pakets

Der Maßstab relativ zu den Kugeln, die Testkameras, die feste Abbildung der Weltkoordinaten, der Ausschlussbereich für den Spieler, die Testbudgets, die vorgeschlagene Materialabbildung und die Anordnung der Messungen sind technische Entscheidungen für dieses Projekt. Sie können außerhalb der fest definierten Vergleichsfälle verbessert werden. Den größten praktischen Gewinn müssen reale GPU-Messungen zeigen. Eine mit der alten Kerr-Scheibe gemessene Bildrate ist keine Prognose für die gemeinsame Szene.
