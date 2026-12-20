package eu.smartsteer.navigator.core.war

import eu.smartsteer.navigator.core.field.AbLine
import eu.smartsteer.navigator.core.field.Track
import eu.smartsteer.navigator.core.geo.LocalPlane

/**
 * Plan przejazdów z WAR (paczka `plan_przejazdow`, docs/WAR.md 3.12): linie AB w kierunku z najmniejszą liczbą nawrotów —
 * jedna na pole albo po jednej na każdą część nieregularnego pola. Linia to pierwszy przejazd części (za uwrociem),
 * więc kolejne przejazdy co szerokość narzędzia wypadają tam, gdzie w planie. Do pola trafiają jako linie
 * „WAR plan …”; nowy plan zastępuje stare linie z planu, własnych linii rolnika nie rusza.
 */
data class WarPassPlan(
    val id: String,
    val warId: String,
    val fieldName: String,
    val sentAt: String,
    val width: Double,
    val headlandM: Double,
    val lines: List<Line>,
) {
    data class Line(val name: String, val aLat: Double, val aLon: Double, val bLat: Double, val bLon: Double)

    fun tracks(plane: LocalPlane): List<Track> = lines.mapNotNull { l ->
        val a = plane.toLocal(l.aLat, l.aLon)
        val b = plane.toLocal(l.bLat, l.bLon)
        if (a.distanceTo(b) < 5.0) null else Track(PREFIX + l.name, AbLine(a, b), null)
    }

    companion object {
        const val PREFIX = "WAR plan "

        fun parse(m: Map<*, *>): WarPassPlan? {
            fun s(v: Any?) = (v as? String).orEmpty()
            fun d(v: Any?) = (v as? Number)?.toDouble()
            val pole = m["pole"] as? Map<*, *> ?: return null
            val warId = s(pole["war_id"]).ifEmpty { return null }
            val lines = (m["linie"] as? List<*>).orEmpty().take(20).mapNotNull { x ->
                val l = x as? Map<*, *> ?: return@mapNotNull null
                val a = l["a"] as? Map<*, *> ?: return@mapNotNull null
                val b = l["b"] as? Map<*, *> ?: return@mapNotNull null
                val ok = listOf(d(a["lat"]), d(a["lon"]), d(b["lat"]), d(b["lon"]))
                if (ok.any { it == null || it.isNaN() }) return@mapNotNull null
                Line(s(l["nazwa"]).take(40).ifEmpty { "linia" }, ok[0]!!, ok[1]!!, ok[2]!!, ok[3]!!)
            }
            if (lines.isEmpty()) return null
            return WarPassPlan(
                id = s(m["id"]), warId = warId, fieldName = s(pole["nazwa"]), sentAt = s(m["t"]),
                width = d(m["szer"]) ?: 0.0, headlandM = (d(m["uwrocie_m"]) ?: 0.0).coerceIn(0.0, 100.0), lines = lines,
            )
        }

        /** Nazwa pliku na tablecie dla planu pola WAR. */
        fun fileName(warId: String) = "plan_przejazdow_" + warId.filter { it.isLetterOrDigit() || it == '-' || it == '_' }.take(60) + ".json"
    }
}
