// SmartSteer Ster (etap 17): mostek Navigator (UDP, PGN 160/161) <-> płytka Maszyna (CAN2, 250 kbit/s). GPLv3.
// Logika w ss_most.cpp (testy: firmware/ster/test). Opis ramek: docs/MASZYNA.md.
// CAN2 na pinach 0 (RX) / 1 (TX) przez MCP2562 — schemat hardware/ster/kicad/ster.py.
#include <FlexCAN_T4.h>

FlexCAN_T4<CAN2, RX_SIZE_256, TX_SIZE_16> ssCan;
ss::Most ssMost;
elapsedMillis ssStatusTimer;

void ssMostSetup()
{
    ssCan.begin();
    ssCan.setBaudRate(250000);
    ssCan.setMaxMB(16);
    ssCan.enableFIFO();
    Serial.println("SmartSteer: CAN2 (płytka Maszyna) 250 kbit/s");
}

static void ssCanSend(const ss::CanFrame& f)
{
    CAN_message_t m;
    m.id = f.id;
    m.len = f.len;
    m.flags.extended = 0;
    for (uint8_t i = 0; i < 8; i++) m.buf[i] = f.data[i];
    ssCan.write(m);
}

// Wywoływane z ReceiveUdp() dla PGN 160: d = dane, n = długość z ramki.
void ssMostZNavigatora(const uint8_t* d, uint8_t n)
{
    ss::CanFrame f[3];
    int k = ssMost.fromNavigator(d, n, millis(), f);
    for (int i = 0; i < k; i++) ssCanSend(f[i]);
}

// Wywoływane z ReceiveUdp() dla PGN 163 (panel przełączników): dane → CAN 0x386 / 0x387.
void ssMostPanel(const uint8_t* d, uint8_t n)
{
    ss::CanFrame f[2];
    int k = ssMost.panelDisplay(d, n, f);
    for (int i = 0; i < k; i++) ssCanSend(f[i]);
}

// Wywoływane z ReceiveUdp() dla PGN 164 (zasuwy rozsiewacza) → CAN 0x303.
void ssMostRozsiewacz(const uint8_t* d, uint8_t n)
{
    ss::CanFrame f;
    if (ssMost.spreaderFromNavigator(d, n, millis(), f)) ssCanSend(f);
}

void ssMostLoop()
{
    CAN_message_t m;
    while (ssCan.read(m))
    {
        if (!m.flags.extended) ssMost.fromCan(m.id, m.buf, m.len, millis());
    }
    if (ssStatusTimer >= 100)
    {
        ssStatusTimer = 0;
        uint8_t out[ss::MOST_FRAME];
        size_t n = ssMost.statusFrame(millis(), out);
        if (n) SendUdp(out, (uint8_t)n, Eth_ipDestination, portDestination);
        uint8_t pf[ss::MOST_PANEL_FRAME];
        size_t pn = ssMost.panelFrame(millis(), pf);
        if (pn) SendUdp(pf, (uint8_t)pn, Eth_ipDestination, portDestination);
        uint8_t sf[ss::MOST_SPREADER_FRAME];
        size_t sn = ssMost.spreaderFrame(millis(), sf);
        if (sn) SendUdp(sf, (uint8_t)sn, Eth_ipDestination, portDestination);
    }
}
