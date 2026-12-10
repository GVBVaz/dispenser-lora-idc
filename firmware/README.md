# Firmware — Dispenser de Medicamentos LoRa

Firmware dos dois nós do sistema, para a placa **Heltec WiFi LoRa 32 V3**
(ESP32-S3 + SX1262), desenvolvido no **Arduino IDE**.

- `dispenser/dispenser.ino` — nó do compartimento: detecta a **abertura da tampa**,
  controla o horário das doses, emite alerta e **transmite** os eventos por LoRa.
- `gateway/gateway.ino` — nó concentrador: **recebe** os eventos por LoRa e os
  **publica** em um broker MQTT.

> Ambos seguem o contrato de dados em [`../doc/arquitetura/protocolo.md`](../doc/arquitetura/protocolo.md).

---

## 1. Preparar o Arduino IDE (fazer uma vez)

### 1.1. Instalar o suporte à placa Heltec V3 (ESP32-S3)

1. Abra **Arquivo → Preferências**.
2. No campo **"URLs Adicionais para Gerenciadores de Placas"**, adicione:
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. Abra **Ferramentas → Placa → Gerenciador de Placas**, procure por **esp32**
   (da Espressif) e instale.
4. Em **Ferramentas → Placa → ESP32**, selecione **Heltec WiFi LoRa 32(V3)**.
   (Se não aparecer com esse nome exato, use **ESP32S3 Dev Module**.)

### 1.2. Instalar as bibliotecas

Em **Ferramentas → Gerenciar Bibliotecas**, instale:

| Biblioteca | Versão testada | Para quê | Usada em |
|---|---|---|---|
| **RadioLib** | 8.0.0 | rádio LoRa SX1262 | dispenser + gateway |
| **ArduinoJson** | 7.x | montar/ler o JSON do evento | dispenser + gateway |
| **U8g2** | 2.36.x | display OLED embutido | dispenser + gateway |
| **Rtc by Makuna** | 2.5.x | RTC DS1302 | dispenser |
| **PubSubClient** | 2.8 | cliente MQTT | gateway |

> O sensor infravermelho **TCRT5000 (componente cru)** não requer biblioteca — é lido
> por `analogRead` (leitura analógica do fototransistor).

### 1.3. Configuração ao gravar (Ferramentas)

- **Placa:** Heltec WiFi LoRa 32(V3)
- **Upload Speed:** 921600 (se der erro de upload, baixe para 115200)
- **USB CDC On Boot:** Enabled *(importante para ver o Monitor Serial)*
- **Porta:** a COM/tty que aparecer ao conectar a placa via USB

---

## 2. Ligações de hardware (apenas no nó DISPENSER)

O **gateway não precisa de ligação nenhuma** — ele só usa o rádio e o OLED, que já
são internos da Heltec V3. Basta alimentá-lo por USB.

No **dispenser**, ligamos o sensor infravermelho, o RTC e o alerta. O rádio e o OLED
já são internos (não precisam de fios).

> **Sensor:** usamos o **componente TCRT5000 cru** (não o módulo com potenciômetro).
> O LED IR fica em série com um resistor de **220 Ω**; o fototransistor tem um pull-up
> de **100 kΩ** para 3,3 V, e o ponto de leitura vai para um pino **analógico (ADC)**.
>
> **O que o sensor detecta:** ele é apontado para a **tampa do compartimento**, não para
> o remédio (um comprimido é pequeno demais para dar variação de reflexão confiável).
> Com a tampa **fechada**, a reflexão IR é alta e a leitura fica baixa; ao **abrir a
> tampa** para pegar o remédio, a reflexão some e a leitura sobe. A **retirada** é
> inferida pela abertura da tampa. (Na bancada simulamos a tampa com o dedo: dedo em
> cima = fechado; tirar o dedo = tampa aberta.)

### 2.1. Tabela de ligações

| Componente | Pino do componente | GPIO na Heltec V3 | Observação |
|---|---|---|---|
| TCRT5000 — LED IR (ânodo) | A | via R1 = 220 Ω para **3V3** | emissor IR |
| TCRT5000 — LED IR (cátodo) | C | GND | — |
| TCRT5000 — fototransistor (coletor) | C | GPIO **5** | leitura **analógica**; pull-up de 100 kΩ para 3V3 |
| TCRT5000 — fototransistor (emissor) | E | GND | — |
| DS1302 | VCC | 3V3 | — |
| DS1302 | GND | GND | — |
| DS1302 | CLK | GPIO **4** | — |
| DS1302 | DAT | GPIO **3** | — |
| DS1302 | RST (CE) | GPIO **2** | — |
| Buzzer (+) | — | GPIO **7** | buzzer ativo; (−) no GND |
| LED (ânodo) | — | GPIO **45** | em série com resistor de 220 Ω ao GND |

> **Calibração do sensor:** o valor lido pelo `analogRead` varia conforme a reflexão IR
> da **tampa**. Com a tampa fechada (refletindo) a leitura fica baixa; com a tampa
> aberta ela sobe. Ajuste o `#define LIMIAR_IR` no `dispenser.ino` para um valor no meio
> dos dois (na protoboard medimos ~2100 com a tampa aberta e ~50 com a tampa fechada).
> Se a detecção ficar invertida, troque `#define OBJETO_ABAIXO_DO_LIMIAR true` para `false`.

### 2.2. Diagrama geral de ligação (dispenser)

```
            Heltec V3 (dispenser)
          +-----------------------+
  3V3 ----| 3V3           GPIO 5  |<--- coletor do fototransistor (TCRT5000)
          |                       |      + pull-up de 100k para 3V3 (leitura analogica)
  GND ----| GND           GPIO 4  |---- CLK (DS1302)
          |               GPIO 3  |<--> DAT (DS1302)
          |               GPIO 2  |---- RST (DS1302)
          |               GPIO 7  |---- Buzzer (+)
          |               GPIO 45 |---- LED (+ resistor 220R)
          |  [SX1262 e OLED internos — sem fios]  |
          +-----------------------+

  LED IR do TCRT5000:  3V3 --[220R]-- (A) LED (C) -- GND
```

> **Antena:** antes de ligar qualquer placa Heltec V3, **conecte a antena LoRa**.
> Transmitir sem antena pode danificar o rádio.

---

## 3. Antes de gravar

- **Gateway:** copie `gateway/config.exemplo.h` para `gateway/config.h` e preencha
  Wi-Fi e broker MQTT. (O `config.h` não vai para o Git — tem senha.)
  - Para teste rápido, pode usar o broker público `broker.hivemq.com`, porta `1883`.
- **Dispenser:** confira no topo do `dispenser.ino` o `DISPOSITIVO_ID`, o `LIMIAR_IR`
  (calibração do sensor) e, se for acertar o relógio, o `ACERTAR_RELOGIO`.
  - Os horários das doses chegam da nuvem via LoRa (ver `../doc/arquitetura/protocolo.md`,
    tópico `config`), então normalmente não ficam fixos no código.
- **Os dois lados devem ter os MESMOS parâmetros LoRa** (frequência, SF, BW, CR,
  sync word). Já estão iguais nos dois sketches — não altere um sem o outro.

---

## 4. Passo a passo de teste no laboratório (incremental)

Teste **uma coisa de cada vez**. Não tente montar tudo de uma vez — é muito mais
difícil achar o erro depois.

### Etapa A — Só o rádio LoRa (duas placas, sem nada ligado)

Objetivo: confirmar que as duas Heltec V3 conversam por LoRa.

1. Grave `gateway.ino` na **placa A** (com `config.h` preenchido) e abra o Monitor
   Serial (115200). Confira: "LoRa OK", "Wi-Fi OK", "MQTT OK".
2. Grave `dispenser.ino` na **placa B**. No boot ele envia um `heartbeat`.
3. **No Monitor Serial do gateway** deve aparecer `LoRa recebido: {"id":"disp-01",...}`
   com o RSSI/SNR.
4. ✓ Se o gateway mostrar o JSON recebido, o LoRa está funcionando.

> Dica: para forçar envios, você pode reiniciar o dispenser (botão RST) — a cada boot
> ele manda um heartbeat.

### Etapa B — Sensor infravermelho TCRT5000 (no dispenser)

Objetivo: confirmar a detecção da **abertura da tampa** do compartimento.

1. Monte o TCRT5000 conforme a seção 2 (LED IR via 220 Ω; fototransistor com pull-up
   de 100 kΩ; leitura no GPIO 5). Aponte o sensor para onde ficará a tampa.
2. Grave o `dispenser.ino` e abra o Monitor Serial. Ele imprime o valor cru do sensor
   (`IR analogico: <valor>`) para você calibrar.
3. Com a **tampa fechada** (ou o dedo cobrindo o sensor) anote o valor; com a **tampa
   aberta** (dedo removido) anote o outro. Ajuste o `LIMIAR_IR` para um valor no meio dos dois.
4. **Abra a tampa** (remova o dedo): deve aparecer `Retirada detectada!` e o evento ser enviado.
5. ✓ Se a detecção estiver invertida, troque `OBJETO_ABAIXO_DO_LIMIAR` para `false`.

### Etapa C — RTC DS1302 (no dispenser)

1. Monte o DS1302 conforme a seção 2 (lembre da bateria CR2032).
2. Para acertar a hora real, use o `#define ACERTAR_RELOGIO` (grave uma vez com a
   data/hora certa, depois comente a linha e regrave).
3. Confira no OLED/Serial se o timestamp dos eventos está correto.
4. ✓ Desligue e religue a placa: a hora deve se manter (prova de que o RTC guarda).

### Etapa D — Alerta e lógica de dose

1. Cadastre uma dose na nuvem (ou ajuste os horários de teste) para 1–2 minutos à frente.
2. Aguarde o horário: o buzzer + LED devem acionar e um evento `alerta_disparado`
   deve ser enviado.
3. **Não** retire o medicamento e aguarde a janela de tolerância: deve surgir
   um evento `atraso`.
4. ✓ Reponha os valores reais depois do teste.

### Etapa E — Ponta a ponta até o MQTT

1. Com gateway + dispenser funcionando, assine o broker em outro computador:
   ```bash
   mosquitto_sub -h broker.hivemq.com -t 'dispenser/+/evento' -v
   ```
2. Gere eventos no dispenser (retirada, alerta).
3. ✓ As mensagens JSON devem aparecer no `mosquitto_sub`. A partir daqui, a frente
   de **nuvem (Node-RED)** já consegue consumir os dados.

---

## 5. Problemas comuns

| Sintoma | Causa provável | Solução |
|---|---|---|
| Monitor Serial vazio | USB CDC desabilitado | Ligue **USB CDC On Boot: Enabled** e regrave |
| "ERRO LoRa" no OLED | parâmetros ou SPI | confira que os dois lados têm os mesmos parâmetros |
| Gateway não recebe nada | sync word / antena | confirme antena conectada e `LORA_SYNC_WORD` igual |
| `IR analogico` sempre 0 | pino sem leitura / ligação | confirme leitura analógica no GPIO 5 e a junção do pull-up |
| Detecção invertida | polaridade da leitura | troque `OBJETO_ABAIXO_DO_LIMIAR` para `false` |
| Leitura não muda ao abrir/fechar a tampa | pull-up / distância | aproxime o sensor da tampa (1–8 mm) e confira o pull-up de 100 kΩ |
| Placa reinicia ao transmitir | antena ausente / fonte fraca | conecte a antena; use fonte USB boa |
| Hora do RTC errada/zerada | bateria do DS1302 | troque a bateria (CR2032); reacerte com `ACERTAR_RELOGIO` |

---

## 6. Relação com a pontuação

- **Comunicação LoRa (obrigatório):** Etapas A e E.
- **Validação de circuito (1 pt):** Etapas B, C, D (sensor, RTC, alerta).
- **Etapa de nuvem com MQTT (2 pts):** Etapa E alimenta o Node-RED.
- **Extra — banco de dados:** histórico gravado no PostgreSQL via Node-RED.
