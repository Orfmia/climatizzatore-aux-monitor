# Monitor per climatizzatori AUX con ESP32

Uno strumento diagnostico che si collega alla porta USB (in realtà una seriale) del climatizzatore e mostra sullo smartphone temperature e stato di funzionamento. **Legge soltanto**: non invia comandi di accensione o regolazione. Non richiede Internet né Home Assistant.

> *English: standalone ESP32 monitor for AUX-based air conditioners. It creates its own WiFi network and shows live sensor data in the browser. Read-only.*

<img src="immagini/dashboard.png" width="300" alt="Schermata principale"> <img src="immagini/prototipo.jpg" width="220" alt="Prototipo">

![Grafico storico](immagini/grafico.png)

## ⚠️ Attenzione
- La porta USB del climatizzatore **non è una vera USB**: ha fino a +16 V. Non collegare chiavette o altri dispositivi USB.
- I segnali sono a 5 V e l'ESP32 lavora a 3,3 V: serve un traslatore di livello.
- Intervieni a tuo rischio; l'uso può invalidare la garanzia.

## Materiale
- Scheda ESP32 (DevKit V1)
- Convertitore step-down da 12–16 V a 5 V
- Traslatore di livello 5 V / 3,3 V
- Connettore USB (usato solo come connettore fisico)

## Collegamenti
| Pin del connettore | Funzione | Collegare a |
|---|---|---|
| 1 | Alimentazione +12…16 V | Ingresso step-down (uscita 5 V → VIN dell'ESP32) |
| 2 | TX del climatizzatore | GPIO16 (RX2), tramite traslatore |
| 3 | RX del climatizzatore | GPIO17 (TX2), tramite traslatore |
| 4 | Massa | GND |

## Installazione
1. Scarica il progetto (pulsante **Code → Download ZIP**) e scompattalo.
2. Installa l'IDE Arduino e il supporto per le schede ESP32.
3. Apri `ClimatizzatoreAUX_023/ClimatizzatoreAUX_023.ino` (`webpage.h` deve restare nella stessa cartella).
4. Seleziona la tua scheda e carica lo sketch.

## Uso
1. Collega il dispositivo al posto della chiavetta WiFi originale, preferibilmente a climatizzatore spento.
2. Accendi il climatizzatore.
3. Collegati alla rete WiFi `AUX-AC-Monitor`, password `` / nessuna.
4. Apri il browser su `http://192.168.4.1`.

La pagina mostra i dati in tempo reale, il grafico storico (un campione al minuto, 24 ore, scaricabile in CSV) e la diagnostica con i pacchetti grezzi. Lo storico è in RAM: si perde togliendo l'alimentazione. Alcuni byte del protocollo non sono ancora decodificati.

## Documentazione
- [Presentazione illustrata (PDF)](docs/Condizionatore.pdf)
- [Condizionatori compatibili](docs/COMPATIBILITA.md)

## Crediti e licenza
Reimplementazione di Bepi Mian © 2026, basata sullo studio del protocollo di [esphome_aux_ac_component](https://github.com/GrKoR/esphome_aux_ac_component) di GrKoR (GPL-3.0). Questo progetto è distribuito con licenza **GNU General Public License v3.0 (GPL-3.0)** – vedi il file [LICENSE](https://github.com/Orfmia/ESP32-EnergyLogger/blob/main/LICENSE) o il testo ufficiale su [gnu.org](https://www.gnu.org/licenses/gpl-3.0.html).  

Alcune immagini nella presentazione appartengono ai rispettivi autori (tra cui [RandomNerdTutorials](https://randomnerdtutorials.com) e [mischianti.org](https://www.mischianti.org)) e non sono coperte dalla licenza del progetto.
