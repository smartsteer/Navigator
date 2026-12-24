package eu.smartsteer.navigator.core.spreader

import eu.smartsteer.navigator.core.aog.AogFrame
import kotlin.math.abs
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class SpreaderTest {
    // próby kręcone: 20 % → 30 s 6 kg (12 kg/min), 40 % → 30 s 15 kg (30 kg/min), 80 % → 30 s 36 kg (72 kg/min)
    private val cal = listOf(CalPoint(20.0, 30.0, 6.0), CalPoint(40.0, 30.0, 15.0), CalPoint(80.0, 30.0, 36.0))
    private val cfg = SpreaderConfig(widthM = 24.0, targetKgHa = 200.0, calibration = cal, tankKg = 1000.0)

    @Test
    fun curveInterpolatesAndInverts() {
        val c = FlowCurve(cal)
        assertTrue(c.isCalibrated)
        assertEquals(12.0, c.kgPerMin(20.0), 1e-9)
        assertEquals(21.0, c.kgPerMin(30.0), 1e-9)
        // zasuwa zaczyna sypać przy 20 − 12·20/18 ≈ 6,7 %
        assertEquals(0.0, c.kgPerMin(5.0), 1e-9)
        for (p in listOf(10.0, 25.0, 50.0, 79.0)) assertEquals(p, c.openingFor(c.kgPerMin(p))!!, 1e-6)
        assertNull(c.openingFor(1000.0))
    }

    @Test
    fun gateFlowFromRateSpeedWidth() {
        // 200 kg/ha × 12 km/h × 12 m / 600 = 48 kg/min na zasuwę
        assertEquals(48.0, cfg.gateKgPerMin(12.0), 1e-9)
    }

    @Test
    fun computerHoldsRateAndCountsTank() {
        val s = SpreaderComputer(cfg)
        s.tank.fill(1000.0)
        repeat(600) { s.step(100, 12.0, left = true, right = true, master = true) } // 60 s
        assertFalse(s.outOfRange)
        assertEquals(200.0, s.actualKgHa(12.0), 0.5)
        // 60 s × 2 × 48 kg/min = 96 kg, obszar 12 km/h × 60 s × 24 m = 0,48 ha
        assertEquals(96.0, s.usedKg, 0.5)
        assertEquals(0.48, s.areaHa, 1e-3)
        assertEquals(904.0, s.tank.kg, 0.5)
        assertTrue(abs(s.usedKg / s.areaHa - 200.0) < 1.0)
    }

    @Test
    fun oneGateClosedHalvesWidth() {
        val s = SpreaderComputer(cfg)
        repeat(100) { s.step(100, 10.0, left = true, right = false, master = true) }
        assertEquals(0.0, s.rightPct)
        assertTrue(s.leftPct > 0)
        assertEquals(s.usedKg / s.areaHa, 200.0, 1.0)
    }

    @Test
    fun tooFastOrStoppedOrNoCalibration() {
        val s = SpreaderComputer(cfg)
        s.step(100, 40.0, true, true, true)
        assertTrue(s.outOfRange); assertEquals(100.0, s.leftPct)
        s.step(100, 0.5, true, true, true)
        assertEquals(0.0, s.leftPct); assertFalse(s.outOfRange)
        s.step(100, 10.0, true, true, master = false)
        assertEquals(0.0, s.rightPct)
        val n = SpreaderComputer(SpreaderConfig())
        n.step(100, 10.0, true, true, true)
        assertTrue(n.outOfRange); assertEquals(0.0, n.leftPct)
    }

    @Test
    fun speedRange() {
        val r = assertNotNull(cfg.speedRangeKmh())
        // 100 % → 72 + 42·20/40 = 93 kg/min → 93·600/(200·12) = 23,25 km/h
        assertEquals(23.25, r.endInclusive, 1e-6)
        assertTrue(r.start in 0.0..2.0)
    }

    @Test
    fun gatesFromSectionMask() {
        assertEquals(true to false, gatesFromSections(0b01, 2))
        assertEquals(false to true, gatesFromSections(0b10, 2))
        assertEquals(true to true, gatesFromSections(0b1001, 4))
        assertEquals(false to false, gatesFromSections(0, 4))
        assertEquals(true to true, gatesFromSections(1, 1))
    }

    @Test
    fun framesRoundTrip() {
        val c = SpreaderCommand(7, 37.5, 0.0)
        val f = AogFrame.parse(c.toFrame())!!
        assertEquals(c, SpreaderCommand.from(f))
        val st = SpreaderStatus(7, true, false, true, false, 12.5, null)
        assertEquals(st, SpreaderStatus.from(AogFrame.parse(st.toFrame())!!))
    }

    @Test
    fun configTextRoundTrip() {
        val c = cfg.withCalPoint(CalPoint(40.2, 60.0, 31.0))
        val r = SpreaderConfigText.read(SpreaderConfigText.write(c))
        assertEquals(c, r)
        assertEquals(3, r.calibration.size) // 40,2 % zastąpiło 40 %
    }

    /** Ramka PGN 165 z firmware płytki Maszyna (firmware/maszyna/test, testGates): lewa 30 % z czujnika, prawa bez czujnika. */
    @Test
    fun firmwareStatusVector() {
        val bytes = byteArrayOf(0x80.toByte(), 0x81.toByte(), 0x7E, 0xA5.toByte(), 4, 9, 1, 60, 0xFF.toByte(), 0x6C)
        val st = assertNotNull(SpreaderStatus.from(assertNotNull(AogFrame.parse(bytes))))
        assertEquals(9, st.counter)
        assertTrue(st.linkOk)
        assertFalse(st.leftError || st.rightError || st.failsafe)
        assertEquals(30.0, st.leftPosPct)
        assertNull(st.rightPosPct)
        assertTrue(SpreaderStatus(9, true, false, false, false, 30.0, null).toFrame().contentEquals(bytes))
    }
}
