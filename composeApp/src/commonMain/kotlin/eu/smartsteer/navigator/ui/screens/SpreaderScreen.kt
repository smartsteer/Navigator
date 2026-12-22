package eu.smartsteer.navigator.ui.screens

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import eu.smartsteer.navigator.core.spreader.GateMode
import eu.smartsteer.navigator.core.spreader.SpinTest
import eu.smartsteer.navigator.core.spreader.SpreaderAlarm
import eu.smartsteer.navigator.core.spreader.SpreaderConfig
import eu.smartsteer.navigator.ui.HardwareController
import eu.smartsteer.navigator.ui.components.ActionButton
import eu.smartsteer.navigator.ui.components.ButtonText
import eu.smartsteer.navigator.ui.components.IconKind
import eu.smartsteer.navigator.ui.components.Keypad
import eu.smartsteer.navigator.ui.components.KeypadMode
import eu.smartsteer.navigator.ui.components.KeypadRequest
import eu.smartsteer.navigator.ui.components.Label
import eu.smartsteer.navigator.ui.components.NavIcon
import eu.smartsteer.navigator.ui.components.Panel
import eu.smartsteer.navigator.ui.components.Pill
import eu.smartsteer.navigator.ui.components.SectionTitle
import eu.smartsteer.navigator.ui.components.Segmented
import eu.smartsteer.navigator.ui.components.touchVerticalScroll
import eu.smartsteer.navigator.ui.pl
import eu.smartsteer.navigator.ui.theme.Ss

/** Przełącznik maszyny roboczej na ekranie Oprysk: opryskiwacz / rozsiewacz (ta sama płytka Maszyna). */
@Composable
internal fun MachineKindSwitch(hw: HardwareController) {
    Segmented(listOf("OPRYSKIWACZ", "ROZSIEWACZ"), if (hw.spreader.active) 1 else 0, { hw.spreader.selectActive(it == 1) })
}

/**
 * Rozsiewacz nawozu (etap 20b): praca (dawka kg/ha, zasuwy L/P, START/STOP, zbiornik w kg),
 * ustawienia i kreator próby kręconej.
 */
@Composable
fun SpreaderScreen(hw: HardwareController, startInSettings: Boolean = false) {
    val rs = hw.spreader
    rs.tick
    val sp = hw.sprayer
    var settings by remember { mutableStateOf(startInSettings) }
    Column(Modifier.fillMaxSize().padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            if (rs.spinTest == null) MachineKindSwitch(hw)
            Text("Rozsiewacz", color = Ss.Text, fontSize = 22.sp, fontWeight = FontWeight.Bold)
            when {
                sp.simulated -> Pill("SYMULATOR — bez płytki", Ss.Warning)
                rs.linkOk -> Pill("PŁYTKA POŁĄCZONA · ${sp.source.label}", Ss.Accent, Ss.AccentSoft)
                else -> Pill("BRAK ŁĄCZNOŚCI Z PŁYTKĄ · ${sp.linkStatus.ifEmpty { sp.source.label }}", Color.White, Ss.Danger)
            }
            Box(Modifier.weight(1f))
            if (rs.spinTest == null) {
                ActionButton(Modifier.width(170.dp), onClick = { rs.startSpinTest() }) { ButtonText("PRÓBA KRĘCONA", size = 14.sp) }
                Segmented(listOf("PRACA", "USTAWIENIA"), if (settings) 1 else 0, { settings = it == 1 })
            }
            if (!hw.sprayerOnly) ActionButton(Modifier.width(150.dp), background = Ss.AccentSoft, contentColor = Ss.Accent, border = Ss.Accent,
                onClick = { sp.navRequest = "Map" }) {
                NavIcon(IconKind.Map, Ss.Accent)
                ButtonText("MAPA", Ss.Accent, 16.sp, FontWeight.Bold)
            }
        }
        val t = rs.spinTest
        when {
            t != null -> SpinTestView(hw, t)
            settings -> SpreaderSettings(hw)
            else -> SpreaderWork(hw)
        }
    }
}

@Composable
private fun SpreaderWork(hw: HardwareController) {
    val rs = hw.spreader
    val c = rs.config
    val pc = rs.computer
    val running = rs.running
    val speed = rs.speedKmh
    val actual = pc.actualKgHa(speed)
    val calibrated = c.curve.isCalibrated
    val ok = !pc.outOfRange

    Row(Modifier.fillMaxWidth().height(186.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        SprayTile(Modifier.weight(1.4f), "DAWKA", if (running) (if (ok) Ss.Accent else Ss.Warning) else Ss.Border) {
            Row(verticalAlignment = Alignment.Bottom) {
                Text(if (running && (rs.leftOpen || rs.rightOpen)) actual.pl(0) else "—", color = if (!running) Ss.TextMuted else if (ok) Ss.Accent else Ss.Warning,
                    fontSize = 46.sp, fontWeight = FontWeight.Bold, lineHeight = 48.sp)
                Text(" kg/ha", color = Ss.TextSoft, fontSize = 18.sp, modifier = Modifier.padding(bottom = 8.dp))
            }
            Text("zadana ${pc.rateKgHa.pl(0)} kg/ha · ${c.fertilizer}", color = Ss.TextSoft, fontSize = 15.sp, maxLines = 1)
            Text(
                when {
                    !calibrated -> "Brak próby kręconej — naciśnij PRÓBA KRĘCONA"
                    !running -> "STOP — zasuwy zamknięte"
                    speed < c.minSpeedKmh -> "Postój — zasuwy zamknięte"
                    pc.outOfRange -> "Za szybko dla tej dawki — zwolnij"
                    else -> "Dawka w normie"
                },
                color = if (!calibrated || (running && !ok)) Ss.Warning else Ss.TextMuted, fontSize = 13.sp, fontWeight = FontWeight.SemiBold,
            )
        }
        SprayTile(Modifier.weight(1f), "OTWARCIE ZASUW", Ss.Border) {
            BigNumber("${pc.leftPct.pl(0)} / ${pc.rightPct.pl(0)}", "%", Ss.Text)
            Label("lewa / prawa", Ss.TextSoft, 14.sp)
            rs.status?.let { st ->
                val pos = listOf(st.leftPosPct, st.rightPosPct)
                if (pos.any { it != null }) Label("położenie: ${pos.joinToString(" / ") { it?.pl(0) ?: "—" }} %", Ss.TextMuted, 12.sp)
            }
        }
        SprayTile(Modifier.weight(1f), "PRĘDKOŚĆ · GPS", Ss.Border) {
            val r = c.speedRangeKmh(pc.rateKgHa)
            val inRange = speed < 0.5 || r == null || speed in r
            BigNumber(speed.pl(1), "km/h", if (inRange) Ss.Text else Ss.Warning)
            Label(if (r != null) "dla dawki: ${r.start.pl(1)}–${r.endInclusive.pl(1)} km/h" else "zakres po próbie kręconej", if (inRange) Ss.TextSoft else Ss.Warning, 13.sp)
            Label("${pc.areaHa.pl(2)} ha · ${pc.usedKg.pl(0)} kg", Ss.TextMuted, 12.sp)
        }
        SpreaderTankTile(hw, Modifier.width(170.dp))
    }

    // Zasuwy: dotknięcie AUTO ↔ WYŁ.
    Panel(Modifier.fillMaxWidth(), padding = 12.dp) {
        SectionTitle("Zasuwy AUTO — dotknij zasuwę, aby ją zamknąć na stałe / przywrócić")
        Label(if (hw.sprayerOnly) "Bez nawigacji: AUTO = otwarta z przyciskiem START" else "Automat sekcji Navigatora: ${hw.session.sections.mode.label}", Ss.TextMuted, 13.sp)
        Row(Modifier.fillMaxWidth().height(110.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            GateBox(Modifier.weight(1f), "LEWA", rs.left, running && rs.leftOpen, pc.leftPct) { rs.toggleGate(true) }
            GateBox(Modifier.weight(1f), "PRAWA", rs.right, running && rs.rightOpen, pc.rightPct) { rs.toggleGate(false) }
        }
    }

    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.CenterVertically) {
        ActionButton(
            Modifier.width(230.dp).height(84.dp),
            background = if (running) Ss.Danger else Ss.Accent,
            contentColor = if (running) Color.White else Ss.OnAccent,
            border = Color.Transparent,
            onClick = { rs.toggleRun() },
        ) { ButtonText(if (running) "STOP" else "START", if (running) Color.White else Ss.OnAccent, 30.sp, FontWeight.Black) }
        Stepper("Dawka (krok ${c.rateStepKgHa.pl(0)} kg/ha)", "${pc.rateKgHa.pl(0)} kg/ha",
            onMinus = { rs.changeRate(-1) }, onPlus = { rs.changeRate(1) }, onCenter = { rs.resetRate() })
        Box(Modifier.weight(1f))
        ActionButton(Modifier.height(60.dp), onClick = { rs.resetTotals() }) { ButtonText("Zeruj ha / kg") }
    }
    val alarms = rs.activeAlarms
    if (alarms.isNotEmpty()) {
        val loud = alarms.any { it.loud }
        Row(
            Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(if (loud) Ss.Danger else Ss.Warning).padding(horizontal = 16.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text("⚠ " + alarms.joinToString(" · ") { it.text }, color = if (loud) Color.White else Ss.OnWarning, fontSize = 16.sp, fontWeight = FontWeight.Bold)
        }
    }
}

@Composable
private fun GateBox(modifier: Modifier, title: String, mode: GateMode, open: Boolean, pct: Double, onClick: () -> Unit) {
    val shape = RoundedCornerShape(12.dp)
    val bg = when { open -> Ss.Accent; mode == GateMode.OFF -> Ss.Ground; else -> Ss.SurfaceHigh }
    val fg = if (open) Ss.OnAccent else Ss.Text
    Column(
        modifier.fillMaxHeight().clip(shape).background(bg)
            .border(if (mode == GateMode.OFF) 3.dp else 0.dp, if (mode == GateMode.OFF) Ss.Danger else Color.Transparent, shape)
            .clickable(role = Role.Button, onClick = onClick).padding(8.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(2.dp, Alignment.CenterVertically),
    ) {
        Text(title, color = fg, fontSize = 24.sp, fontWeight = FontWeight.Black)
        Text(if (mode == GateMode.OFF) "WYŁ." else "AUTO", color = if (mode == GateMode.OFF) Ss.Danger else fg, fontSize = 14.sp, fontWeight = FontWeight.Bold)
        Text(if (open) "otwarta ${pct.pl(0)} %" else "zamknięta", color = fg, fontSize = 13.sp)
    }
}

@Composable
private fun SpreaderTankTile(hw: HardwareController, modifier: Modifier) {
    val rs = hw.spreader
    val t = rs.computer.tank
    val c = rs.config
    val frac = if (c.tankKg > 0) (t.kg / c.tankKg).coerceIn(0.0, 1.0) else 0.0
    val low = rs.computer.reserveAlarm()
    val color = if (low) Ss.Warning else Ss.Info
    SprayTile(modifier.clickable(role = Role.Button) { askFillKg(hw) }, "ZBIORNIK", if (low) Ss.Warning else Ss.Border) {
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.Bottom) {
            val track = Ss.SurfaceHigh
            Canvas(Modifier.width(26.dp).height(110.dp)) {
                drawRoundRect(track, size = size, cornerRadius = CornerRadius(8f, 8f))
                val h = (size.height * frac).toFloat()
                drawRoundRect(color, Offset(0f, size.height - h), Size(size.width, h), CornerRadius(8f, 8f))
            }
            Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Text(t.kg.pl(0), color = color, fontSize = 28.sp, fontWeight = FontWeight.Bold)
                Label("z ${c.tankKg.pl(0)} kg")
                Label("≈ ${t.hectaresLeft(rs.computer.rateKgHa).pl(1)} ha", Ss.TextSoft, 13.sp)
                Label(if (low) "REZERWA" else "dotknij: napełnij", if (low) Ss.Warning else Ss.Accent, 12.sp)
            }
        }
    }
}

private fun askFillKg(hw: HardwareController) {
    Keypad.open(KeypadRequest(
        title = "Ile kg nawozu wsypano?",
        initial = "",
        mode = KeypadMode.Number,
        hint = "Dodaje do stanu. Wpisz 0, aby wyzerować zbiornik; pojemność ${hw.spreader.config.tankKg.pl(0)} kg.",
        maxLength = 6,
        filter = { v -> v.filter { it.isDigit() || it in ".," } },
    ) { s ->
        s.replace(',', '.').toDoubleOrNull()?.let { kg -> if (kg == 0.0) hw.spreader.setTank(0.0) else hw.spreader.fill(kg) }
    })
}

// ---------------------------------------------------------------- próba kręcona

@Composable
private fun SpinTestView(hw: HardwareController, t: SpinTest) {
    val rs = hw.spreader
    rs.tick
    val c = rs.config
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Panel(Modifier.weight(1.3f).fillMaxHeight()) {
            SectionTitle("Próba kręcona — lewa zasuwa")
            Text(
                "1. Zatrzymaj ciągnik, wyłącz WOM / zdejmij talerze.  2. Podstaw worek lub pojemnik pod LEWĄ zasuwę.  " +
                    "3. Ustaw otwarcie i czas, naciśnij START — zasuwa sama się zamknie.  4. Zważ nawóz i wpisz kg.  " +
                    "Wystarczą 3 próby (np. 20, 40, 60 %), więcej = dokładniejsza dawka.",
                color = Ss.TextSoft, fontSize = 15.sp,
            )
            when (t.phase) {
                SpinTest.Phase.SETUP -> {
                    SettingRow("Otwarcie zasuwy, %") {
                        NumberBox("Otwarcie zasuwy, %", t.openingPct, 0, 5.0, 100.0) { t.setOpening(it); rs.spinTestChanged() }
                    }
                    SettingRow("Czas próby, s") {
                        NumberBox("Czas próby, s", t.seconds, 0, 10.0, 300.0) { t.setSeconds(it); rs.spinTestChanged() }
                    }
                    if (!rs.linkOk) Label("Brak łączności z płytką — zasuwa się nie otworzy.", Ss.Danger, 14.sp)
                    ActionButton(Modifier.fillMaxWidth().height(84.dp), background = Ss.Accent, contentColor = Ss.OnAccent, border = Color.Transparent,
                        onClick = { t.start(); rs.spinTestChanged() }) {
                        ButtonText("START — otwórz lewą na ${t.openingPct.pl(0)} % przez ${t.seconds.pl(0)} s", Ss.OnAccent, 20.sp, FontWeight.Black)
                    }
                }
                SpinTest.Phase.RUNNING -> {
                    Text("Sypie… ${t.remainingS.pl(0)} s", color = Ss.Accent, fontSize = 44.sp, fontWeight = FontWeight.Black)
                    Label("Zasuwa otwarta na ${t.openingPct.pl(0)} %", Ss.TextSoft, 15.sp)
                    ActionButton(Modifier.fillMaxWidth().height(84.dp), background = Ss.Danger, contentColor = Color.White, border = Color.Transparent,
                        onClick = { t.stop(); rs.spinTestChanged() }) {
                        ButtonText("STOP — zamknij zasuwę", Color.White, 22.sp, FontWeight.Black)
                    }
                }
                SpinTest.Phase.WEIGH -> {
                    Text("Zważ nawóz z worka", color = Ss.Text, fontSize = 26.sp, fontWeight = FontWeight.Bold)
                    Label("Otwarcie ${t.openingPct.pl(0)} %, czas ${t.elapsedS.pl(1)} s", Ss.TextSoft, 15.sp)
                    ActionButton(Modifier.fillMaxWidth().height(72.dp), background = Ss.Accent, contentColor = Ss.OnAccent, border = Color.Transparent,
                        onClick = {
                            Keypad.open(KeypadRequest(
                                title = "Ile kg nawozu w worku?",
                                initial = "",
                                mode = KeypadMode.Number,
                                hint = "Sam nawóz, bez worka (np. 6,4).",
                                maxLength = 7,
                                filter = { v -> v.filter { it.isDigit() || it in ".," } },
                            ) { s -> s.replace(',', '.').toDoubleOrNull()?.let { t.weighed(it); rs.spinTestChanged() } })
                        }) { ButtonText("Wpisz zważone kg", Ss.OnAccent, 20.sp, FontWeight.Bold) }
                    ActionButton(Modifier.fillMaxWidth(), onClick = { t.discard(); rs.spinTestChanged() }) { ButtonText("Powtórz tę próbę (odrzuć)") }
                }
            }
        }
        Panel(Modifier.weight(1f).fillMaxHeight()) {
            SectionTitle("Wyniki prób")
            val merged = t.merged()
            if (merged.isEmpty()) Label("Brak prób.", Ss.TextMuted, 14.sp)
            merged.forEach { p ->
                val fresh = t.points.any { it.openingPct == p.openingPct }
                Text("${p.openingPct.pl(0)} % → ${p.kgPerMin.pl(1)} kg/min  (${p.kg.pl(2)} kg / ${p.seconds.pl(0)} s)" + if (fresh) "  · nowa" else "",
                    color = if (fresh) Ss.Accent else Ss.Text, fontSize = 15.sp)
            }
            val preview = SpreaderConfig(widthM = c.widthM, targetKgHa = c.targetKgHa, calibration = merged)
            preview.speedRangeKmh()?.let { r ->
                Label("Przy ${c.targetKgHa.pl(0)} kg/ha i ${c.widthM.pl(0)} m: jedź ${r.start.pl(1)}–${r.endInclusive.pl(1)} km/h", Ss.TextSoft, 14.sp)
            }
            Box(Modifier.weight(1f))
            ActionButton(Modifier.fillMaxWidth(), background = if (t.points.isEmpty()) Ss.SurfaceHigh else Ss.Accent,
                contentColor = if (t.points.isEmpty()) Ss.Text else Ss.OnAccent,
                onClick = { rs.finishSpinTest(true) }) {
                ButtonText(if (t.points.isEmpty()) "Zakończ" else "Zapisz próby i zakończ", if (t.points.isEmpty()) Ss.Text else Ss.OnAccent)
            }
            ActionButton(Modifier.fillMaxWidth(), onClick = { rs.finishSpinTest(false) }) { ButtonText("Odrzuć nowe próby") }
        }
    }
}

// ---------------------------------------------------------------- ustawienia

@Composable
private fun SpreaderSettings(hw: HardwareController) {
    val rs = hw.spreader
    val c = rs.config
    fun set(n: SpreaderConfig) = rs.update(n)
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Column(Modifier.weight(1f).fillMaxHeight().touchVerticalScroll(), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            LinkPanel(hw)
            Panel(Modifier.fillMaxWidth()) {
                SectionTitle("Rozsiewacz")
                SettingRow("Szerokość rozrzutu, m") { NumberBox("Szerokość rozrzutu, m", c.widthM, 1, 1.0, 60.0) { set(c.copy(widthM = it)) } }
                SettingRow("Nawóz") {
                    val shape = RoundedCornerShape(10.dp)
                    Box(
                        Modifier.width(220.dp).height(52.dp).clip(shape).background(Ss.Ground).border(1.dp, Ss.Border, shape)
                            .clickable(role = Role.Button) {
                                Keypad.open(KeypadRequest(title = "Nawóz", initial = c.fertilizer, mode = KeypadMode.Text, maxLength = 40) { s ->
                                    if (s.isNotBlank()) set(c.copy(fertilizer = s.trim()))
                                })
                            },
                        contentAlignment = Alignment.Center,
                    ) { Text(c.fertilizer, color = Ss.Text, fontSize = 15.sp, fontWeight = FontWeight.Bold, maxLines = 1, textAlign = TextAlign.Center) }
                }
                SettingRow("Wyprzedzenie otwarcia, s") { NumberBox("Wyprzedzenie otwarcia, s", c.leadOnMs / 1000.0, 1, 0.0, 5.0) { set(c.copy(leadOnMs = (it * 1000).toInt())) } }
                SettingRow("Wyprzedzenie zamknięcia, s") { NumberBox("Wyprzedzenie zamknięcia, s", c.leadOffMs / 1000.0, 1, 0.0, 5.0) { set(c.copy(leadOffMs = (it * 1000).toInt())) } }
                SettingRow("Zamknij poniżej, km/h") { NumberBox("Minimalna prędkość, km/h", c.minSpeedKmh, 1, 0.0, 10.0) { set(c.copy(minSpeedKmh = it)) } }
                val same = rs.profileMatches(hw.profile)
                ActionButton(Modifier.fillMaxWidth(), background = if (same) Ss.SurfaceHigh else Ss.Accent, contentColor = if (same) Ss.Text else Ss.OnAccent,
                    onClick = { hw.updateProfile(rs.applyTo(hw.profile)) }) {
                    ButtonText(if (same) "Sekcje maszyny zgodne z rozsiewaczem ✓" else "Zastosuj do sekcji maszyny (2 zasuwy, szerokość, wyprzedzenia)",
                        if (same) Ss.Text else Ss.OnAccent)
                }
            }
        }
        Column(Modifier.weight(1f).fillMaxHeight().touchVerticalScroll(), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Panel(Modifier.fillMaxWidth()) {
                SectionTitle("Dawka i zbiornik")
                SettingRow("Dawka zadana, kg/ha") { NumberBox("Dawka, kg/ha", c.targetKgHa, 0, 5.0, 2000.0) { set(c.copy(targetKgHa = it)) } }
                SettingRow("Krok ± dawki, kg/ha") { NumberBox("Krok dawki, kg/ha", c.rateStepKgHa, 0, 1.0, 200.0) { set(c.copy(rateStepKgHa = it)) } }
                SettingRow("Pojemność zbiornika, kg") { NumberBox("Pojemność zbiornika, kg", c.tankKg, 0, 50.0, 20_000.0) { set(c.copy(tankKg = it)) } }
                SettingRow("Rezerwa (alarm), kg") { NumberBox("Rezerwa, kg", c.reserveKg, 0, 0.0, 5000.0) { set(c.copy(reserveKg = it)) } }
            }
            Panel(Modifier.fillMaxWidth()) {
                SectionTitle("Krzywa wydatku (próby kręcone)")
                if (c.calibration.isEmpty()) Label("Brak prób — zrób PRÓBĘ KRĘCONĄ (u góry ekranu).", Ss.Warning, 14.sp)
                c.calibration.forEach { p ->
                    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                        Text("${p.openingPct.pl(0)} % → ${p.kgPerMin.pl(1)} kg/min", Modifier.weight(1f), color = Ss.Text, fontSize = 15.sp)
                        ActionButton(onClick = { rs.removeCalPoint(p.openingPct) }) { ButtonText("Usuń") }
                    }
                }
                c.speedRangeKmh()?.let { r ->
                    Label("Przy ${c.targetKgHa.pl(0)} kg/ha jedź ${r.start.pl(1)}–${r.endInclusive.pl(1)} km/h", Ss.TextSoft, 14.sp)
                }
            }
        }
    }
}

// ---------------------------------------------------------------- Mapa

/** Miniatura rozsiewacza na Mapie: dawka kg/ha, zasuwy, zbiornik, START/STOP. Dotknięcie → ekran Oprysk (rozsiewacz). */
@Composable
fun SpreaderMini(hw: HardwareController, modifier: Modifier = Modifier) {
    val rs = hw.spreader
    rs.tick
    if (hw.navOnly || !rs.active) return
    val pc = rs.computer
    val running = rs.running
    val ok = !pc.outOfRange && rs.activeAlarms.none { it.loud }
    val low = pc.reserveAlarm()
    val shape = RoundedCornerShape(14.dp)
    Column(
        modifier.width(200.dp).clip(shape).background(Ss.Surface.copy(alpha = 0.94f))
            .border(if (running && !ok) 2.dp else 1.dp, if (running && !ok) Ss.Warning else Ss.Border, shape),
    ) {
        Column(
            Modifier.fillMaxWidth().clickable(role = Role.Button) { hw.sprayer.navRequest = "Sprayer" }.padding(horizontal = 12.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(2.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("ROZSIEW", color = Ss.TextMuted, fontSize = 11.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
                Text("ustawienia ›", color = Ss.Accent, fontSize = 11.sp, fontWeight = FontWeight.Bold)
            }
            Row(verticalAlignment = Alignment.Bottom) {
                val open = rs.leftOpen || rs.rightOpen
                Text(if (running && open) pc.actualKgHa(rs.speedKmh).pl(0) else "—", color = if (!running) Ss.TextMuted else if (ok) Ss.Accent else Ss.Warning,
                    fontSize = 30.sp, fontWeight = FontWeight.Bold)
                Text(" / ${pc.rateKgHa.pl(0)} kg/ha", color = Ss.TextSoft, fontSize = 13.sp, modifier = Modifier.padding(bottom = 5.dp))
            }
            Text("zasuwy ${pc.leftPct.pl(0)} / ${pc.rightPct.pl(0)} %", color = Ss.TextSoft, fontSize = 13.sp)
            Text("zbiornik ${pc.tank.kg.pl(0)} kg" + (if (low) " · REZERWA" else ""), color = if (low) Ss.Warning else Ss.Info, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
            rs.activeAlarms.firstOrNull { it != SpreaderAlarm.RESERVE }?.let { a ->
                Text("⚠ ${a.text}", color = if (a.loud) Ss.Danger else Ss.Warning, fontSize = 12.sp, fontWeight = FontWeight.Bold, maxLines = 2)
            }
            Row(Modifier.fillMaxWidth().height(10.dp).padding(top = 2.dp), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
                Box(Modifier.weight(1f).fillMaxHeight().clip(RoundedCornerShape(2.dp)).background(if (running && rs.leftOpen) Ss.Accent else Ss.SurfaceHigh))
                Box(Modifier.weight(1f).fillMaxHeight().clip(RoundedCornerShape(2.dp)).background(if (running && rs.rightOpen) Ss.Accent else Ss.SurfaceHigh))
            }
        }
        Box(
            Modifier.fillMaxWidth().height(52.dp).background(if (running) Ss.Danger else Ss.Accent)
                .clickable(role = Role.Button) { rs.toggleRun() },
            contentAlignment = Alignment.Center,
        ) { Text(if (running) "STOP" else "START ROZSIEWU", color = if (running) Color.White else Ss.OnAccent, fontSize = 18.sp, fontWeight = FontWeight.Black) }
    }
}
