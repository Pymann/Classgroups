# Review: Class Groups — Compiler-Checked Component Wiring with C++20 Templates

**Datum:** 28. Dezember 2026  
**Geprüfter Stand:** [`bcc2c822327180daa59053e289a1ba3f0ceb2ebd`](https://github.com/Pymann/Classgroups/commit/bcc2c822327180daa59053e289a1ba3f0ceb2ebd)  
**Gegenstand:** [Paper (PDF)](https://github.com/Pymann/Classgroups/blob/bcc2c822327180daa59053e289a1ba3f0ceb2ebd/paper/classgroups.pdf), LaTeX-Quelltext, Referenzimplementierung, Tests und Benchmarks.  
**Art:** KI-gestütztes technisches Pre-Submission-Review; kein formelles Peer Review.

## 1. Gesamturteil

**Veröffentlichungswürdiges Thema; vor einer wissenschaftlichen Einreichung sind substantielle Überarbeitungen empfehlenswert (Major Revision).**

Class Groups behandeln eine Lücke zwischen objektorientierter Programmierung und Softwarearchitektur: Eine Klasse beschreibt Objekte, eine Class Group die Struktur eines Subsystems zusammenarbeitender Objekte. Der zentrale Beitrag ist nicht lediglich eine Variante der Dependency Injection, sondern eine explizite, statisch überprüfbare Instanztopologie mit kontextbezogener Verhaltenskomposition.

| Kriterium | Einschätzung |
|---|---:|
| Grundidee | 9/10 |
| Verständlichkeit | 8/10 |
| Technische Umsetzung | 7/10 |
| Wissenschaftliche Abgrenzung | 6/10 |
| Experimentelle Evaluation | 6/10 |
| Veröffentlichungsreife | 7/10 |

Die Bewertungen sind eine qualitative Einschätzung und keine standardisierte wissenschaftliche Bewertung.

**Stärken:**
- Benannte Instanzen statt ausschließlich klassenbezogener Abhängigkeiten.
- Koordinationsmethoden außerhalb der ursprünglichen Klassen.
- Explizite, kompilierzeitliche Prüfung der erlaubten Beziehungen.
- Zyklische Beziehungsgraphen ohne manuelle Verknüpfung jedes lokalen Objektzeigers.
- Hierarchische Komposition mit Subgroups, Ports und Exports.
- Architekturanalyse per `static_assert` und Graphviz-Ausgabe aus dem Modell.
- Überschaubare, unter MIT lizenzierte Referenzimplementierung mit positiven und negativen Tests.

## 2. Kritische Befunde

Beide folgenden Gegenbeispiele wurden gegen den geprüften Header mit GCC 14.2 reproduziert. Sie sollten als Regressionstests aufgenommen werden. Sie demonstrieren Fehler in der Implementierung, nicht die grundsätzliche Unmöglichkeit des Modells.

### CG-R1 — Erreichbarkeitsanalyse übersieht Zugriff über eine verschachtelte Gruppe (P0)

**Betroffene Aussage:** Abschnitt 4 („Architecture rules are assertions“): Die Analyse deckt den gesamten Gruppenbaum ab; ein neu hinzugefügter Abhängigkeitspfad verletzt die entsprechende statische Regel.

**Befund:** `visible_inside()` delegiert bei qualifizierten Namen an `visible_outside()`. Letztere akzeptiert am Ende des Pfades neben Instanzen auch Subgroups. Damit wird eine Kante wie `sees<"outer.inner">` akzeptiert. Sie liefert eine Gruppe zurück, über deren öffentlichen Indexoperator die exportierten Instanzen erreichbar sind. `flat_index()` zählt hingegen ausschließlich konkrete Instanzen als Vertices. `flat_instance_edges()` ignoriert das nicht auflösbare Ziel stillschweigend.

- [Sichtbarkeit, Zeilen 335–360](https://github.com/Pymann/Classgroups/blob/bcc2c822327180daa59053e289a1ba3f0ceb2ebd/include/classgroup.hpp#L335-L360)
- [Graphanalyse, Zeilen 935–962](https://github.com/Pymann/Classgroups/blob/bcc2c822327180daa59053e289a1ba3f0ceb2ebd/include/classgroup.hpp#L935-L962)

**Minimales Gegenbeispiel** (`nested_edge.cpp`):

```cpp
#include "classgroup.hpp"
#include <iostream>
using namespace cg::literals;

struct Value { int n = 7; };

template<class S> struct Read {
    int read() {
        return cg::self(this).see("outer.inner"_i)["value"_i].n;
    }
};

struct Inner {
    using instances = cg::instances<cg::instance<"value", Value>>;
};

struct Outer {
    using instances = cg::instances<>;
    using subgroups =
        cg::subgroups<cg::subgroup<"inner", Inner>>;
};

struct Spec {
    using instances = cg::instances<
        cg::instance<"reader", Value, cg::sees<"outer.inner">,
                     cg::methods<Read>>>;
    using subgroups =
        cg::subgroups<cg::subgroup<"outer", Outer>>;
};

using G = cg::group<Spec>;
static_assert(!cg::reaches_v<G, "reader", "outer.inner.value">);

int main() {
    G g;
    std::cout << g["reader"_i].read() << "\n";
    std::cout << cg::to_dot<G>();
}
```

Vom Repository-Root aus:

```sh
g++ -std=c++20 -O2 -Iinclude nested_edge.cpp -o nested_edge
./nested_edge
```

**Beobachtung:** Kompiliert; Laufzeitausgabe `7`. Die statische Assertion verneint die Erreichbarkeit, obwohl der Zugriff tatsächlich möglich ist. DOT erzeugt zudem eine Kante zu `"outer.inner"`, die keine konkrete Instanz des modellierten Graphen ist.

**Empfehlung:** Kanten nur auf konkrete Instanzen oder Ports zulassen; bei qualifizierten Kanten muss der Endpunkt eine exportierte Instanz sein. Der öffentliche Indexoperator kann weiterhin exportierte Gruppen zurückgeben. Alternativ müsste das Graphmodell Gruppen als Kantenendpunkte und deren Exportzugriffe explizit berücksichtigen. Keine gültige Kante darf stillschweigend aus dem analysierten Graphen verschwinden.

**Abnahmekriterium:** Das Gegenbeispiel wird mit einem gezielten Diagnostic abgelehnt, oder die statische Analyse erkennt den tatsächlichen Pfad.

### CG-R2 — Initialisierungshook kann indirekt einen ungebundenen Port erreichen (P0)

**Betroffene Aussage:** Abschnitt 3.5: „a hook never observes an unbound port.“

**Befund:** Das aktuelle `finish_sub()` bindet die Ports eines Kindes und führt unmittelbar dessen Hooks aus. Eine andere Subgroup desselben Parents kann zu diesem Zeitpunkt noch offene Ports besitzen. Über einen typkorrekten Interface-Port kann der Hook eine Koordinationsmethode eines Parent-Nodes aufrufen, die auf die andere Subgroup zugreift.

- [Initialisierung, Zeilen 813–842](https://github.com/Pymann/Classgroups/blob/bcc2c822327180daa59053e289a1ba3f0ceb2ebd/include/classgroup.hpp#L813-L842)
- [Port-Dereferenzierung, Zeilen 798–810](https://github.com/Pymann/Classgroups/blob/bcc2c822327180daa59053e289a1ba3f0ceb2ebd/include/classgroup.hpp#L798-L810)

Ablauf:

```
A.leaf.on_wired()
  -> A.parent (bereits gebundener Interface-Port)
  -> ParentRead::read()
  -> B.leaf.read()
  -> B.data (noch ungebundener Port)
```

**Minimales Gegenbeispiel** (`port_hook.cpp`):

```cpp
#include "classgroup.hpp"
#include <cstdio>
using namespace cg::literals;

struct Interface {
    virtual int read() = 0;
    virtual ~Interface() = default;
};
struct ParentBase : virtual Interface {};
struct Data { int n = 7; };
struct LeafA { int n = 0; };

template<class S> struct AHook {
    void on_wired() {
        cg::self(this).n = cg::self(this).see("parent"_i).read();
    }
};

struct A {
    using ports = cg::ports<cg::port<"parent", Interface>>;
    using instances = cg::instances<
        cg::instance<"leaf", LeafA, cg::sees<"parent">,
                     cg::methods<AHook>>>;
};

template<class S> struct BRead {
    int read() { return cg::self(this).see("data"_i).n; }
};

struct B {
    using ports = cg::ports<cg::port<"data", Data>>;
    using instances = cg::instances<
        cg::instance<"leaf", LeafA, cg::sees<"data">,
                     cg::methods<BRead>>>;
};

template<class S> struct ParentRead : virtual Interface {
    int read() override {
        return cg::self(this).see("b.leaf"_i).read();
    }
};

struct Root {
    using instances = cg::instances<
        cg::instance<"parent", ParentBase, cg::sees<"b.leaf">,
                     cg::methods<ParentRead>>,
        cg::instance<"data", Data>>;
    using subgroups = cg::subgroups<
        cg::subgroup<"a", A, cg::bind<"parent", "parent">>,
        cg::subgroup<"b", B, cg::bind<"data", "data">>>;
};

int main() {
    cg::group<Root> g;
    std::printf("%d\n", g["a.leaf"_i].n);
}
```

Vom Repository-Root aus:

```sh
g++ -std=c++20 -O0 -fsanitize=undefined \
    -fno-sanitize-recover=all -Iinclude port_hook.cpp -o port_hook
./port_hook
```

**Beobachtung:**

```
include/classgroup.hpp:807:58: runtime error: reference binding to null pointer of type 'struct Data'
```

**Empfehlung:** Konstruktion in drei für den gesamten Gruppenbaum getrennte Phasen aufteilen:

1. Sämtliche Instanzen und Subgroups konstruieren, ohne Hooks auszuführen.
2. Alle Ports im Gruppenbaum rekursiv binden.
3. Erst danach die `on_wired()`-Hooks in einer definierten Reihenfolge ausführen.

Ein bereits konstruiertes Objekt hat dabei nicht notwendigerweise seinen eigenen Hook abgeschlossen. Das Paper muss diese Einschränkung explizit nennen. Kanten beschreiben keine Initialisierungsabhängigkeiten.

**Abnahmekriterium:** Das Gegenbeispiel läuft unter UBSan ohne Fehler und gibt `7` aus, unabhängig davon, ob die Subgroups A und B in der Deklaration vertauscht sind. Ergänzend Hooks in portfreien verschachtelten Subgroups, Exception-Unwinding und Rückrufe während Phase 3 testen.

## 3. Wissenschaftlicher Beitrag und Related Work

Der originäre Beitrag sollte vorsichtig als Kombination aus drei Eigenschaften formuliert werden:

1. Eine deklarative, fest definierte und besitzende Topologie benannter Objektinstanzen mit kontextabhängigen Koordinationsmethoden.
2. Eine C++20-Bibliotheksabbildung mit typisierten lokalen Kanten statt je eines Laufzeitzeigers pro Kante.
3. Statische Architekturprädikate über die deklarierte Topologie, ohne separaten Codegenerator oder notwendige Compilererweiterung.

Das ist kein nachgewiesener weltweiter Erstheitsanspruch; eine weitergehende Literaturrecherche ist für eine wissenschaftliche Einreichung weiterhin sinnvoll.

Die bestehenden Related Works (ArchJava, Mixin Layers, nesC, Family Polymorphism, Units, Fruit und Boost.DI) sind passend. Besonders folgende Arbeiten sollten zusätzlich diskutiert werden:

| Ansatz | Überschneidung | Mögliche Abgrenzung |
|---|---|---|
| DCI (Data, Context and Interaction) | Trennung von Objektzustand und kontextbezogenem Interaktionsverhalten; Rollen und Objektgemeinschaften | Statische, fest deklarierte, besitzende Instanztopologie und erlaubte Kanten |
| Object Teams | Rollen, die Objekte um Verhalten erweitern, und Teams als Kontext | C++-Bibliothek; statische benannte Instanzen und expliziter Beziehungsgraph |
| Jiazzi | Komponenten, Mixins und zyklische Verbindungen für Java | Objektinstanzen und ihre Topologie statt primär modularer Binärkomponenten |
| NASA F´ / FPP | Deklarative Instanzen, Ports und Topologien in C++ | Template-basierte Umsetzung statt Codegenerierung; lokale typisierte Kanten |
| ArchJava | Architektur und kontrollierte Kommunikation | Kein Eingriff in die Sprache, dafür schwächere Garantie im Hinblick auf Kommunikationsintegrität |

### DCI als besonders wichtige verwandte Arbeit

Reenskaug und Coplien argumentieren ebenfalls, dass Klassen die Zusammenarbeit von Objekten nicht ausreichend sichtbar machen. DCI verbindet Kontext, Rollen und Interaktionsmethoden und diskutiert unter anderem C++-Templates als möglichen Implementierungsmechanismus. Die Grundmotivation allein sollte daher nicht als Neuheit behauptet werden.

**Relevante Quellen:**

- Trygve Reenskaug und James O. Coplien, *The DCI Paradigm: Taking Object Orientation Into the Architecture World*: https://fulloo.info/Documents/CoplienReenskaugASA2012.pdf
- DCI-Projektbeschreibung: https://dci.github.io/
- *Object Teams Java Language Definition*: https://d-nb.info/1212509099/34
- S. McDirmid, M. Flatt, W. C. Hsieh, *Jiazzi: New-Age Components for Old-Fashioned Java*, OOPSLA 2001, DOI: https://doi.org/10.1145/504311.504298
- NASA F´, *Core Constructs: Ports, Components, and Topologies*: https://fprime.jpl.nasa.gov/latest/docs/user-manual/overview/03-port-comp-top/
- FPP User's Guide, *Defining Topologies*: https://nasa.github.io/fpp/fpp-users-guide

## 4. Präzisierung der Garantien und Formulierungen

| Aussage im Paper | Empfohlene Präzisierung |
|---|---|
| „wiring has no run-time phase“ | Lokale Kanten benötigen keine separate Laufzeitverknüpfung. Subgroup-Ports speichern und binden Zeiger zur Laufzeit. |
| „Cycles are harmless“ | Zyklen des deklarierten Beziehungsgraphen sind zulässig; rekursive Aufrufe, Hook-Abhängigkeiten und Lebensdauerprobleme sind davon getrennt. |
| „A node without edges has the size of its class“ | Bei geeigneten Basisklassen, leeren Mixins, ABI und Compiler-Optimierungen kann der zusätzliche Speicherbedarf entfallen. Kein allgemeines Standard-C++-Größenversprechen. |
| „without macros“ | Ohne vom Anwender benötigte Makros. Intern existieren Präprozessor-Makros und optionale Compilerintrinsics mit Standard-Fallback. |
| „an undeclared access does not compile“ | Die Garantie gilt für instanziierte `see()`-Aufrufe und die spezifizierten Zugriffswege; nicht für sämtliche möglichen Kommunikationswege in C++. |
| „ordinary classes“ | Basisklassen müssen für öffentliche Ableitung und Konstruktion durch die Library geeignet sein (z. B. nicht `final`). |
| „The position ... is a compile-time constant“ | Das Layout der lokalen, by-value gespeicherten Nodes erlaubt statisch auflösbare Zugriffe; Ports und virtuelle Interface-Konvertierungen gesondert behandeln. |

Außerdem:

- Graph der Zugriffsberechtigungen, tatsächlichen Aufrufgraph, Initialisierungsabhängigkeiten und Besitzhierarchie klar voneinander unterscheiden.
- Architekturanalyse als Aussage über den deklarierten `sees`-Graphen formulieren, nicht als vollständigen Nachweis aller Kommunikationspfade eines C++-Programms.
- Konstruktor-/Destruktor-Einschränkungen polymorpher Mixins sowie die Grenzen expliziter Instanziierung vertiefen.
- Für die Angabe von ca. 920 Zeilen die Zählweise nennen: Im geprüften Header ergeben sich 919 Zeilen ohne Leerzeilen und reine `//`-Kommentare (1.136 physische Zeilen). Die erwähnte 155-Zeilen-Minimalversion sollte als Nachvollziehbarkeitsartefakt ebenfalls bereitgestellt werden.

## 5. Evaluation und Reproduzierbarkeit

### Vorhandener Benchmark

Die im Paper berichteten dynamischen Instruktionszahlen pro Schritt sind nachvollziehbar eingeordnet:

| Compiler | Class Group | Manual | Interfaces |
|---|---:|---:|---:|
| GCC | 26,75 | 27,75 | 57,25 |
| Clang | 27,38 | 27,38 | 65,88 |

Der Benchmark zeigt, dass die Abstraktion in diesem konkreten Test keinen zusätzlichen Instruktionsaufwand gegenüber der getesteten manuellen Pointer-Verknüpfung erfordert. Die Aussage sollte nicht als universelle Performancegarantie verstanden werden.

**Verbesserungen:**

- Eine zusätzliche manuelle Baseline mit genau einem Owner-Pointer pro verknüpfter Instanz und derselben Speicheranordnung wie bei Class Groups hinzufügen. Damit lässt sich der Preis der Template-Abstraktion isolieren.
- Die Baselines mit konkreten und virtuellen Schnittstellen unterscheiden. Die vorhandene Interface-Variante nutzt virtuelle Aufrufe (auch am Einstieg in den Lauf), separate Heap-Allokationen und eine andere Repräsentation. Sie isoliert deshalb weder die Kosten der Dependency Injection noch ausschließlich die Kosten eines einzelnen virtuellen Aufrufs.
- Speichervergleich um polymorphe Mixins und Port-Bindings ergänzen.
- Ergebnisse für unterschiedliche Gruppengrößen, Kantendichten und Verschachtelungstiefen erfassen; Compile-Time und optional Peak-RSS dokumentieren.
- Laufzeitmessungen mit Rohdaten, Compiler-/CPU-Version, Kommandozeilen (inklusive Callgrind), Messreihenfolge und ggf. rotierter Reihenfolge der Varianten reproduzierbar machen.
- Eine größere realistische Fallstudie aufnehmen, die auch den Nutzen für die Architekturänderung demonstriert: beispielsweise Änderung einer Zugriffskante, Austausch eines Services gegen einen Mock oder eine unerwünschte transitive Abhängigkeit.

Die [AIML-Spezifikation, Kapitel 58](https://github.com/Pymann/aiml/blob/masterv2/spec/58_classgroups.md), berichtet bereits über den praktischen Einsatz von Class Groups in mehreren Projekten. Das könnte als Motivation und Fallstudie dienen, sofern die Angaben und konkreten Änderungen nachvollziehbar belegt werden. Eine feste Revision dieser Spezifikation und der Fallstudie zitieren.

## 6. Durchgeführte Überprüfung

| Prüfung | Ergebnis |
|---|---|
| GCC 14.2: 26 negative Compilation-Tests | Alle 26 mit erwartetem Diagnostic abgelehnt |
| GCC 14.2: Basic- und Beispieltests, optimiert | Bestanden |
| GCC 14.2: Basic- und Beispieltests mit ASan/UBSan | Bestanden, Leak-Erkennung in der Sandbox deaktiviert |
| Graphviz-Ausgabe des Beispiels | Entsprach der erwarteten Ausgabe |
| C++23-Test mit explizitem Objektparameter | Bestanden |
| Laufzeitbenchmark mit GCC 14.2 | Ausgeführt; Ergebniswerte stimmten zwischen Varianten überein |
| Zusätzlicher Test CG-R1 | Gegenbeispiel reproduziert |
| Zusätzlicher Test CG-R2 | UBSan-Laufzeitfehler reproduziert |
| PDF | Alle sechs Seiten visuell geprüft |

Eine eigene Messung auf der geteilten Ausführungsumgebung mit GCC 14.2 ergab Mediane von 6,086 ns (Group), 7,227 ns (Hand), 12,279 ns (Virtual) sowie 1136 / 1144 / 1112 Byte für Group / Hand / reine Services. Die Laufzeitquantile waren breit; diese Messung bestätigt nicht die exakten Zeiten des Papers und ist kein Ersatz für die ursprüngliche Benchmarkreihe.

**Einschränkungen des Reviews:** GCC 13, Clang und die ursprünglichen Callgrind-Instruktionszahlen wurden nicht unabhängig reproduziert. LeakSanitizer musste aufgrund der Sandbox deaktiviert werden. Das vorhandene PDF wurde geprüft; eine Neukompilierung des LaTeX-Dokuments war aufgrund fehlender `pdflatex.fmt` nicht möglich. Die Aussagen zur Originalität sind auf die konsultierten verwandten Arbeiten beschränkt.

## 7. Darstellung und Publikationsstrategie

Das sechsseitige PDF ist insgesamt professionell und verständlich gesetzt. Die Codebeispiele sind teilweise recht klein; insbesondere die umfangreiche erste Abbildung sollte bei einer anderen Formatvorlage auf Lesbarkeit geprüft werden. PDF-Titel und Autor-Metadaten fehlen. Eine zur Einreichung passende Formatvorlage und ein eindeutiger Artefaktverweis sollten ergänzt werden.

| Veröffentlichungsort | Einschätzung |
|---|---|
| arXiv (cs.PL / cs.SE) | Geeignet als Preprint nach Behebung der kritischen Befunde |
| ACCU / Overload | Gut geeignet für einen praxisorientierten Fachartikel |
| C++Now / CppCon | Interessantes Vortragsthema |
| Onward! | Interessant für das zugrunde liegende Programmiermodell |
| OOPSLA | Ambitioniert; erfordert vertiefte Abgrenzung, Begründung und Evaluation |

Diese Tabelle ist eine Einschätzung der thematischen Passung, keine Annahmeprognose oder Prüfung konkreter aktueller Einreichungsbedingungen.

## 8. Priorisierte Aufgaben vor Veröffentlichung

### P0 — Korrektheit der Kerngarantien

- [ ] CG-R1 beheben: Kantenendpunkte und Architekturgraph konsistent machen.
- [ ] CG-R2 beheben: gruppenbaumweite Portbindung vor jeglichen Hooks.
- [ ] Beide Gegenbeispiele dauerhaft als Regressionstests aufnehmen.
- [ ] Garantien, Vorbedingungen und Grenzen in Abstract, Model, Implementation und Conclusion konsistent formulieren.

### P1 — Wissenschaftlicher Beitrag und Evidenz

- [ ] DCI, Object Teams, Jiazzi und F´ in Related Work ergänzen und abgrenzen.
- [ ] Die Neuheit der konkreten Kombination herausarbeiten, statt einen umfassenden Erstheitsanspruch zu erheben.
- [ ] Owner-Pointer-Benchmark und statisch/dynamisch unterschiedliche Baselines ergänzen.
- [ ] Reale AIML-Fallstudie mit nachvollziehbarer Architekturevolution darstellen.
- [ ] Rohmessdaten und Befehle dokumentieren; alle Compiler erneut testen.

### P2 — Publikationsartefakt

- [ ] PDF-Metadaten ergänzen und Layout in der Zielvorlage überprüfen.
- [ ] Minimalimplementierung (155 Zeilen) und Zählweise dokumentieren.
- [ ] Festes Release/Tag mit Paper, Implementierung, Tests und reproduzierbaren Benchmarks bereitstellen.
- [ ] Preprint veröffentlichen und fachliches Feedback einholen.

## 9. Fazit

Class Groups sind als Architekturabstraktion interessant, gerade weil die Zusammenarbeit von Objekten selbst zum deklarativen und statisch prüfbaren Artefakt wird. Die Kombination aus benannten Instanzen, Koordinationsmethoden, typisierten Kanten und Architekturanalyse ist ein überzeugender Ansatz für kleine, langlebige Subsysteme.

Die beiden reproduzierten Implementierungsfehler müssen vor einer Veröffentlichung mit den gegenwärtig formulierten Garantien korrigiert werden. Mit diesen Korrekturen, einer stärkeren Abgrenzung zu DCI und anderen verwandten Arbeiten sowie zusätzlichen fairen Baselines ist das Paper ein guter Kandidat für einen Preprint und eine anschließende fachliche Diskussion.
