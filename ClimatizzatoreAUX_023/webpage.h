// webpage.h
// Pagina web HTML/JS della dashboard, isolata in un header separato.
// IMPORTANTE: questo file NON deve chiamarsi con lo stesso nome dello sketch
// e va tenuto come .h (non .ino), altrimenti l'IDE Arduino prova a generare
// automaticamente i prototipi delle funzioni e si confonde con il codice
// JavaScript contenuto nella stringa (es. 'async function refresh() {'),
// causando errori come: "error: 'asyncfunction' does not name a type".
#pragma once

// Nota su PROGMEM: su ESP32 l'attributo e' di fatto ridondante — basta "const"
// perche' il linker allochi l'array in Flash (DROM) invece che in RAM. Lo
// manteniamo comunque per portabilita', nel caso questo sketch venga adattato
// a piattaforme dove PROGMEM e' invece necessario (AVR, ESP8266).
//
// ESP32-EnergyLogger - Logger Energetico ESP32 - PZEM004T
// Copyright (C) 2026 Giuseppe Mian
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://gnu.org>.
//
// ESP32-EnergyLogger - Logger Energetico ESP32 - PZEM004T
// Copyright (C) 2026 Giuseppe Mian
//
// Questo programma è software libero: puoi ridistribuirlo e/o modificarlo
// secondo i termini della GNU General Public License pubblicata dalla
// Free Software Foundation, nella versione 3 della licenza o (a tua scelta)
// qualsiasi versione successiva.
//
// Questo programma è distribuito nella speranza che sia utile,
// ma SENZA ALCUNA GARANZIA; senza neppure la garanzia implicita di
// COMMERCIABILITÀ o IDONEITÀ PER UN PARTICOLARE SCOPO. Vedi la
// GNU General Public License per maggiori dettagli.
//
// Dovresti aver ricevuto una copia della GNU General Public License
// insieme a questo programma. In caso contrario, vedi <https://gnu.org>.
//
// Nota: questa è una traduzione non ufficiale a scopo informativo;
// per i termini legalmente vincolanti fare riferimento al testo originale in inglese.


const char INDEX_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>BepiMian - Log AC AUX</title>
<style>
  :root{
    /* Tema chiaro, alto contrasto: pensato per essere letto all'aperto /
       in piena luce, non su un monitor buio in ufficio. */
    --bg:#f1f5f9; --panel:#ffffff; --border:#e2e8f0;
    --text:#0f172a; --muted:#64748b; --accent:#0369a1;
    --ok:#16a34a; --ok-bg:#dcfce7;
    --off:#dc2626; --off-bg:#fee2e2;
  }
  *{box-sizing:border-box;}
  body{
    margin:0; padding:8px 8px 16px; background:var(--bg); color:var(--text);
    font-family:-apple-system,Segoe UI,Roboto,Arial,sans-serif;
    max-width:900px; margin-left:auto; margin-right:auto;
  }

  /* --- Header compatto --- */
  header{
    display:flex; align-items:center; justify-content:space-between; gap:8px;
    padding:4px 2px 8px; border-bottom:1px solid var(--border); margin-bottom:8px;
  }
  header h1{font-size:0.88rem; font-weight:700; margin:0; line-height:1.2;}
  .badge{
    display:inline-flex; align-items:center; gap:5px; flex-shrink:0;
    padding:3px 10px; border-radius:999px; font-weight:700; font-size:0.72rem;
  }
  .badge .dot{width:7px; height:7px; border-radius:50%;}
  .badge.on{background:var(--ok-bg); color:var(--ok);}
  .badge.on .dot{background:var(--ok); animation:pulse 1.6s infinite;}
  .badge.off{background:var(--off-bg); color:var(--off);}
  .badge.off .dot{background:var(--off);}
  @keyframes pulse{0%,100%{opacity:1;} 50%{opacity:0.35;}}

  /* --- Sezioni e griglia "readout" --- */
  .sec-title{
    font-size:0.66rem; font-weight:700; text-transform:uppercase; letter-spacing:0.05em;
    color:var(--accent); margin:8px 2px 4px; padding-left:6px;
    border-left:3px solid var(--accent);
  }
  .grid{
    display:grid; grid-template-columns:repeat(auto-fill,minmax(82px,1fr));
    gap:4px;
  }
  .ro{
    background:var(--panel); border:1px solid var(--border); border-radius:7px;
    padding:4px 6px; min-height:38px; display:flex; flex-direction:column; justify-content:center;
  }
  .ro .lbl{
    color:var(--muted); font-size:0.56rem; text-transform:uppercase; letter-spacing:0.01em;
    line-height:1.1; margin-bottom:1px;
  }
  .ro .val{
    font-size:0.8rem; font-weight:700; color:var(--text); line-height:1.15;
  }
  .ro.temp .val{
    font-size:1rem; color:var(--accent); font-variant-numeric:tabular-nums;
  }

  /* --- Strumenti in fondo (grafico / log / CSV), dietro un tap --- */
  .tools{margin-top:10px;}
  details{
    background:var(--panel); border:1px solid var(--border); border-radius:9px;
    padding:6px 10px; margin-bottom:6px;
  }
  summary{
    cursor:pointer; font-weight:600; font-size:0.78rem; padding:3px 0;
    list-style:none;
  }
  summary::-webkit-details-marker{display:none;}
  summary::before{content:"▸ "; color:var(--accent);}
  details[open] summary::before{content:"▾ ";}
  details[open] summary{margin-bottom:6px; border-bottom:1px solid var(--border); padding-bottom:6px;}

  .scope{
    background:#0b1220; border-radius:8px; padding:8px;
  }
  #historyChart{width:100%; height:auto; max-width:100%; display:block;}

  .btn{
    display:inline-block; background:var(--accent); color:#ffffff; font-weight:600;
    padding:6px 14px; border-radius:8px; text-decoration:none; font-size:0.78rem;
    margin-top:6px;
  }
  .btn:hover{opacity:0.85;}

  .note{color:var(--muted); font-size:0.68rem; margin:6px 2px 2px; line-height:1.35;}

  #log{
    background:#000; color:#0f0; font-family:monospace; font-size:0.68rem;
    padding:8px; border-radius:7px; max-height:180px; overflow-y:auto;
    white-space:pre-wrap;
  }
  .adv-row{
    display:flex; justify-content:space-between; gap:10px; font-size:0.75rem;
    padding:3px 0; border-bottom:1px solid var(--border); margin-bottom:6px;
  }
  .adv-row .lbl{color:var(--muted);}
  .adv-row .val{font-family:monospace;}

  footer{margin-top:10px; color:var(--muted); font-size:0.66rem; text-align:center;}
  footer a{color:var(--accent);}
</style>
</head>
<body>

  <header>
    <h1BepiMian - Log AC AUX</h1>
    <span id="connBadge" class="badge off"><span class="dot"></span>offline</span>
  </header>

  <div class="sec-title">Temperature</div>
  <div class="grid">
    <div class="ro temp"><div class="lbl">T1 Ambiente</div><div class="val" id="vAmbient">--</div></div>
    <div class="ro temp"><div class="lbl">T4 Esterna</div><div class="val" id="vOutdoor">--</div></div>
    <div class="ro temp"><div class="lbl">Target</div><div class="val" id="vTarget">--</div></div>
    <div class="ro temp"><div class="lbl">T2 Batteria int.</div><div class="val" id="vInbound">--</div></div>
    <div class="ro temp"><div class="lbl">T3 Batteria est.</div><div class="val" id="vOutbound">--</div></div>
    <div class="ro temp"><div class="lbl">Tp Compressore</div><div class="val" id="vCompressor">--</div></div>
  </div>

  <div class="sec-title">Funzionamento</div>
  <div class="grid">
    <div class="ro"><div class="lbl">Accensione</div><div class="val" id="vPower">--</div></div>
    <div class="ro"><div class="lbl">Modalita'</div><div class="val" id="vMode">--</div></div>
    <div class="ro"><div class="lbl">Ventola</div><div class="val" id="vFanSpeed">--</div></div>
    <div class="ro"><div class="lbl">Ventola reale</div><div class="val" id="vRealFan">--</div></div>
    <div class="ro"><div class="lbl">Turbo / Mute</div><div class="val" id="vTurboMute">--</div></div>
    <div class="ro"><div class="lbl">Alette vert.</div><div class="val" id="vVLouver">--</div></div>
    <div class="ro"><div class="lbl">Alette orizz.</div><div class="val" id="vHLouver">--</div></div>
    <div class="ro"><div class="lbl">Sbrinamento</div><div class="val" id="vDefrost">--</div></div>
    <div class="ro"><div class="lbl">Sleep</div><div class="val" id="vSleep">--</div></div>
    <div class="ro"><div class="lbl">Clean</div><div class="val" id="vClean">--</div></div>
    <div class="ro"><div class="lbl">Antimuffa</div><div class="val" id="vMildew">--</div></div>
    <div class="ro"><div class="lbl">Ionizzatore</div><div class="val" id="vHealth">--</div></div>
    <div class="ro"><div class="lbl">Display</div><div class="val" id="vDisplay">--</div></div>
    <div class="ro"><div class="lbl">Limite potenza</div><div class="val" id="vPowerLimit">--</div></div>
    <div class="ro"><div class="lbl">Potenza inverter</div><div class="val" id="vInverterPower">--</div></div>
    <div class="ro"><div class="lbl">Tipo compressore</div><div class="val" id="vCompressorType">--</div></div>
  </div>

  <div class="tools">
    <details id="chartDetails">
      <summary>Grafico storico</summary>
      <div class="scope">
        <canvas id="historyChart" width="900" height="320"></canvas>
      </div>
      <a class="btn" href="/data.csv" download="storico_aux_ac.csv">Scarica CSV storico</a>
      <div class="note">
        Asse tempo relativo all'avvio del logging (nessun orologio reale: rete isolata, senza internet).
        La fascia colorata indica sbrinamento attivo.
      </div>
    </details>

    <details id="logDetails">
      <summary>Diagnostica avanzata</summary>
      <div class="adv-row">
        <span class="lbl">Byte non decodificati</span>
        <span class="val" id="vRawBytes">--</span>
      </div>
      <div id="log">In attesa di dati...</div>
      <div class="note">
        Byte di protocollo non identificati con certezza (nemmeno dall'autore originale del reverse
        engineering): possibile frequenza compressore / EEV / corrente / tensione, senza mappatura affidabile. 
<br>
<br>Elenco Climatizzatori compatibili con questo: 
<li>ANDE (models: AND-12/FA+, AND-AMWM-H12(JA) / AND-AM2-H18/4DR3)</li>
<li>Argo (models: Greenstyle 9000, Greenstyle 12000, Greenstyle 18000)</li>
<li>Arielli (models: ASW-H09B4/FGR3DI-EU)</li>
<li>AUX (models: ALLD-H18/4R1C / AL-H18/4R1C(U), ALMD-H48/5DR2 / AL-H48/5DR2(U), ALMD-H24/4DR2A / AL-H24/4DR2A(U), AMWM-H07/4R1 multisplit, AMWM-H07/4R2(J) multisplit, AMWM-H12/4R2(J) multisplit, AMWM-H12/4R3 multisplit, ASM-H12LL, ASM-H24LD, ASW-12A3INV/SS, ASW-H07A4/DE-R1DI, ASW-H07A4/FP-R1DI, ASW-H07A4/JD-R1, ASW-H09A4/FP-R1DI, ASW-H09A4/LK-700R1, ASW-H09A4/LK-700R1DI, ASW-H09B4/LK-700R1, ASW-H09B7A4, ASW-H12A4/FAR1, ASW-H12A4/HA-R2DI, ASW-H12A4/JD-R2DI, ASW-H12B4/JD-R2DI, ASW-H12C5A4/CAR3DI-B8-5, ASW-H12C5C4/JER3DI-B8-2, ASW-H12C5C4/JOR3DI-B8, ASW-H12U3/JIR1DI-US, ASW-H18A4/QH-R1DI / AS-H18A4/QH-R1DI, ASW-H18A4⁄BA-R2DI, ASW-H18E3A4, AUX-07JO/I / AUX-M3-21LCLH multisplit, AUX-09CAA/I / ASW-H09A4/CAR3DI-C3, AUX-12JO/I / AUX-M3-21LCLH multisplit, AUX-12F3H, AUX-18QC/I / AUX-18QC/O, AWM-09G1V4-X, HA-18000BTU, KFR-26GW/BpHRB+3, KFR-26GW/BpQYA2+2R3, KFR-26GW/BpQYD2+2R3, KFR-26GW/BpR3QYA1+1, KFR-26GW/BpR3QYD1+1, KFR-26GW/BpR3QYQ1+1, KFR-26GW/BpR3QYQ2+2, KFR-35GW/BpQYA1+1R3, KFR-35GW/BpQYA2+2R3, KFR-35GW/BpQYD1+1R3, KFR-35GW/BpQYD2+2R3, KFR-35GW/BpR3QYQ1+1, KFR-35GW/BpR3QYQ2+2 (Vedi https://github.com/GrKoR/esphome_aux_ac_component/issues/71 per maggiori dettagli su Aegean Sea [爱琴海] AUX family AC connection, QG-12000BTU)</li>
<li>Ballu (models: BLC_CF/in-60HN1 / BLC_O/out-60HN1, Orbis BPAC-08 OR/N6, BSUI/in-09HN8 / BSUI/out-09HN8, BSUI/in-12HN8 / BSUI/out-12HN8, BSUI/in-18HN8 / BSUI/out-18HN8, BSW/in-09HN1 / BSW/out-09HN1, BSW/in-12HN1 / BSW/out-12HN1, BSW/in-18HN1 / BSW/out-18HN1)</li>
<li>Baymak (models: Elegant Plus 9, Elegant Plus 12)</li>
<li>Baxi (models: JSGNW25, JSGNW35)</li>
<li>Centek (models: CT-65A09, CT-65A12, CT-65EDC07, CT-65F09, CT-65F12, CT-65FDC07, CT-65FDC09, CT-65J09, CT-65J12, CT-65J24, CT-65K07, CT-65Q09, CT-65Q12, CT-65RDC07, CT-65RDC09, CT-65RDC12, CT-65SDC07, CT-65SDC09, CT-65SDC18, CT-65U13, CT-65U18, CT-65V12, CT-65V24, CT-65X12, CT-65Z10, CT-65Z18)</li>
<li>Costway (models: FP10318US-22WH, FP10524US-22WH, FP10898US, FP10895US, FP10412US-22WH)</li>
<li>Dimstal (model: SMND-QC-12-J-Smart ECO)</li>
<li>Electrolux (models: EACS/I-07HSK/N3, EACS/I-09HIX-BLACK/N8)</li>
<li>Elgin (models: HIFI09C2WA / HIFE09C2CA, HJFI12C2WB, HWFI09B2IA / HWFE09B2NA, HWFI30B2IA / HWFE30B2NA)</li>
<li>Energolux (models: SAS07L2-A, SAS07L4-A, SAS07M2-AI, SAS09B3-A, SAS09L4-A, SAS09Z4-AI, SAS09Z6-AI, SAS12BN1-AI, SAS18Z4-AI)</li>
<li>Family Line (models: PREMIUM 12 + WIFI)</li>
<li>Fujico (models: ACF-I07AHRDN1)</li>
<li>Hyundai (models: H-AR16-07H, H-AR21-07H, H-AR21-09H)</li>
<li>iClima (models: ICI-09A/IUI-09A)</li>
<li>Idea (models: ISR-12HR-SA7-DN1 ION)</li>
<li>IGC (models: RAK-07NH multysplit, RAS-07AX/RAC-07AX, RAS-V09N2X/RAC-V09N2X, RAS-V12NQR/RAC-V12NQR)</li>
<li>IKON (models: ASW-H12C5C4/HCR3DI-B8)</li>
<li>Ishimatsu (models: AVK-07I, AVK-09I)</li>
<li>Loriot (models: LAC-09AS)</li>
<li>Mirage (models: EWC121E - CWC121E)</li>
<li>Osaka (models: STVP-12HH3)</li>
<li>Quadro (models: AC-35 CH-FY Bio)</li>
<li>RCool (models: GRA12B0-KSZKLM641)</li>
<li>Rinnai (models: RINV25RC)</li>
<li>Roda (models: RS-AL09F, RS-AL12F, RS-AL24F)</li>
<li>Rovex (models: RS-07ALS1, RS-09ALS1, RS-12ALS1)</li>
<li>Royal Clima (models: CO-D 18HNI/CO-E 18HNI, CO-D 24HNI/CO-E 24HNI, RC-VNR29HN, RC-RNC28HN, RCI-SA30HN)</li>
<li>RVX (models: RS-12ALS)</li>
<li>Samurai (models: SMA-07HRN1 ION, SMA-09HRN1 ION)</li>
<li>Scarlett  (models: RRI-09-MPI)</li>
<li>Smart air (models: FLAME F-09-IAQ/Y24)</li>
<li>Snow leopard (models: SL-88SDC07, SL-88SDC09)</li>
<li>SEVRA (models: SEV-09JO)</li>
<li>Subtropic (models: SUB/in-07HN1 / SUB/out-07HN1, SUB/in-09HN1 / SUB/out-09HN1, SUB/in-12HN1 / SUB/out-12HN1)</li>
<li>Tesla (models: TA27FFUL-0932IA, TA35FFML-12410M)</li>
<li>Tornado (models: ISKA-INV-12 X WIFI EU)</li>
<li>TOYOTOMI (models: SONZAI THN/THG-A35SZ)</li>
<li>Vertex (models: Falcon-18A)</li>
<li>VORTEX (models: VAI-A 1219F JMRV, VAI1220JPMRBW)</li>
<li>VOX (models: IJO09-SC4D, IVA5-12JR1)</li>
<li>Xigma (models: XG-SJ56RHA-IDU)</li>
<li>Zephir (models: ZEL 12000BTU)</li>
<li>Бирюса (models: B-07DPR/B-07DPQ, B-09FIR/B-09FIQ)</li>

 </div>
    </details>
  </div>

  <footer>Reimplementazione indipendente by Bepi Mian © 2026, ispirata a
    <a href="https://github.com/GrKoR/esphome_aux_ac_component">esphome_aux_ac_component</a>
  </footer>

<script>
function setVal(id, text) {
  const el = document.getElementById(id);
  if (el) el.textContent = text;
}

function fmtTemp(v) {
  return (v === null || v === undefined) ? '--' : v.toFixed(1) + ' °C';
}

// ---------------------------------------------------------------------------
// Lettura live: aggiorna SOLO il testo dei campi gia' presenti nell'HTML,
// non ricostruisce mai la griglia. Cosi' la pagina resta sempre "disegnata"
// con tutti i parametri (segnaposto "--" finche' non arriva il primo dato),
// e in caso di disconnessione l'unico indicatore e' il badge in alto: i
// valori restano quelli dell'ultima lettura valida, senza blocchi di avviso
// che coprono lo schema.
// ---------------------------------------------------------------------------
async function refresh() {
  try {
    const r = await fetch('/api/status');
    const d = await r.json();

    const badge = document.getElementById('connBadge');
    badge.className = 'badge ' + (d.hasConnection ? 'on' : 'off');
    badge.innerHTML = '<span class="dot"></span>' + (d.hasConnection ? 'online' : 'offline');

    setVal('vAmbient', fmtTemp(d.ambientTemperature));
    setVal('vOutdoor', fmtTemp(d.outdoorTemperature));
    setVal('vTarget', fmtTemp(d.targetTemperature));
    setVal('vInbound', fmtTemp(d.inboundTemperature));
    setVal('vOutbound', fmtTemp(d.outboundTemperature));
    setVal('vCompressor', fmtTemp(d.compressorTemperature));

    setVal('vPower', d.power ? 'ON' : 'OFF');
    setVal('vMode', d.mode);
    setVal('vFanSpeed', d.fanSpeed);
    setVal('vRealFan', d.realFanSpeed);
    setVal('vTurboMute', ((d.fanTurbo ? 'Turbo ' : '') + (d.fanMute ? 'Mute' : '')).trim() || '—');
    setVal('vVLouver', d.vLouver);
    setVal('vHLouver', d.hLouver);
    setVal('vDefrost', d.defrost ? 'Attivo' : 'Non attivo');
    setVal('vSleep', d.sleepMode ? 'Attivo' : 'Non attivo');
    setVal('vClean', d.clean ? 'Attivo' : 'Non attivo');
    setVal('vMildew', d.mildewOn ? 'Attivo' : 'Non attivo');
    setVal('vHealth', d.health ? 'Attivo' : 'Non attivo');
    setVal('vDisplay', d.displayOn ? 'Acceso' : 'Spento');
    setVal('vPowerLimit', d.powerLimitEnabled ? (d.powerLimitValue + ' %') : 'Disattivo');
    setVal('vInverterPower', d.inverterPower + ' %');
    setVal('vCompressorType', d.isInverter ? 'Inverter' : 'Start/Stop');

    if (d.rawUnknownBytes) {
      setVal('vRawBytes', d.rawUnknownBytes.join(' '));
    }
  } catch (e) {
    console.error(e);
  }
}
// Intervallo di polling: il firmware richiede lo stato al climatizzatore
// ogni 3.5s alternando pacchetti "small"/"big" (AC_STATUS_REQUEST_MS), quindi
// un ciclo completo di tutti i valori richiede ~7s. 5s riduce il carico
// rispetto a poll piu' frequenti mantenendo una buona reattivita' percepita.
setInterval(refresh, 5000);
refresh();

// ---------------------------------------------------------------------------
// Grafico storico (Canvas nativo, nessuna libreria esterna): si carica e si
// aggiorna in sottofondo dal caricamento della pagina, a prescindere dal
// pannello <details> essere aperto o chiuso (vedi piu' sotto). Il log
// grezzo invece resta "pigro" - parte solo quando il suo pannello viene
// aperto - perche' e' uno strumento di debug piu' di nicchia e aggiornarlo
// ogni 1.5s in sottofondo sarebbe uno spreco quando nessuno lo guarda.
// ---------------------------------------------------------------------------
let chartCanvas, chartCtx;
// Dimensioni "logiche" (in pixel CSS) usate da drawHistoryChart per tutti i
// calcoli di disegno. Il buffer FISICO del canvas viene reso piu' grande
// (devicePixelRatio volte) per restare nitido su schermi Retina/high-DPI,
// ma il codice di disegno ragiona sempre in questo spazio logico 900x320:
// il CSS (width:100%; height:auto) continua a governare la dimensione
// visualizzata e resta responsivo, perche' il rapporto larghezza/altezza
// del buffer interno non cambia.
let chartWidth = 900, chartHeight = 320;

function initChart() {
  chartCanvas = document.getElementById('historyChart');
  chartCtx = chartCanvas.getContext('2d');

  const dpr = window.devicePixelRatio || 1;
  chartCanvas.width = chartWidth * dpr;
  chartCanvas.height = chartHeight * dpr;
  chartCtx.setTransform(dpr, 0, 0, dpr, 0, 0);
}

function parseHistoryCsv(text) {
  const lines = text.trim().split('\n');
  const rows = [];
  // Il CSV ha 12 colonne (vedi handleDataCsv nel firmware): secondi, 6
  // temperature (ambiente/esterna/target/compressore/batteria interna T2/
  // batteria esterna T3), potenza inverter, power, defrost, connessione,
  // modalita'. Le catturiamo tutte, non solo le temperature usate per le
  // linee del grafico: inverterPower/power/defrost/connessione/mode restano
  // disponibili sull'oggetto riga (es. per la fascia "defrost" sul grafico,
  // o per usi futuri) invece di essere scartate.
  for (let i = 1; i < lines.length; i++) {   // salta la riga di intestazione
    const c = lines[i].split(',');
    if (c.length < 12) continue;
    rows.push({
      t:          parseFloat(c[0]),
      amb:        c[1] === '' ? null : parseFloat(c[1]),
      out:        c[2] === '' ? null : parseFloat(c[2]),
      tgt:        c[3] === '' ? null : parseFloat(c[3]),
      comp:       c[4] === '' ? null : parseFloat(c[4]),
      inb:        c[5] === '' ? null : parseFloat(c[5]),   // T2 - batteria interna
      outb:       c[6] === '' ? null : parseFloat(c[6]),   // T3 - batteria esterna
      inverterPower: parseInt(c[7], 10),
      power:      c[8] === 'ON',
      defrost:    c[9] === 'ON',
      connection: c[10] === 'ON',
      mode:       c[11]
    });
  }
  return rows;
}

function drawHistoryChart(rows) {
  const w = chartWidth, h = chartHeight;
  const padL = 46, padR = 15, padT = 34, padB = 30;   // padT aumentato: la legenda ora puo' andare su 2 righe (6 serie)
  chartCtx.clearRect(0, 0, w, h);

  if (rows.length < 2) {
    chartCtx.fillStyle = '#94a3b8';
    chartCtx.font = '13px sans-serif';
    chartCtx.textAlign = 'left';
    chartCtx.fillText('Dati insufficienti per il grafico (attendere qualche minuto di registrazione)', 16, h / 2);
    return;
  }

  const series = [
    { key: 'amb',  color: '#38bdf8', label: 'Ambiente' },
    { key: 'out',  color: '#facc15', label: 'Esterna' },
    { key: 'tgt',  color: '#4ade80', label: 'Target' },
    { key: 'comp', color: '#f87171', label: 'Compressore' },
    { key: 'inb',  color: '#a78bfa', label: 'T2 - Batt. interna' },
    { key: 'outb', color: '#fb923c', label: 'T3 - Batt. esterna' }
  ];

  let minV = Infinity, maxV = -Infinity;
  rows.forEach(r => series.forEach(s => {
    const v = r[s.key];
    if (v !== null) { if (v < minV) minV = v; if (v > maxV) maxV = v; }
  }));
  if (!isFinite(minV) || !isFinite(maxV)) return;
  if (minV === maxV) { minV -= 1; maxV += 1; }
  const margin = (maxV - minV) * 0.1 || 1;
  minV -= margin; maxV += margin;

  const tMin = rows[0].t, tMax = rows[rows.length - 1].t;
  const xPos = t => padL + (w - padL - padR) * (t - tMin) / Math.max(1, tMax - tMin);
  const yPos = v => padT + (h - padT - padB) * (1 - (v - minV) / (maxV - minV));

  // Fasce semi-trasparenti nei periodi di sbrinamento (dato "defrost" del
  // CSV, prima scartato dal parser lato JS): utile per correlare a colpo
  // d'occhio i cali di temperatura con i cicli di sbrinamento del clima.
  chartCtx.fillStyle = 'rgba(56, 189, 248, 0.12)';
  let bandStart = null;
  for (let i = 0; i < rows.length; i++) {
    if (rows[i].defrost && bandStart === null) {
      bandStart = rows[i].t;
    } else if (!rows[i].defrost && bandStart !== null) {
      chartCtx.fillRect(xPos(bandStart), padT, xPos(rows[i].t) - xPos(bandStart), h - padT - padB);
      bandStart = null;
    }
  }
  if (bandStart !== null) {
    chartCtx.fillRect(xPos(bandStart), padT, xPos(tMax) - xPos(bandStart), h - padT - padB);
  }

  // griglia orizzontale + etichette asse Y
  chartCtx.strokeStyle = '#334155';
  chartCtx.fillStyle = '#94a3b8';
  chartCtx.font = '11px sans-serif';
  chartCtx.textAlign = 'right';
  const ySteps = 5;
  for (let i = 0; i <= ySteps; i++) {
    const v = minV + (maxV - minV) * i / ySteps;
    const py = yPos(v);
    chartCtx.beginPath();
    chartCtx.moveTo(padL, py);
    chartCtx.lineTo(w - padR, py);
    chartCtx.stroke();
    chartCtx.fillText(v.toFixed(1), padL - 6, py + 3);
  }

  // asse X (minuti trascorsi dall'avvio del logging)
  chartCtx.textAlign = 'center';
  const xSteps = 6;
  for (let i = 0; i <= xSteps; i++) {
    const t = tMin + (tMax - tMin) * i / xSteps;
    chartCtx.fillText(Math.round(t / 60) + 'm', xPos(t), h - padB + 16);
  }

  // linee dati (i valori null spezzano la linea, per non collegare tratti con buchi)
  series.forEach(s => {
    chartCtx.strokeStyle = s.color;
    chartCtx.lineWidth = 2;
    chartCtx.beginPath();
    let started = false;
    rows.forEach(r => {
      const v = r[s.key];
      if (v === null) { started = false; return; }
      const px = xPos(r.t), py = yPos(v);
      if (!started) { chartCtx.moveTo(px, py); started = true; }
      else chartCtx.lineTo(px, py);
    });
    chartCtx.stroke();
  });

  // legenda (con a capo automatico su una seconda riga se necessario, ora
  // che le serie sono 6 invece di 4 e potrebbero non stare tutte in una riga)
  chartCtx.textAlign = 'left';
  chartCtx.font = '11px sans-serif';
  let lx = padL, ly = 2;
  series.forEach(s => {
    const textW = chartCtx.measureText(s.label).width;
    const itemW = 14 + textW + 20;
    if (lx + itemW > w - padR && lx > padL) {
      lx = padL;
      ly += 14;
    }
    chartCtx.fillStyle = s.color;
    chartCtx.fillRect(lx, ly, 10, 10);
    chartCtx.fillStyle = '#e2e8f0';
    chartCtx.fillText(s.label, lx + 14, ly + 9);
    lx += textW + 34;
  });
}

async function refreshChart() {
  try {
    const r = await fetch('/data.csv');
    const text = await r.text();
    drawHistoryChart(parseHistoryCsv(text));
  } catch (e) {
    console.error(e);
  }
}

// Il grafico si inizializza e aggiorna in SOTTOFONDO fin dal caricamento
// della pagina, anche a pannello chiuso: consuma un po' di banda/CPU in
// piu' (un fetch di /data.csv e un ridisegno ogni 30s, sempre), ma quando
// lo apri e' gia' pronto all'istante, senza attesa. Disegnare su un canvas
// nascosto (dentro un <details> chiuso) e' del tutto valido: il browser lo
// renderizza comunque, semplicemente non e' visibile finche' non apri il
// pannello.
initChart();
refreshChart();
setInterval(refreshChart, 30000);

// Log grezzo "pigro": parte solo quando il pannello viene aperto, con un
// intervallo breve (1.5s invece di 5s) perche' qui l'utente vuole vedere i
// pacchetti scorrere quasi in tempo reale, non solo un valore aggregato
// che cambia lentamente.
async function refreshLog() {
  try {
    const r = await fetch('/api/log');
    const text = await r.text();
    document.getElementById('log').textContent = text;
  } catch (e) {
    console.error(e);
  }
}
const logDetails = document.getElementById('logDetails');
let logInterval = null;
logDetails.addEventListener('toggle', () => {
  if (logDetails.open) {
    refreshLog();
    logInterval = setInterval(refreshLog, 1500);
  } else if (logInterval) {
    clearInterval(logInterval);
    logInterval = null;
  }
});
</script>
</body>
</html>
)HTML";
