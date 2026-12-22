package eu.smartsteer.navigator.core.spreader

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class SpinTestTest {
    @Test
    fun runOpensLeftGateForSetTimeThenWeighs() {
        val t = SpinTest()
        assertEquals(20.0, t.openingPct)
        t.setSeconds(30.0)
        assertEquals(0.0, t.step(100))           // przed START zasuwa zamknięta
        t.start()
        var openMs = 0
        repeat(400) { if (t.step(100) > 0) openMs += 100 }
        assertEquals(SpinTest.Phase.WEIGH, t.phase)
        assertEquals(29_900, openMs)             // ostatni krok już zamyka
        assertEquals(30.0, t.elapsedS, 1e-9)
        assertNull(t.weighed(0.0))
        val p = assertNotNull(t.weighed(6.0))
        assertEquals(12.0, p.kgPerMin, 1e-9)
        assertEquals(SpinTest.Phase.SETUP, t.phase)
        assertEquals(40.0, t.openingPct)         // podpowiedź następnego otwarcia
    }

    @Test
    fun stopEarlyUsesRealTime() {
        val t = SpinTest()
        t.start()
        repeat(150) { t.step(100) }              // 15 s
        t.stop()
        assertEquals(SpinTest.Phase.WEIGH, t.phase)
        val p = assertNotNull(t.weighed(3.0))
        assertEquals(15.0, p.seconds, 1e-9)
        assertEquals(12.0, p.kgPerMin, 1e-9)
    }

    @Test
    fun stopImmediatelyGoesBackToSetup() {
        val t = SpinTest()
        t.start(); t.step(100); t.stop()
        assertEquals(SpinTest.Phase.SETUP, t.phase)
    }

    @Test
    fun mergeReplacesSameOpeningAndSkipsDoneSuggestions() {
        val old = listOf(CalPoint(20.0, 30.0, 5.0), CalPoint(40.0, 30.0, 15.0))
        val t = SpinTest(old)
        assertEquals(60.0, t.openingPct)
        t.setOpening(20.0); t.setSeconds(30.0)
        t.start(); repeat(301) { t.step(100) }
        t.weighed(6.0)
        val m = t.merged()
        assertEquals(2, m.size)
        assertEquals(6.0, m.first { it.openingPct == 20.0 }.kg)
        assertTrue(FlowCurve(m).isCalibrated)
        assertEquals(60.0, t.openingPct)
    }

    @Test
    fun manualCommandOpensGatesAtStandstill() {
        val c = SpreaderComputer(SpreaderConfig(calibration = listOf(CalPoint(20.0, 60.0, 12.0), CalPoint(40.0, 60.0, 30.0)), tankKg = 100.0))
        c.tank.setLevel(100.0)
        val cmd = c.manualCommand(60_000, 40.0, 0.0)
        assertEquals(40.0, cmd.leftPct); assertEquals(0.0, cmd.rightPct)
        assertEquals(70.0, c.tank.kg, 1e-9)
        assertEquals(0.0, c.areaHa)
    }

    @Test
    fun alarms() {
        val st = SpreaderStatus(0, true, true, false, false, null, null)
        val a = spreaderAlarms(running = true, calibrated = false, outOfRange = true, reserve = true, linkOk = true, status = st)
        assertEquals(listOf(SpreaderAlarm.GATE_ERROR, SpreaderAlarm.NOT_CALIBRATED, SpreaderAlarm.RESERVE), a)
        assertEquals(listOf(SpreaderAlarm.LINK, SpreaderAlarm.OUT_OF_RANGE),
            spreaderAlarms(true, true, true, false, false, null))
    }

    @Test
    fun reportJson() {
        assertNull(spreadReportJson(SpreaderConfig(), 0.5, 1.0))
        assertEquals("{\"maszyna\":\"rozsiewacz\",\"nawoz\":\"Saletra amonowa\",\"nawoz_kg\":402.0,\"dawka_kgha\":201.0,\"dawka_zadana_kgha\":200.0}",
            spreadReportJson(SpreaderConfig(), 402.0, 2.0))
    }
}
