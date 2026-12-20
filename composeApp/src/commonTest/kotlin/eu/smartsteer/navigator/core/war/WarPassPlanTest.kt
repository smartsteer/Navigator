package eu.smartsteer.navigator.core.war

import eu.smartsteer.navigator.core.geo.LocalPlane
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.PI
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class WarPassPlanTest {
    // tak jak wysyła telefon (planer przejazdów WAR): pole w kształcie L podzielone na dwie części
    private val json = """
        {"typ": "plan_przejazdow", "v": 1, "id": "pp-p1", "pole": {"war_id": "p1", "nazwa": "Elka"}, "t": "2026-12-20T10:00:00Z",
         "szer": 6, "uwrocie_m": 12, "sciezki_co": 4,
         "linie": [{"nazwa": "część 1 · 0°", "az": 0, "a": {"lat": 52.0001, "lon": 19.0002}, "b": {"lat": 52.0050, "lon": 19.0002}, "ha": 4.2, "przejazdy": 5},
                   {"nazwa": "część 2 · 90°", "az": 90, "a": {"lat": 52.0001, "lon": 19.0010}, "b": {"lat": 52.0001, "lon": 19.0080}},
                   {"nazwa": "zła", "a": {"lat": 52.0}}]}
    """.trimIndent()

    @Test
    fun parseAndTracks() {
        val (typ, m) = WarProtocol.parse(json)!!
        assertEquals("plan_przejazdow", typ)
        val pp = assertNotNull(WarPassPlan.parse(m))
        assertEquals("p1", pp.warId)
        assertEquals(2, pp.lines.size, "linia bez punktu B pominięta")
        assertEquals(12.0, pp.headlandM)
        val tr = pp.tracks(LocalPlane(52.002, 19.004))
        assertEquals(listOf("WAR plan część 1 · 0°", "WAR plan część 2 · 90°"), tr.map { it.name })
        val ab0 = tr[0].ab!!
        val az0 = (atan2(ab0.b.x - ab0.a.x, ab0.b.y - ab0.a.y) * 180 / PI + 360) % 360
        assertTrue(abs(az0) < 0.5 || abs(az0 - 360) < 0.5, "pierwsza linia na północ: $az0")
        val ab1 = tr[1].ab!!
        assertTrue(abs(ab1.b.y - ab1.a.y) < 0.01 && ab1.b.x - ab1.a.x > 400, "druga na wschód")
        assertEquals("plan_przejazdow_p1.json", WarPassPlan.fileName("p1"))
    }

    @Test
    fun emptyOrBroken() {
        assertNull(WarPassPlan.parse(mapOf("pole" to mapOf("war_id" to "p1"), "linie" to emptyList<Any>())))
        assertNull(WarPassPlan.parse(mapOf("linie" to emptyList<Any>())))
    }
}
