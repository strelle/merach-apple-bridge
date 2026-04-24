"""Normen und Formeln fuer die Trainings-Metriken.

Quellen:
  - Power Zones: Andrew Coggan, "Training and Racing with a Power Meter" (2. Auflage).
    7-Zonen-Modell rel. zur FTP (Functional Threshold Power).
  - MET-Werte: ACSM's Guidelines for Exercise Testing and Prescription, 10. Auflage.
  - Energieumrechnung: ACSM Metabolic Equations, Net Kalorien-Kalkulation.
  - WHO Aktivitaetsempfehlungen: "Global Recommendations on Physical Activity
    for Health" (2020).
"""

from __future__ import annotations

from dataclasses import dataclass


# =================================================================
# Power Zones (Coggan 7-Zonen, % der Functional Threshold Power)
# =================================================================

@dataclass(frozen=True)
class Zone:
    number: int
    name_de: str
    name_en: str
    ftp_low: float   # Prozent der FTP (untere Grenze)
    ftp_high: float  # Prozent der FTP (obere Grenze, incl.)
    color: str       # Hex
    short_hint: str  # 1 Zeile Laien-Erklaerung
    long_hint: str   # Laengere Erklaerung


POWER_ZONES: list[Zone] = [
    Zone(
        1, "Aktive Erholung", "Active Recovery",
        0.0, 0.55, "#4a90e2",
        "Sehr leicht — 'Unterhaltungstempo'. Erholt den Koerper aktiv.",
        "Fuer Regenerationseinheiten nach intensiven Tagen. Puls kaum erhoeht, "
        "Atmung ruhig. Laengere Einheiten moeglich, kein Trainingsreiz fuer "
        "die Ausdauer.",
    ),
    Zone(
        2, "Grundlagenausdauer", "Endurance",
        0.56, 0.75, "#7ed321",
        "Leicht — Fettstoffwechsel-Zone. Lange Einheiten gut erträglich.",
        "Die wichtigste Zone fuer die aerobe Basis. 70-90 % aller Trainings"
        "zeit typischer Ausdauerathleten. Verbessert Kapillarisierung, "
        "Mitochondrien und Fettverbrennung. Man kann sich noch ganze "
        "Saetze unterhalten.",
    ),
    Zone(
        3, "Tempo", "Tempo",
        0.76, 0.90, "#f5a623",
        "Mittel — 'Komfortabel schnell'. Gute Einheit fuer 30-90 Min.",
        "Training knapp unterhalb der anaeroben Schwelle. Verbessert die "
        "Muskelausdauer und die Faehigkeit, laengere Anstiege zu halten. "
        "Sprechen ist noch moeglich, aber in kurzen Saetzen.",
    ),
    Zone(
        4, "Entwicklung (Schwelle)", "Lactate Threshold",
        0.91, 1.05, "#f08a24",
        "Intensiv — an der Schwelle. Laktat beginnt anzusteigen.",
        "Das ist deine FTP-Zone. 20-40 Minuten haltbar. Trainiert die "
        "Faehigkeit, Laktat zu puffern und hohe Dauerleistung zu halten. "
        "Atmung rhythmisch, Sprechen nur noch kurz.",
    ),
    Zone(
        5, "VO2max", "VO2max",
        1.06, 1.20, "#d0021b",
        "Sehr hart — maximale Sauerstoffaufnahme. Intervalltraining.",
        "3-8-Minuten-Intervalle. Entwickelt die maximale Sauerstoffaufnahme "
        "(VO2max). Sprechen nicht mehr moeglich, schwere Atmung. "
        "Verbessert die Leistungs-Decke.",
    ),
    Zone(
        6, "Anaerob", "Anaerobic Capacity",
        1.21, 1.50, "#9b1a1a",
        "Extrem — 30-120s hochintensiv. Stoffwechselbelastung.",
        "Kurze, harte Intervalle. Trainiert die anaerobe Kapazitaet und "
        "Laktatpufferung bei sehr hoher Intensitaet. Starkes Brennen in "
        "den Beinen.",
    ),
    Zone(
        7, "Neuromuskulaer (Sprint)", "Neuromuscular Power",
        1.51, 10.0, "#4a148c",
        "Sprint — wenige Sekunden mit Maximalkraft.",
        "Sprint- und Antrittstraining. < 30 s Dauer. Entwickelt die "
        "neuromuskulaere Leistungs-Spitze.",
    ),
]


def zone_for_power(power_w: float, ftp_w: float) -> Zone:
    """Welche Zone liegt bei aktueller Leistung an?"""
    if ftp_w <= 0:
        return POWER_ZONES[0]
    ratio = power_w / ftp_w
    for z in POWER_ZONES:
        if z.ftp_low <= ratio <= z.ftp_high:
            return z
    return POWER_ZONES[-1]


# =================================================================
# MET-Werte (Metabolic Equivalent of Task)
# =================================================================
# Nach ACSM: 1 MET = 3.5 ml O2/kg/min Ruheverbrauch.
# Fuer Rad ergometer gibt es eine lineare Naeherung aus Watt.

def met_from_power(power_w: float, body_mass_kg: float = 75.0) -> float:
    """ACSM-Formel (Rad ergometer, geschlossene Kette):
      VO2 (ml/kg/min) = 1.8 * W / kg + 3.5 + 3.5
    MET = VO2 / 3.5"""
    if body_mass_kg <= 0:
        return 0.0
    vo2 = 1.8 * power_w / body_mass_kg + 7.0
    return vo2 / 3.5


def met_intensity_label(met: float) -> tuple[str, str]:
    """WHO-Klassifikation nach MET-Wert."""
    if met < 3.0:
        return ("Leicht", "Unterhalb der WHO-Zaehlgrenze fuer Aktivitaet.")
    if met < 6.0:
        return ("Moderat", "Zaehlt zu den 150 Min moderater Aktivitaet/Woche.")
    return ("Intensiv", "Zaehlt doppelt: 75 Min/Woche reichen fuer das WHO-Ziel.")


# =================================================================
# Energie / Kalorien
# =================================================================
# Mechanische Arbeit:  W = Watt * Sekunden / 1000 kJ
# Metabolischer Aufwand: mechan. Effizienz ~22 % beim Radfahren.

HUMAN_CYCLING_EFFICIENCY = 0.22      # gut belegt in der Literatur, 20-25 %
KJ_PER_KCAL = 4.184


def kjoules_mechanical(power_samples: list[tuple[float, float]]) -> float:
    """Integriere Leistung ueber Zeit. Input: [(t_sekunden, watt), ...]."""
    if len(power_samples) < 2:
        return 0.0
    total_ws = 0.0
    for (t0, p0), (t1, p1) in zip(power_samples, power_samples[1:]):
        dt = max(0.0, t1 - t0)
        total_ws += 0.5 * (p0 + p1) * dt
    return total_ws / 1000.0  # kJ


def kcal_from_mechanical_kj(kj: float, efficiency: float = HUMAN_CYCLING_EFFICIENCY) -> float:
    """Metabolische Kalorien = mech. Arbeit / Wirkungsgrad / 4.184."""
    if efficiency <= 0:
        return 0.0
    return kj / efficiency / KJ_PER_KCAL


# =================================================================
# WHO Aktivitaets-Empfehlung
# =================================================================

WHO_MODERATE_MIN_PER_WEEK = 150
WHO_VIGOROUS_MIN_PER_WEEK = 75


def who_progress(moderate_min: float, vigorous_min: float) -> float:
    """Anteil des WHO-Wochenziels in Prozent. Vigorous zaehlt doppelt."""
    equiv = moderate_min + 2.0 * vigorous_min
    return min(100.0, 100.0 * equiv / WHO_MODERATE_MIN_PER_WEEK)


# =================================================================
# Einsteiger-Defaults
# =================================================================

DEFAULT_FTP_W = 150           # konservativ fuer Hobby
DEFAULT_BODY_MASS_KG = 75
