package eu.smartsteer.navigator.core.sprayer

import eu.smartsteer.navigator.core.aog.AogFrame
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

/** Panel przełączników (etap 22d). Wektory ramek wspólne z firmware/panel/test/test_panel.cpp. */
class SprayerPanelTest {
    private fun bytes(vararg v: Int) = ByteArray(v.size) { v[it].toByte() }

    private val reportVector = bytes(0x80, 0x81, 0x7E, 0xA2, 0x08, 0x05, 0x80, 0x00, 0x10, 0x03, 0xFD, 0x52, 0x09, 0x18)
    private val displayVector = bytes(
        0x80, 0x81, 0x7F, 0xA3, 0x0C, 0x39, 0x00, 0x00, 0x00, 0x03, 0x50, 0x96, 0x00, 0x93, 0x00, 0x20, 0x40, 0x43,
    )

    @Test
    fun reportFrameMatchesPanelFirmware() {
        val r = PanelReport(
            connected = true, leverUp = 0b101, leverDown = 1 shl 12, start = true, autoSwitch = true,
            rollerSteps = -3, batteryPct = 82, counter = 9,
        )
        assertContentEquals(reportVector, r.toFrame())
        assertEquals(r, PanelReport.from(assertNotNull(AogFrame.parse(reportVector))))
    }

    @Test
    fun displayFrameMatchesPanelFirmware() {
        val d = PanelDisplay(
            leds = listOf(PanelLed.GREEN, PanelLed.YELLOW, PanelLed.RED) + List(10) { PanelLed.OFF },
            running = true, autoRate = true, brightnessPct = 80, targetLha = 150, actualLha = 147,
            pressureBar = 3.2, tankPct = 64,
        )
        assertContentEquals(displayVector, d.toFrame())
        assertEquals(d, PanelDisplay.from(assertNotNull(AogFrame.parse(displayVector))))
    }

    @Test
    fun edgesBecomeActions() {
        val inp = PanelInput(percentPerStep = 2)
        val base = PanelReport(connected = true, autoSwitch = true, rollerSteps = 120)
        assertTrue(inp.process(base).isEmpty())  // pierwszy raport: tylko zapamiętanie
        // dźwignia 2 w górę, dźwignia 5 w dół, START, roller +10 kroków przez przekręcenie int8 (120 → −126)
        val a = inp.process(base.copy(leverUp = 1 shl 1, leverDown = 1 shl 4, start = true, rollerSteps = -126))
        assertEquals(
            listOf(PanelAction.SectionOn(1), PanelAction.SectionOff(4), PanelAction.ToggleRun, PanelAction.Rate(20)), a,
        )
        // przytrzymanie nic nie powtarza; puszczenie też nie
        assertTrue(inp.process(base.copy(leverUp = 1 shl 1, leverDown = 1 shl 4, start = true, rollerSteps = -126)).isEmpty())
        assertTrue(inp.process(base.copy(rollerSteps = -126)).isEmpty())
        // przełączniki zatrzaskowe: położenie, nie przełączanie; roller wciśnięty = powrót do dawki zadanej
        assertEquals(
            listOf(PanelAction.SetAutoRate(false), PanelAction.SetLights(true), PanelAction.RateReset),
            inp.process(base.copy(autoSwitch = false, lightsSwitch = true, rollerPress = true, rollerSteps = -126)),
        )
        // rozłączenie i ponowne połączenie: znów najpierw zapamiętanie (bez fałszywych zboczy)
        assertTrue(inp.process(PanelReport(connected = false)).isEmpty())
        assertTrue(inp.process(base.copy(leverUp = 1, start = true)).isEmpty())
    }
}
