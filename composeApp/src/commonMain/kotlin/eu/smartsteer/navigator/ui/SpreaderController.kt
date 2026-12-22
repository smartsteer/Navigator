package eu.smartsteer.navigator.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import eu.smartsteer.navigator.core.aog.Frame
import eu.smartsteer.navigator.core.settings.TextFiles
import eu.smartsteer.navigator.core.settings.VehicleProfile
import eu.smartsteer.navigator.core.spreader.GateMode
import eu.smartsteer.navigator.core.spreader.SpinTest
import eu.smartsteer.navigator.core.spreader.SpreaderAlarm
import eu.smartsteer.navigator.core.spreader.SpreaderComputer
import eu.smartsteer.navigator.core.spreader.SpreaderConfig
import eu.smartsteer.navigator.core.spreader.SpreaderConfigText
import eu.smartsteer.navigator.core.spreader.SpreaderPgn
import eu.smartsteer.navigator.core.spreader.SpreaderStatus
import eu.smartsteer.navigator.core.spreader.gatesFromSections
import eu.smartsteer.navigator.core.spreader.spreaderAlarms
import kotlin.time.TimeSource

/**
 * Rozsiewacz w aplikacji (etap 20b): ustawienia (rozsiewacz.cfg), zbiornik w kg, próba kręcona, krok co 100 ms
 * z prędkością i sekcjami Navigatora → PGN 164 do płytki Maszyna. Połączenie (symulator / USB / sieć) wspólne
 * z opryskiwaczem — ta sama płytka; ramki PGN 165 przychodzą przez [SprayerController.onFrame].
 */
class SpreaderController(private val files: TextFiles, private val sprayer: SprayerController) {
    private val file = "rozsiewacz.cfg"
    private val tankFile = "rozsiewacz_zbiornik.cfg"
    private val kindFile = "maszyna_robocza.cfg"
    private val clock = TimeSource.Monotonic.markNow()
    private fun nowMs() = clock.elapsedNow().inWholeMilliseconds

    var config by mutableStateOf(runCatching { SpreaderConfigText.read(files.read(file)) }.getOrDefault(SpreaderConfig()))
        private set
    val computer = SpreaderComputer(config)

    /** Maszyna robocza to rozsiewacz (ekran Oprysk pokazuje rozsiewacz, płytka dostaje PGN 164 zamiast 160). */
    var active by mutableStateOf(runCatching { files.read(kindFile)?.trim() == "rozsiewacz" }.getOrDefault(false)); private set

    var running by mutableStateOf(false); private set
    var left by mutableStateOf(GateMode.AUTO); private set
    var right by mutableStateOf(GateMode.AUTO); private set
    /** Zasuwy faktycznie otwarte w ostatnim kroku. */
    var leftOpen by mutableStateOf(false); private set
    var rightOpen by mutableStateOf(false); private set
    var speedKmh by mutableStateOf(0.0); private set
    var status by mutableStateOf<SpreaderStatus?>(null); private set
    var activeAlarms by mutableStateOf<List<SpreaderAlarm>>(emptyList()); private set
    var spinTest by mutableStateOf<SpinTest?>(null); private set
    var tick by mutableStateOf(0L); private set
    /** Nawóz i hektary na bieżącym polu (zerowane przy zmianie pola). */
    var fieldKg by mutableStateOf(0.0); private set
    private var fieldName: String? = null

    @Volatile private var rxStatus: SpreaderStatus? = null
    @Volatile private var rxAtMs = -1_000_000L
    /** Ramka do wysłania przez sieć (płytka Ster) — zabiera ją pętla sieci. */
    var pendingNetFrame: ByteArray? = null
    private var saveCountdown = 0
    private var reconnectCountdown = 0

    val linkOk get() = sprayer.simulated || nowMs() - rxAtMs < 1000

    init {
        runCatching { files.read(tankFile)?.trim()?.toDoubleOrNull() }.getOrNull()?.let { computer.tank.setLevel(it) }
        sprayer.spreaderListener = { f -> onFrame(f) }
    }

    fun onFrame(f: Frame) {
        if (f.pgn != SpreaderPgn.STATUS) return
        SpreaderStatus.from(f)?.let { rxStatus = it; rxAtMs = nowMs() }
    }

    fun selectActive(on: Boolean) {
        if (on == active) return
        active = on
        running = false
        sprayer.computer.running = false
        runCatching { files.write(kindFile, if (on) "rozsiewacz" else "opryskiwacz") }
        tick++
    }

    fun update(c: SpreaderConfig) {
        if (c == config) return
        config = c
        computer.reconfigure(c)
        runCatching { files.write(file, SpreaderConfigText.write(c)) }
        tick++
    }

    fun toggleRun() { running = !running; tick++ }
    fun toggleGate(isLeft: Boolean) {
        fun t(g: GateMode) = if (g == GateMode.AUTO) GateMode.OFF else GateMode.AUTO
        if (isLeft) left = t(left) else right = t(right)
        tick++
    }
    fun changeRate(steps: Int) { computer.changeRate(steps); tick++ }
    fun resetRate() { computer.rateKgHa = config.targetKgHa; tick++ }
    fun fill(kg: Double) { computer.tank.fill(kg); saveTank(); tick++ }
    fun setTank(kg: Double) { computer.tank.setLevel(kg); saveTank(); tick++ }
    fun resetTotals() { computer.resetTotals(); tick++ }
    private fun saveTank() { runCatching { files.write(tankFile, computer.tank.kg.toString()) } }

    // ---- próba kręcona
    fun startSpinTest() { running = false; spinTest = SpinTest(config.calibration); tick++ }
    fun spinTestChanged() { tick++ }
    /** Koniec kreatora: [save] = zapisz nowe próby do krzywej. */
    fun finishSpinTest(save: Boolean) {
        val t = spinTest ?: return
        spinTest = null
        if (save && t.points.isNotEmpty()) update(config.copy(calibration = t.merged()))
        tick++
    }
    fun removeCalPoint(openingPct: Double) = update(config.copy(calibration = config.calibration.filter { it.openingPct != openingPct }))

    /** Rozsiewacz → profil maszyny: 2 sekcje (zasuwy) po połowie szerokości, wyprzedzenia z ustawień. */
    fun applyTo(p: VehicleProfile): VehicleProfile {
        val w = config.widthM
        return p.copy(numSections = 2, sectionWidths = listOf(w / 2, w / 2), toolWidth = w,
            lookAheadOn = config.leadOnMs / 1000.0, lookAheadOff = config.leadOffMs / 1000.0, isSprayer = false)
    }

    fun profileMatches(p: VehicleProfile): Boolean {
        val a = applyTo(p)
        return p.numSections == 2 && kotlin.math.abs(p.toolWidth - a.toolWidth) < 0.01 &&
            kotlin.math.abs(p.lookAheadOn - a.lookAheadOn) < 0.01 && kotlin.math.abs(p.lookAheadOff - a.lookAheadOff) < 0.01
    }

    /**
     * Krok co [dtMs]: [autoOn] — sekcja Navigatora włączona (już z wyprzedzeniem), [sectionCount] — liczba sekcji profilu.
     * Zwraca nowo włączone alarmy (do dźwięku).
     */
    fun step(dtMs: Int, gpsSpeedKmh: Double, field: String?, sectionCount: Int, autoOn: (Int) -> Boolean): List<SpreaderAlarm> {
        speedKmh = gpsSpeedKmh
        if (field != fieldName) { fieldName = field; fieldKg = 0.0; computer.resetTotals() }
        if (sprayer.source == SprayerSource.USB && ++reconnectCountdown >= 30) { reconnectCountdown = 0; sprayer.connectUsb() }
        val before = computer.tank.kg
        val t = spinTest
        val cmd = if (t != null) {
            computer.manualCommand(dtMs, t.step(dtMs), 0.0)
        } else {
            var mask = 0
            for (i in 0 until sectionCount.coerceIn(1, 16)) if (autoOn(i)) mask = mask or (1 shl i)
            val (l, r) = gatesFromSections(mask, sectionCount)
            computer.step(dtMs, gpsSpeedKmh, l && left == GateMode.AUTO, r && right == GateMode.AUTO, running)
        }
        val used = before - computer.tank.kg
        if (used > 0 && t == null) fieldKg += used
        val frame = cmd.toFrame()
        val st = when (sprayer.source) {
            SprayerSource.SIM -> SpreaderStatus(cmd.counter, true, false, false, false, cmd.leftPct, cmd.rightPct)
            SprayerSource.USB -> { sprayer.sendRaw(frame); rxStatus.takeIf { linkOk } }
            SprayerSource.NET -> { pendingNetFrame = frame; rxStatus.takeIf { linkOk } }
        }
        status = st
        leftOpen = cmd.leftPct > 0; rightOpen = cmd.rightPct > 0
        if (++saveCountdown >= 50) { saveCountdown = 0; if (running || t != null) saveTank() }
        val act = spreaderAlarms(running && t == null, computer.config.curve.isCalibrated, computer.outOfRange, computer.reserveAlarm(), linkOk, st)
        val fresh = act.filter { it !in activeAlarms }
        if (act != activeAlarms) activeAlarms = act
        tick++
        return fresh
    }

    /** Fragment JSON o rozsiewie do raportu pola (null — rozsiewacz nie pracował na tym polu). */
    fun spreadJson(workedHa: Double): String? = if (!active) null else eu.smartsteer.navigator.core.spreader.spreadReportJson(config, fieldKg, workedHa)
}
