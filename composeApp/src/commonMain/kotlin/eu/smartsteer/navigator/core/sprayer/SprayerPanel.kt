package eu.smartsteer.navigator.core.sprayer

import eu.smartsteer.navigator.core.aog.AogFrame
import eu.smartsteer.navigator.core.aog.Frame

/**
 * Panel przełączników opryskiwacza (etap 22d, opis: docs/MASZYNA.md i hardware/panel/README.md).
 *
 * Panel łączy się przez Bluetooth LE z płytką Maszyna, płytka przekazuje jego stan do Navigatora (PGN 162) i polecenia
 * wyświetlania od Navigatora do panelu (PGN 163). Navigator jest jedynym „szefem” stanu: panel zgłasza tylko położenie
 * dźwigni i przycisków, Navigator zamienia zmiany na działania (sekcja AUTO / wyłączona, START/STOP, dawka ±).
 */
object PanelPgn {
    const val REPORT = 0xA2   // 162: panel -> płytka Maszyna -> Navigator, co 100 ms
    const val DISPLAY = 0xA3  // 163: Navigator -> płytka Maszyna -> panel, co 0,5 s albo przy zmianie

    /** Brak PGN 162 z bitem „połączony” przez tyle ms → „panel niedostępny”. */
    const val TIMEOUT_MS = 1500
}

/**
 * PGN 162 — stan panelu (8 bajtów).
 *
 * [0..1] dźwignie w górę teraz (bit0 = sekcja 1 … bit12 = sekcja 13), bit13 panel hydrauliki, bit15 panel połączony z płytką
 * [2..3] dźwignie w dół teraz (bit0 = sekcja 1 …)
 * [4] bit0 START/STOP wciśnięty, bit1 przełącznik AUTO w położeniu „auto”, bit2 przełącznik ŚWIATŁO wł., bit3 roller wciśnięty
 * [5] kroki rollera od startu (int8, przekręca się; + = więcej)
 * [6] bateria % (0xFF = nieznana)
 * [7] licznik raportów panelu
 */
data class PanelReport(
    val connected: Boolean,
    val leverUp: Int = 0,
    val leverDown: Int = 0,
    val start: Boolean = false,
    val autoSwitch: Boolean = false,
    val lightsSwitch: Boolean = false,
    val rollerPress: Boolean = false,
    val rollerSteps: Int = 0,
    val batteryPct: Int? = null,
    val counter: Int = 0,
    val hydraulic: Boolean = false,
) {
    fun data(): ByteArray {
        val d = ByteArray(8)
        val up = (leverUp and 0x1FFF) or (if (hydraulic) 1 shl 13 else 0) or (if (connected) 1 shl 15 else 0)
        d[0] = (up and 0xFF).toByte(); d[1] = (up shr 8).toByte()
        val dn = leverDown and 0x1FFF
        d[2] = (dn and 0xFF).toByte(); d[3] = (dn shr 8).toByte()
        var b = 0
        if (start) b = b or 1
        if (autoSwitch) b = b or 2
        if (lightsSwitch) b = b or 4
        if (rollerPress) b = b or 8
        d[4] = b.toByte()
        d[5] = rollerSteps.toByte()
        d[6] = (batteryPct?.coerceIn(0, 100) ?: 0xFF).toByte()
        d[7] = counter.toByte()
        return d
    }

    fun toFrame(): ByteArray = AogFrame.build(PanelPgn.REPORT, data(), 0x7E)

    companion object {
        fun from(f: Frame): PanelReport? {
            if (f.pgn != PanelPgn.REPORT || f.data.size < 8) return null
            val d = f.data
            val up = d[0].u8() or (d[1].u8() shl 8)
            val b = d[4].u8()
            return PanelReport(
                connected = up and (1 shl 15) != 0,
                leverUp = up and 0x1FFF,
                leverDown = (d[2].u8() or (d[3].u8() shl 8)) and 0x1FFF,
                start = b and 1 != 0,
                autoSwitch = b and 2 != 0,
                lightsSwitch = b and 4 != 0,
                rollerPress = b and 8 != 0,
                rollerSteps = d[5].toInt(),
                batteryPct = d[6].u8().let { if (it == 0xFF) null else it },
                counter = d[7].u8(),
                hydraulic = up and (1 shl 13) != 0,
            )
        }
    }
}

/** Kolor diody sekcji na panelu — jak na ekranie Navigatora. */
enum class PanelLed { OFF, GREEN, YELLOW, RED }

/**
 * PGN 163 — co panel ma pokazać (12 bajtów).
 *
 * [0..3] kolory diod sekcji, 2 bity na sekcję (bity 2i..2i+1 = sekcja i+1): 0 zgaszona, 1 zielona (pryska),
 *        2 żółta (wyłączona przez automat), 3 czerwona (wyłączona / błąd zaworu)
 * [4] bit0 oprysk START, bit1 dawka AUTO, bit2 oświetlenie wł., bit3 alarm
 * [5] jasność diod %
 * [6..7] dawka zadana l/ha, [8..9] dawka rzeczywista l/ha
 * [10] ciśnienie ×0,1 bar (0xFF = brak), [11] zbiornik % (0xFF = brak)
 */
data class PanelDisplay(
    val leds: List<PanelLed>,
    val running: Boolean = false,
    val autoRate: Boolean = true,
    val lights: Boolean = false,
    val alarm: Boolean = false,
    val brightnessPct: Int = 100,
    val targetLha: Int = 0,
    val actualLha: Int = 0,
    val pressureBar: Double? = null,
    val tankPct: Int? = null,
) {
    fun data(): ByteArray {
        val d = ByteArray(12)
        var bits = 0L
        leds.take(SprayerPgn.MAX_SECTIONS).forEachIndexed { i, c -> bits = bits or (c.ordinal.toLong() shl (2 * i)) }
        for (k in 0 until 4) d[k] = (bits shr (8 * k) and 0xFF).toByte()
        var f = 0
        if (running) f = f or 1
        if (autoRate) f = f or 2
        if (lights) f = f or 4
        if (alarm) f = f or 8
        d[4] = f.toByte()
        d[5] = brightnessPct.coerceIn(0, 100).toByte()
        val t = targetLha.coerceIn(0, 0xFFFF)
        d[6] = (t and 0xFF).toByte(); d[7] = (t shr 8).toByte()
        val a = actualLha.coerceIn(0, 0xFFFF)
        d[8] = (a and 0xFF).toByte(); d[9] = (a shr 8).toByte()
        d[10] = (pressureBar?.let { (it * 10 + 0.5).toInt().coerceIn(0, 0xFE) } ?: 0xFF).toByte()
        d[11] = (tankPct?.coerceIn(0, 100) ?: 0xFF).toByte()
        return d
    }

    fun toFrame(): ByteArray = AogFrame.build(PanelPgn.DISPLAY, data())

    companion object {
        fun from(f: Frame): PanelDisplay? {
            if (f.pgn != PanelPgn.DISPLAY || f.data.size < 12) return null
            val d = f.data
            var bits = 0L
            for (k in 0 until 4) bits = bits or (d[k].u8().toLong() shl (8 * k))
            val fl = d[4].u8()
            return PanelDisplay(
                leds = List(SprayerPgn.MAX_SECTIONS) { PanelLed.entries[(bits shr (2 * it) and 3).toInt()] },
                running = fl and 1 != 0, autoRate = fl and 2 != 0, lights = fl and 4 != 0, alarm = fl and 8 != 0,
                brightnessPct = d[5].u8(),
                targetLha = d[6].u8() or (d[7].u8() shl 8),
                actualLha = d[8].u8() or (d[9].u8() shl 8),
                pressureBar = d[10].u8().let { if (it == 0xFF) null else it / 10.0 },
                tankPct = d[11].u8().let { if (it == 0xFF) null else it },
            )
        }
    }
}

/** Działanie wynikające ze zmiany na panelu. */
sealed class PanelAction {
    /** Dźwignia sekcji w górę: sekcja dozwolona (AUTO albo WŁ. wg trybu sekcji). */
    data class SectionOn(val index: Int) : PanelAction()
    /** Dźwignia w dół: sekcja wyłączona na stałe — zawsze wygrywa. */
    data class SectionOff(val index: Int) : PanelAction()
    data object ToggleRun : PanelAction()
    data class SetAutoRate(val on: Boolean) : PanelAction()
    data class SetLights(val on: Boolean) : PanelAction()
    /** Roller: zmiana dawki o tyle procent. */
    data class Rate(val percent: Int) : PanelAction()
    /** Wciśnięcie rollera: powrót do dawki zadanej (0 %). */
    data object RateReset : PanelAction()
}

/**
 * Zamienia kolejne raporty panelu na działania (zbocza): dźwignie chwilowe i przycisk — wciśnięcie,
 * przełączniki AUTO / ŚWIATŁO — zmiana położenia, roller — różnica kroków (1 krok = [percentPerStep] %).
 * Pierwszy raport po połączeniu tylko zapamiętuje położenie (nic nie przełącza).
 */
class PanelInput(private val percentPerStep: Int = 1) {
    private var last: PanelReport? = null

    fun reset() { last = null }

    fun process(r: PanelReport): List<PanelAction> {
        val p = last
        last = if (r.connected) r else null
        if (!r.connected || p == null) return emptyList()
        val out = mutableListOf<PanelAction>()
        for (i in 0 until SprayerPgn.MAX_SECTIONS) {
            val bit = 1 shl i
            if (r.leverDown and bit != 0 && p.leverDown and bit == 0) out += PanelAction.SectionOff(i)
            else if (r.leverUp and bit != 0 && p.leverUp and bit == 0 && r.leverDown and bit == 0) out += PanelAction.SectionOn(i)
        }
        if (r.start && !p.start) out += PanelAction.ToggleRun
        if (r.autoSwitch != p.autoSwitch) out += PanelAction.SetAutoRate(r.autoSwitch)
        if (r.lightsSwitch != p.lightsSwitch) out += PanelAction.SetLights(r.lightsSwitch)
        val steps = ((r.rollerSteps - p.rollerSteps) and 0xFF).let { if (it >= 128) it - 256 else it }
        if (steps != 0) out += PanelAction.Rate(steps * percentPerStep)
        if (r.rollerPress && !p.rollerPress) out += PanelAction.RateReset
        return out
    }
}

private fun Byte.u8(): Int = toInt() and 0xFF
