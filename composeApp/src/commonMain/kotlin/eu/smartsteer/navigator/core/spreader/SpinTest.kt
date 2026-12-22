package eu.smartsteer.navigator.core.spreader

import kotlin.math.abs

/**
 * Kreator próby kręconej (etap 20b): rolnik zdejmuje / wyłącza talerze, podstawia worek pod LEWĄ zasuwę,
 * wybiera otwarcie i czas → START otwiera lewą zasuwę na zadany % (na postoju, bez względu na prędkość),
 * po czasie zasuwa sama się zamyka → wpisuje zważone kg → punkt krzywej wydatku.
 *
 * Kolejne próby: kreator podpowiada następne otwarcie z [SUGGESTED] (pierwsze jeszcze niezmierzone).
 * STOP w każdej chwili zamyka zasuwę; wtedy czas próby = faktyczny czas otwarcia (wynik nadal poprawny).
 */
class SpinTest(existing: List<CalPoint> = emptyList()) {
    enum class Phase { SETUP, RUNNING, WEIGH }

    var phase = Phase.SETUP; private set
    var openingPct = suggestNext(existing); private set
    var seconds = 60.0; private set
    /** Czas faktycznie otwartej zasuwy w bieżącej próbie, s. */
    var elapsedS = 0.0; private set
    /** Próby zrobione w tym kreatorze (do zapisania). */
    val points = mutableListOf<CalPoint>()
    private val known = existing.toMutableList()

    val remainingS get() = (seconds - elapsedS).coerceAtLeast(0.0)

    fun setOpening(pct: Double) { if (phase == Phase.SETUP) openingPct = pct.coerceIn(5.0, 100.0) }
    fun setSeconds(s: Double) { if (phase == Phase.SETUP) seconds = s.coerceIn(10.0, 300.0) }

    fun start() { if (phase == Phase.SETUP) { elapsedS = 0.0; phase = Phase.RUNNING } }

    /** STOP przed czasem — zasuwa zamknięta, przejście do ważenia (jeśli coś się wysypało). */
    fun stop() {
        if (phase != Phase.RUNNING) return
        phase = if (elapsedS >= 1.0) Phase.WEIGH else Phase.SETUP
    }

    /** Krok co [dtMs]; zwraca otwarcie lewej zasuwy % do wysłania (0 = zamknięta). */
    fun step(dtMs: Int): Double {
        if (phase != Phase.RUNNING) return 0.0
        elapsedS += dtMs / 1000.0
        if (elapsedS >= seconds) { elapsedS = seconds; phase = Phase.WEIGH; return 0.0 }
        return openingPct
    }

    /** Zważone [kg] → punkt krzywej; null = zła wartość (zostaje w ważeniu). */
    fun weighed(kg: Double): CalPoint? {
        if (phase != Phase.WEIGH || kg <= 0 || elapsedS <= 0) return null
        val p = CalPoint(openingPct, elapsedS, kg)
        points.removeAll { abs(it.openingPct - p.openingPct) <= 0.5 }
        points += p
        known.removeAll { abs(it.openingPct - p.openingPct) <= 0.5 }
        known += p
        phase = Phase.SETUP
        openingPct = suggestNext(known)
        elapsedS = 0.0
        return p
    }

    /** Ważenie odrzucone (np. worek się przesunął) — powtórka tego samego otwarcia. */
    fun discard() { if (phase == Phase.WEIGH) { phase = Phase.SETUP; elapsedS = 0.0 } }

    /** Wszystkie próby: dotychczasowe + nowe (nowe zastępują te na tym samym otwarciu). */
    fun merged(): List<CalPoint> = known.sortedBy { it.openingPct }

    companion object {
        /** Zalecane otwarcia prób: wystarczą 3 (20/40/60 %), więcej — dokładniejsza krzywa. */
        val SUGGESTED = listOf(20.0, 40.0, 60.0, 80.0, 30.0, 50.0, 70.0, 100.0)

        fun suggestNext(done: List<CalPoint>): Double =
            SUGGESTED.firstOrNull { s -> done.none { abs(it.openingPct - s) <= 2.0 } } ?: 50.0
    }
}

/** Ręczne ustawienie zasuwy na ekranie: AUTO (wg sekcji Navigatora), WYŁ. (zamknięta na stałe). */
enum class GateMode { AUTO, OFF }

/** Alarmy rozsiewacza (tekst na ekranie i Mapie). */
enum class SpreaderAlarm(val text: String, val loud: Boolean) {
    LINK("Brak łączności z płytką rozsiewacza", true),
    GATE_ERROR("Błąd siłownika zasuwy", true),
    FAILSAFE("Płytka zamknęła zasuwy (brak poleceń)", true),
    OUT_OF_RANGE("Dawka poza zakresem zasuw — zmień prędkość", false),
    NOT_CALIBRATED("Brak próby kręconej — zrób kalibrację", false),
    RESERVE("Rezerwa nawozu w zbiorniku", false),
}

/** Bieżące alarmy (łączność, kalibracja, zakres — tylko przy pracy, START) z wyniku kroku komputera i stanu płytki. */
fun spreaderAlarms(
    running: Boolean, calibrated: Boolean, outOfRange: Boolean, reserve: Boolean, linkOk: Boolean, status: SpreaderStatus?,
): List<SpreaderAlarm> = buildList {
    if (running && !linkOk) add(SpreaderAlarm.LINK)
    if (status != null && (status.leftError || status.rightError)) add(SpreaderAlarm.GATE_ERROR)
    if (running && status != null && status.failsafe) add(SpreaderAlarm.FAILSAFE)
    if (running && !calibrated) add(SpreaderAlarm.NOT_CALIBRATED)
    else if (running && outOfRange) add(SpreaderAlarm.OUT_OF_RANGE)
    if (reserve) add(SpreaderAlarm.RESERVE)
}

/** Fragment JSON o rozsiewie do raportu pola; null — rozsiewacz nie pracował (mniej niż 1 kg). */
fun spreadReportJson(c: SpreaderConfig, usedKg: Double, workedHa: Double): String? {
    if (usedKg < 1.0 || workedHa < 0.001) return null
    fun r1(v: Double) = (kotlin.math.round(v * 10) / 10).toString()
    fun q(s: String) = "\"" + s.replace("\\", "\\\\").replace("\"", "\\\"") + "\""
    return "{\"maszyna\":\"rozsiewacz\",\"nawoz\":${q(c.fertilizer)},\"nawoz_kg\":${r1(usedKg)}," +
        "\"dawka_kgha\":${r1(usedKg / workedHa)},\"dawka_zadana_kgha\":${r1(c.targetKgHa)}}"
}
