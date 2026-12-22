package eu.smartsteer.navigator.core.spreader

import eu.smartsteer.navigator.core.aog.AogFrame
import eu.smartsteer.navigator.core.aog.Frame
import kotlin.math.abs
import kotlin.math.roundToInt

/**
 * Rozsiewacz nawozu (etap 20): zasuwy lewa / prawa jako dwie sekcje, dawka kg/ha, próba kręcona, zbiornik w kg.
 *
 * Wydatek zasuwy zależy od otwarcia (%) i nawozu — mierzy się go próbą kręconą: zasuwa otwarta na zadany %, talerze
 * zdjęte / wyłączone, nawóz z jednej zasuwy do worka przez zadany czas, ważenie. Z kilku prób powstaje krzywa
 * kg/min ↔ otwarcie, z niej otwarcie potrzebne do dawki przy bieżącej prędkości.
 */

/** Wynik próby kręconej dla jednej zasuwy: otwarcie %, czas s, zważone kg. */
data class CalPoint(val openingPct: Double, val seconds: Double, val kg: Double) {
    val kgPerMin: Double get() = if (seconds <= 0) 0.0 else kg * 60.0 / seconds
}

/** Krzywa wydatku zasuwy (kg/min od otwarcia %), odcinkami liniowa, rosnąca. */
class FlowCurve(points: List<CalPoint>) {
    /** Pary (otwarcie, kg/min), posortowane, z punktem zerowym; nierosnące punkty pomijane (błąd ważenia). */
    val pts: List<Pair<Double, Double>>

    init {
        val raw = points.filter { it.openingPct in 0.0..100.0 && it.kgPerMin > 0 }
            .sortedBy { it.openingPct }.map { it.openingPct to it.kgPerMin }
        val out = mutableListOf<Pair<Double, Double>>()
        // punkt „zasuwa zaczyna sypać”: z dwóch pierwszych prób (prosta do zera), inaczej proporcjonalnie od 0 %
        val start = if (raw.size >= 2) {
            val (x0, y0) = raw[0]; val (x1, y1) = raw[1]
            if (y1 > y0) (x0 - y0 * (x1 - x0) / (y1 - y0)).coerceIn(0.0, x0) else 0.0
        } else 0.0
        out += start to 0.0
        for (p in raw) if (p.first > out.last().first && p.second > out.last().second) out += p
        pts = out
    }

    val isCalibrated get() = pts.size >= 2
    val maxKgPerMin get() = pts.last().second

    fun kgPerMin(openingPct: Double): Double {
        if (!isCalibrated || openingPct <= pts[0].first) return 0.0
        for (i in 1 until pts.size) {
            val (x0, y0) = pts[i - 1]; val (x1, y1) = pts[i]
            if (openingPct <= x1) return y0 + (y1 - y0) * (openingPct - x0) / (x1 - x0)
        }
        // powyżej ostatniej próby — przedłużenie ostatniego odcinka
        val (x0, y0) = pts[pts.size - 2]; val (x1, y1) = pts.last()
        return y1 + (y1 - y0) * (openingPct.coerceAtMost(100.0) - x1) / (x1 - x0)
    }

    /** Otwarcie % dające [kgMin]; null = poza zakresem 0–100 %. */
    fun openingFor(kgMin: Double): Double? {
        if (!isCalibrated || kgMin <= 0) return if (kgMin <= 0) 0.0 else null
        for (i in 1 until pts.size) {
            val (x0, y0) = pts[i - 1]; val (x1, y1) = pts[i]
            if (kgMin <= y1) return x0 + (x1 - x0) * (kgMin - y0) / (y1 - y0)
        }
        val (x0, y0) = pts[pts.size - 2]; val (x1, y1) = pts.last()
        val x = x1 + (x1 - x0) * (kgMin - y1) / (y1 - y0)
        return if (x <= 100.0) x else null
    }
}

data class SpreaderConfig(
    /** Szerokość robocza (rozrzutu) m — obie zasuwy razem. */
    val widthM: Double = 24.0,
    val targetKgHa: Double = 200.0,
    /** Krok przycisków ± dawki, kg/ha. */
    val rateStepKgHa: Double = 10.0,
    val tankKg: Double = 1500.0,
    /** Alarm rezerwy, kg. */
    val reserveKg: Double = 100.0,
    /** Próby kręcone (jedna zasuwa); te same dla lewej i prawej. */
    val calibration: List<CalPoint> = emptyList(),
    /** Wyprzedzenie otwarcia / zamknięcia zasuw (nawóz leci z talerzy ok. 1 s), ms. */
    val leadOnMs: Int = 1000,
    val leadOffMs: Int = 600,
    /** Poniżej tej prędkości zasuwy zamknięte, km/h. */
    val minSpeedKmh: Double = 1.0,
    val fertilizer: String = "Saletra amonowa",
) {
    val curve: FlowCurve get() = FlowCurve(calibration)

    /** Wydatek jednej zasuwy potrzebny do dawki, kg/min (kg/ha × km/h × m / 600). */
    fun gateKgPerMin(speedKmh: Double, rateKgHa: Double = targetKgHa) = rateKgHa * speedKmh * (widthM / 2) / 600.0

    /** Zakres prędkości km/h, w którym zasuwa da dawkę (otwarcie 5–100 %). */
    fun speedRangeKmh(rateKgHa: Double = targetKgHa): ClosedFloatingPointRange<Double>? {
        val c = curve
        if (!c.isCalibrated || rateKgHa <= 0) return null
        fun v(kgMin: Double) = kgMin * 600.0 / (rateKgHa * widthM / 2)
        return v(c.kgPerMin(5.0))..v(c.kgPerMin(100.0))
    }

    /** Dopisuje / zastępuje próbę na tym samym otwarciu (±0,5 %). */
    fun withCalPoint(p: CalPoint) = copy(calibration = (calibration.filter { abs(it.openingPct - p.openingPct) > 0.5 } + p).sortedBy { it.openingPct })
}

/** Zasuwy z sekcji Navigatora: lewa = sekcje z lewej połowy, prawa = z prawej (przy 2 sekcjach 1:1). */
fun gatesFromSections(sectionMask: Int, sectionCount: Int): Pair<Boolean, Boolean> {
    val n = sectionCount.coerceAtLeast(1)
    var l = false; var r = false
    for (i in 0 until n) if (sectionMask and (1 shl i) != 0) { if (i * 2 < n) l = true else r = true }
    if (n == 1) r = l
    return l to r
}

/** Zbiornik w kg: napełnianie wpisane z ręki, zużycie z wydatku zasuw. */
class SpreaderTank(var capacityKg: Double) {
    var kg = 0.0; private set
    fun fill(addedKg: Double) { kg = (kg + addedKg).coerceIn(0.0, capacityKg) }
    fun setLevel(v: Double) { kg = v.coerceIn(0.0, capacityKg) }
    fun consume(v: Double) { kg = (kg - v).coerceAtLeast(0.0) }
    fun hectaresLeft(rateKgHa: Double) = if (rateKgHa <= 0) 0.0 else kg / rateKgHa
}

/** Komputer rozsiewacza: co krok liczy otwarcie zasuw, zużycie i obszar. */
class SpreaderComputer(var config: SpreaderConfig) {
    val tank = SpreaderTank(config.tankKg)
    var rateKgHa = config.targetKgHa
    /** Bieżące otwarcia zadane %, lewa / prawa (0 = zamknięta). */
    var leftPct = 0.0; private set
    var rightPct = 0.0; private set
    /** Dawka niemożliwa: za szybko (zasuwa 100 %) albo za wolno / brak kalibracji. */
    var outOfRange = false; private set
    var usedKg = 0.0; private set
    var areaHa = 0.0; private set
    private var counter = 0
    private var curve = config.curve

    fun reconfigure(c: SpreaderConfig) {
        if (c.targetKgHa != config.targetKgHa) rateKgHa = c.targetKgHa
        config = c; curve = c.curve; tank.capacityKg = c.tankKg
    }

    fun changeRate(steps: Int) { rateKgHa = (rateKgHa + steps * config.rateStepKgHa).coerceAtLeast(0.0) }

    /**
     * Krok co [dtMs]. [left]/[right] — zasuwy włączone przez sterowanie sekcjami (już z wyprzedzeniem), [master] — START.
     * Zwraca polecenie dla płytki Maszyna.
     */
    fun step(dtMs: Int, speedKmh: Double, left: Boolean, right: Boolean, master: Boolean): SpreaderCommand {
        val moving = speedKmh >= config.minSpeedKmh
        val need = config.gateKgPerMin(speedKmh, rateKgHa)
        val opening = curve.openingFor(need)
        outOfRange = master && moving && (left || right) && (opening == null || !curve.isCalibrated)
        val pct = if (!curve.isCalibrated) 0.0 else (opening ?: 100.0).coerceIn(0.0, 100.0)
        leftPct = if (master && moving && left) pct else 0.0
        rightPct = if (master && moving && right) pct else 0.0
        val kg = (curve.kgPerMin(leftPct) + curve.kgPerMin(rightPct)) * dtMs / 60_000.0
        usedKg += kg; tank.consume(kg)
        val openW = (if (leftPct > 0) 0.5 else 0.0) + (if (rightPct > 0) 0.5 else 0.0)
        areaHa += speedKmh / 3.6 * dtMs / 1000.0 * config.widthM * openW / 10_000.0
        counter = (counter + 1) and 0xFF
        return SpreaderCommand(counter, leftPct, rightPct)
    }

    /**
     * Polecenie poza pracą (próba kręcona na postoju): zasuwy na zadany %, bez liczenia obszaru;
     * zużycie ze zbiornika liczone z krzywej, gdy już jest (nawóz z próby też ubywa).
     */
    fun manualCommand(dtMs: Int, left: Double, right: Double): SpreaderCommand {
        leftPct = left.coerceIn(0.0, 100.0); rightPct = right.coerceIn(0.0, 100.0)
        outOfRange = false
        tank.consume((curve.kgPerMin(leftPct) + curve.kgPerMin(rightPct)) * dtMs / 60_000.0)
        counter = (counter + 1) and 0xFF
        return SpreaderCommand(counter, leftPct, rightPct)
    }

    /** Dawka rzeczywista kg/ha z otwarcia (przy dokładnej kalibracji = zadana, poza zakresem — mniejsza). */
    fun actualKgHa(speedKmh: Double): Double {
        if (speedKmh <= 0) return 0.0
        val pct = maxOf(leftPct, rightPct)
        return if (pct <= 0) 0.0 else curve.kgPerMin(pct) * 600.0 / (speedKmh * config.widthM / 2)
    }

    fun reserveAlarm() = tank.kg <= config.reserveKg
    fun resetTotals() { usedKg = 0.0; areaHa = 0.0 }
}

/**
 * PGN 164 (0xA4) — polecenie zasuw, Navigator → płytka (przez Ster: CAN 0x303), co 100 ms. Opis: docs/MASZYNA.md.
 * [0] licznik, [1] flagi: bit0 lewa otwarta, bit1 prawa otwarta, [2] otwarcie lewej ×0,5 % (0–200), [3] prawej, [4..5] rezerwa.
 * Brak ramki przez 0,5 s → płytka zamyka obie zasuwy (jak sekcje opryskiwacza).
 */
data class SpreaderCommand(val counter: Int, val leftPct: Double, val rightPct: Double) {
    fun data(): ByteArray {
        val d = ByteArray(6)
        d[0] = (counter and 0xFF).toByte()
        d[1] = ((if (leftPct > 0) 1 else 0) or (if (rightPct > 0) 2 else 0)).toByte()
        d[2] = (leftPct * 2).roundToInt().coerceIn(0, 200).toByte()
        d[3] = (rightPct * 2).roundToInt().coerceIn(0, 200).toByte()
        return d
    }

    fun toFrame(): ByteArray = AogFrame.build(SpreaderPgn.COMMAND, data())

    companion object {
        fun from(f: Frame): SpreaderCommand? {
            if (f.pgn != SpreaderPgn.COMMAND || f.data.size < 4) return null
            val d = f.data
            val fl = d[1].toInt() and 0xFF
            return SpreaderCommand(
                d[0].toInt() and 0xFF,
                if (fl and 1 != 0) (d[2].toInt() and 0xFF) / 2.0 else 0.0,
                if (fl and 2 != 0) (d[3].toInt() and 0xFF) / 2.0 else 0.0,
            )
        }
    }
}

/**
 * PGN 165 (0xA5) — stan zasuw, płytka → Navigator (CAN 0x382), co 100 ms.
 * [0] licznik ostatniego polecenia, [1] flagi: bit0 łączność, bit1 błąd lewej, bit2 błąd prawej, bit3 zabezpieczenie,
 * [2] położenie lewej ×0,5 % (0xFF = brak czujnika), [3] prawej.
 */
data class SpreaderStatus(
    val counter: Int, val linkOk: Boolean, val leftError: Boolean, val rightError: Boolean, val failsafe: Boolean,
    val leftPosPct: Double?, val rightPosPct: Double?,
) {
    fun data(): ByteArray {
        val d = ByteArray(4)
        d[0] = (counter and 0xFF).toByte()
        d[1] = ((if (linkOk) 1 else 0) or (if (leftError) 2 else 0) or (if (rightError) 4 else 0) or (if (failsafe) 8 else 0)).toByte()
        d[2] = (leftPosPct?.let { (it * 2).roundToInt().coerceIn(0, 200) } ?: 0xFF).toByte()
        d[3] = (rightPosPct?.let { (it * 2).roundToInt().coerceIn(0, 200) } ?: 0xFF).toByte()
        return d
    }

    fun toFrame(source: Int = 0x7E): ByteArray = AogFrame.build(SpreaderPgn.STATUS, data(), source)

    companion object {
        fun from(f: Frame): SpreaderStatus? {
            if (f.pgn != SpreaderPgn.STATUS || f.data.size < 4) return null
            val d = f.data
            val fl = d[1].toInt() and 0xFF
            fun pos(b: Byte) = (b.toInt() and 0xFF).let { if (it == 0xFF) null else it / 2.0 }
            return SpreaderStatus(d[0].toInt() and 0xFF, fl and 1 != 0, fl and 2 != 0, fl and 4 != 0, fl and 8 != 0, pos(d[2]), pos(d[3]))
        }
    }
}

object SpreaderPgn {
    const val COMMAND = 0xA4   // 164
    const val STATUS = 0xA5    // 165
    const val CAN_CMD = 0x303
    const val CAN_STATUS = 0x382
}

/** Zapis ustawień rozsiewacza (klucz=wartość, jak SprayerConfigText). */
object SpreaderConfigText {
    fun write(c: SpreaderConfig): String = buildString {
        appendLine("width=${c.widthM}"); appendLine("rate=${c.targetKgHa}"); appendLine("step=${c.rateStepKgHa}")
        appendLine("tank=${c.tankKg}"); appendLine("reserve=${c.reserveKg}"); appendLine("leadOn=${c.leadOnMs}")
        appendLine("leadOff=${c.leadOffMs}"); appendLine("minSpeed=${c.minSpeedKmh}"); appendLine("fertilizer=${c.fertilizer}")
        appendLine("cal=" + c.calibration.joinToString(";") { "${it.openingPct}:${it.seconds}:${it.kg}" })
    }

    fun read(text: String?): SpreaderConfig {
        val d = SpreaderConfig()
        if (text.isNullOrBlank()) return d
        val m = text.lines().mapNotNull { l -> l.indexOf('=').takeIf { it > 0 }?.let { l.substring(0, it).trim() to l.substring(it + 1).trim() } }.toMap()
        fun dbl(k: String, def: Double) = m[k]?.toDoubleOrNull() ?: def
        fun int(k: String, def: Int) = m[k]?.toIntOrNull() ?: def
        val cal = m["cal"].orEmpty().split(';').mapNotNull { p ->
            val x = p.split(':').mapNotNull { it.toDoubleOrNull() }
            if (x.size == 3) CalPoint(x[0], x[1], x[2]) else null
        }
        return SpreaderConfig(
            widthM = dbl("width", d.widthM).coerceIn(1.0, 60.0), targetKgHa = dbl("rate", d.targetKgHa),
            rateStepKgHa = dbl("step", d.rateStepKgHa), tankKg = dbl("tank", d.tankKg), reserveKg = dbl("reserve", d.reserveKg),
            calibration = cal, leadOnMs = int("leadOn", d.leadOnMs), leadOffMs = int("leadOff", d.leadOffMs),
            minSpeedKmh = dbl("minSpeed", d.minSpeedKmh), fertilizer = m["fertilizer"] ?: d.fertilizer,
        )
    }
}
