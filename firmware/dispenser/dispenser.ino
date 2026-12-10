// ============================================================================
// DISPENSER — Dispenser de Medicamentos LoRa
// Placa: Heltec WiFi LoRa 32 V3 (ESP32-S3 + SX1262)
//
// Funcao: detecta a retirada do medicamento (sensor infravermelho TCRT5000),
//         controla os horarios das doses (RTC DS1302 marca a hora; os horarios
//         vem da nuvem: Supabase -> Node-RED -> gateway -> LoRa), emite alerta
//         (buzzer + LED) e transmite os eventos via LoRa para o gateway, no
//         formato definido em doc/arquitetura/protocolo.md.
//
// Eventos enviados (campo "evt"): retirada | alerta_disparado | atraso | heartbeat
// Config recebida (via LoRa):     dispenser/<id>/config (protocolo.md 3.1)
//
// Bibliotecas necessarias (Arduino IDE -> Gerenciador de Bibliotecas):
//   - RadioLib    (radio SX1262 — testado com a versao 8.0.0)
//   - ArduinoJson (montar o JSON do evento — versao 7.x)
//   - Rtc by Makuna (RTC DS1302 — procure por "Rtc by Makuna")
//   - U8g2        (display OLED embutido)
//   - Preferences (guarda os horarios na flash — ja vem com o core ESP32)
//
// Sensor: componente TCRT5000 CRU (nao modulo) — infravermelho reflexivo, apontado
// para a TAMPA do compartimento. LED IR em serie com 220 ohm (3.3V); fototransistor
// com pull-up de 100k para 3.3V e emissor no GND; o ponto de leitura vai para um pino
// ANALOGICO (ADC). A abertura da tampa (queda da reflexao) e lida como retirada.
// ============================================================================

#include <RadioLib.h>
#include <ArduinoJson.h>
#include <ThreeWire.h>
#include <RtcDS1302.h>
#include <U8g2lib.h>
#include <Wire.h>
#include <Preferences.h>   // guarda os horarios na flash (sobrevive a desligar)

// ============================================================================
// CONFIGURACAO — ajuste conforme o seu cenario
// ============================================================================
#define DISPOSITIVO_ID    "disp-01"   // id deste dispenser (ver contrato de dados)
#define FIRMWARE_VERSAO   "1.0.0"
#define COMPARTIMENTO      1          // numero do compartimento do prototipo

// Os horarios das doses vem SEMPRE do banco (Supabase -> Node-RED -> gateway
// -> LoRa). Nao ha horario fixo no codigo. Enquanto a config nao chega (flash
// vazia na primeira vez), o dispenser fica com ZERO doses e nao dispara alerta.
#define TOLERANCIA_PADRAO     30         // minutos, usado se a dose vier sem "tol"

#define MAX_DOSES             12         // limite de doses guardadas (compartimentos x horarios)

// ============================================================================
// ACERTO DO RELOGIO (RTC DS1302) — fazer UMA vez, com a bateria instalada
// ----------------------------------------------------------------------------
// O DS1302 nao "descobre" a hora sozinho: alguem precisa acerta-lo uma vez, e
// a bateria CR2032 mantem a contagem com a placa desligada.
//
// COMO ACERTAR A HORA REAL:
//   1. Coloque a bateria CR2032 no modulo.
//   2. Descomente a linha ACERTAR_RELOGIO abaixo e ponha a data/hora REAL
//      (ano, mes, dia, hora, minuto, segundo) — horario de Brasilia.
//   3. Compile e grave. O relogio sera acertado com esse valor.
//   4. Comente a linha de novo (coloque // na frente) e grave outra vez.
//      Isso e ESSENCIAL: se deixar descomentada, a cada reinicio o relogio
//      volta para esse horario fixo, em vez de continuar contando.
//
// Com a linha comentada, o firmware so acerta o relogio automaticamente (pela
// hora de compilacao) quando a hora estiver invalida (ex.: sem bateria).
// ----------------------------------------------------------------------------
#define ACERTAR_RELOGIO   RtcDateTime(2026, 12, 9, 13, 30, 0)
// ============================================================================

// Sensor TCRT5000 CRU (componente, nao modulo): leitura ANALOGICA.
// O sensor IR e apontado para a TAMPA do compartimento (nao para o remedio).
// Montagem: coletor no ponto de leitura + pull-up de 100k para 3.3V e emissor no GND.
// Com a tampa FECHADA (refletindo IR) a tensao no GPIO fica baixa; ao ABRIR a tampa
// a reflexao some e a leitura sobe. Portanto "tampa fechada" = leitura ABAIXO do limiar,
// e a transicao fechada->aberta e interpretada como retirada do remedio.
//
// LIMIAR_IR e o valor de corte do analogRead (0..4095 no ESP32-S3); ajuste pelos
// valores crus impressos no Serial (tampa fechada vs. tampa aberta).
#define LIMIAR_IR            500

// Se a deteccao ficar invertida (acusar retirada com a tampa fechada, ou vice-versa),
// troque para "false" — inverte a comparacao com o limiar.
#define OBJETO_ABAIXO_DO_LIMIAR  true

// Intervalo do heartbeat (sinal de vida) em milissegundos.
#define HEARTBEAT_MS       (5UL * 60UL * 1000UL)   // 5 minutos

// ---- Pinos dos perifericos (GPIOs livres na Heltec V3) ----
#define PIN_SENSOR_IR 5    // TCRT5000 (coletor do fototransistor) — pino ANALOGICO (ADC1)
#define PIN_RTC_CLK   4    // DS1302 CLK (SCLK)
#define PIN_RTC_DAT   3    // DS1302 DAT (I/O)
#define PIN_RTC_RST   2    // DS1302 RST (CE)
#define PIN_BUZZER    7    // buzzer ativo
#define PIN_LED       45   // LED de alerta

// ---- Pinos do SX1262 (FIXOS na Heltec V3) ----
#define LORA_NSS   8
#define LORA_DIO1  14
#define LORA_RST   12
#define LORA_BUSY  13
#define LORA_SCK   9
#define LORA_MISO  11
#define LORA_MOSI  10

// ---- Pinos do OLED embutido (FIXOS na Heltec V3) ----
#define OLED_SDA   17
#define OLED_SCL   18
#define OLED_RST   21
#define VEXT_CTRL  36

// ---- Parametros LoRa (DEVEM ser iguais aos do gateway) ----
// RadioLib 8.x: frequencia e bandwidth sao inteiros COM UNIDADE (macros abaixo).
#define LORA_FREQ_MHZ    915
#define LORA_BW_KHZ      125
#define LORA_SF          9
#define LORA_CR          7       // coding rate 4/7 (valores validos: 5 a 8)
#define LORA_SYNC_WORD   0x34
#define LORA_POWER       22

// ============================================================================
// Objetos
// ============================================================================
SX1262 radio = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY);
ThreeWire fiosRtc(PIN_RTC_DAT, PIN_RTC_CLK, PIN_RTC_RST);  // ordem: IO, SCLK, CE
RtcDS1302<ThreeWire> rtc(fiosRtc);
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, OLED_RST, OLED_SCL, OLED_SDA);
Preferences prefs;   // armazenamento na flash (namespace "doses")

// ---- Uma dose programada (um compartimento, um horario) ----
struct Dose {
  int  comp;                 // compartimento
  int  hora;                 // 0..23
  int  minuto;               // 0..59
  int  tolerancia;           // minutos
  bool alertaDisparadoHoje;  // evita repetir o alerta do dia
  int  atrasosApitados;      // quantos apitos de atraso ja deu hoje (1 por tolerancia)
  bool tomadaHoje;           // ja retirou a dose hoje? (se sim, nao ha atraso)
};

// ---- Lista de doses (preenchida pela config que chega por LoRa) ----
Dose doses[MAX_DOSES];
int  totalDoses = 0;

// ---- Estado geral ----
bool medicamentoAntes = true;        // estado anterior do compartimento
int  ultimoDiaProcessado = -1;       // para resetar as flags a cada novo dia
unsigned long ultimoHeartbeat = 0;

// Flag setada na interrupcao quando um pacote LoRa (config) chega.
volatile bool configRecebida = false;
void ISR_recepcao() { configRecebida = true; }

// --------------------------------------------------------------------------
// OLED: mostra duas linhas.
// --------------------------------------------------------------------------
void mostrarOled(const String& l1, const String& l2) {
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(0, 12, l1.c_str());
  oled.drawStr(0, 28, l2.c_str());
  oled.sendBuffer();
}

// --------------------------------------------------------------------------
// Le o sensor IR (TCRT5000 cru) por leitura ANALOGICA e informa se a TAMPA do
// compartimento esta FECHADA. A tensao e convertida pelo pull-up de 100k;
// com a tampa fechada (refletindo IR) a leitura cai abaixo do limiar (ver #defines).
// A funcao retorna true = tampa fechada; a transicao true->false = tampa aberta
// (interpretada como retirada do remedio).
// --------------------------------------------------------------------------
bool medicamentoPresente() {
  int leitura = analogRead(PIN_SENSOR_IR);

  // Imprime o valor cru para calibrar o LIMIAR_IR no laboratorio.
  Serial.print("IR analogico: ");
  Serial.println(leitura);

  bool detectouObjeto = OBJETO_ABAIXO_DO_LIMIAR ? (leitura < LIMIAR_IR)
                                                : (leitura > LIMIAR_IR);
  return detectouObjeto;
}

// --------------------------------------------------------------------------
// Monta o timestamp ISO-8601 (YYYY-MM-DDTHH:MM:SS) a partir do RTC.
// --------------------------------------------------------------------------
String timestampAgora() {
  RtcDateTime agora = rtc.GetDateTime();
  char buf[20];
  snprintf(buf, sizeof(buf), "%04u-%02u-%02uT%02u:%02u:%02u",
           agora.Year(), agora.Month(), agora.Day(),
           agora.Hour(), agora.Minute(), agora.Second());
  return String(buf);
}

// --------------------------------------------------------------------------
// Monta o JSON do evento (conforme o contrato) e transmite por LoRa.
// Recebe o compartimento, porque agora ha varios. Depois de transmitir, volta
// ao modo de recepcao (o dispenser escuta a config entre um envio e outro).
// --------------------------------------------------------------------------
void enviarEvento(const char* tipoEvento, int comp) {
  JsonDocument doc;
  doc["id"]   = DISPOSITIVO_ID;
  doc["evt"]  = tipoEvento;
  doc["ts"]   = timestampAgora();
  doc["comp"] = comp;
  doc["fw"]   = FIRMWARE_VERSAO;

  String payload;
  serializeJson(doc, payload);

  Serial.print("Enviando LoRa: ");
  Serial.println(payload);

  int estado = radio.transmit(payload);
  if (estado == RADIOLIB_ERR_NONE) {
    Serial.println("  -> enviado com sucesso");
  } else {
    Serial.print("  -> falha no envio, codigo ");
    Serial.println(estado);
  }

  radio.startReceive();   // volta a escutar a config do gateway
}

// --------------------------------------------------------------------------
// Aciona o alerta (buzzer + LED) por alguns segundos.
// --------------------------------------------------------------------------
void acionarAlerta() {
  for (int i = 0; i < 3; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    digitalWrite(PIN_LED, HIGH);
    delay(300);
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_LED, LOW);
    delay(300);
  }
}

// --------------------------------------------------------------------------
// Inicializa o radio LoRa (SX1262 da Heltec V3).
// RadioLib 8.x: configuracao via struct ConfigLoRa_t; TCXO alimentado pelo
// DIO3 e RF switch no DIO2 (passos essenciais na Heltec V3).
// --------------------------------------------------------------------------
void iniciarLoRa() {
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);
  Serial.print("Iniciando LoRa... ");

  // RadioLib 8.x: configuracao via struct ConfigLoRa_t.
  // ATENCAO: frequency e bandwidth sao inteiros COM UNIDADE (macros abaixo).
  ConfigLoRa_t cfg;
  cfg.frequency       = RADIOLIB_UNIT_MEGA(LORA_FREQ_MHZ);  // 915 MHz
  cfg.bandwidth       = RADIOLIB_UNIT_KILO(LORA_BW_KHZ);    // 125 kHz
  cfg.spreadingFactor = LORA_SF;
  cfg.codingRate      = LORA_CR;
  cfg.syncWord        = LORA_SYNC_WORD;
  cfg.power           = LORA_POWER;

  int estado = radio.begin(cfg);
  if (estado != RADIOLIB_ERR_NONE) {
    Serial.print("FALHOU no begin(), codigo ");
    Serial.println(estado);
    mostrarOled("ERRO LoRa", "begin " + String(estado));
    while (true) { delay(1000); }
  }

  // ---- PASSO CRITICO NA HELTEC V3 ----
  // TCXO alimentado pelo DIO3 do SX1262 (RadioLib 8.x usa enum de tensao).
  estado = radio.setTCXO(Voltage1V8);
  if (estado != RADIOLIB_ERR_NONE) {
    Serial.print("Aviso: setTCXO() retornou ");
    Serial.println(estado);
  }
  // DIO2 controla o chaveamento da antena (RF switch) na Heltec V3.
  radio.setDio2AsRfSwitch(true);

  // O dispenser agora TAMBEM escuta: recebe a config (horarios) do gateway.
  // RadioLib 8.x: setIrqAction + startReceive para recepcao por interrupcao.
  radio.setIrqAction(ISR_recepcao);
  radio.startReceive();

  Serial.println("OK");
}

// --------------------------------------------------------------------------
// Carrega as doses salvas na flash (se houver). Retorna quantas carregou.
// A flash guarda o ultimo horario recebido, para o dispenser nao ficar sem
// horario quando faltar luz ou o gateway estiver fora.
// --------------------------------------------------------------------------
int carregarDosesDaFlash() {
  prefs.begin("doses", true);                 // somente leitura
  int n = prefs.getInt("n", 0);
  if (n > MAX_DOSES) n = MAX_DOSES;
  for (int i = 0; i < n; i++) {
    char chave[16];
    snprintf(chave, sizeof(chave), "d%d", i);
    // Cada dose e guardada como 4 inteiros empacotados: comp,hora,min,tol.
    uint32_t v = prefs.getUInt(chave, 0);
    doses[i].comp              = (v >> 24) & 0xFF;
    doses[i].hora              = (v >> 16) & 0xFF;
    doses[i].minuto            = (v >> 8)  & 0xFF;
    doses[i].tolerancia        =  v        & 0xFF;
    doses[i].alertaDisparadoHoje  = false;
    doses[i].atrasosApitados      = 0;
    doses[i].tomadaHoje           = false;
  }
  prefs.end();
  return n;
}

// --------------------------------------------------------------------------
// Salva a lista de doses atual na flash.
// --------------------------------------------------------------------------
void salvarDosesNaFlash() {
  prefs.begin("doses", false);                // leitura e escrita
  prefs.putInt("n", totalDoses);
  for (int i = 0; i < totalDoses; i++) {
    char chave[16];
    snprintf(chave, sizeof(chave), "d%d", i);
    uint32_t v = ((uint32_t)(doses[i].comp       & 0xFF) << 24) |
                 ((uint32_t)(doses[i].hora       & 0xFF) << 16) |
                 ((uint32_t)(doses[i].minuto     & 0xFF) << 8)  |
                  (uint32_t)(doses[i].tolerancia & 0xFF);
    prefs.putUInt(chave, v);
  }
  prefs.end();
}

// --------------------------------------------------------------------------
// Aplica uma config recebida por LoRa. O JSON segue protocolo.md 3.1:
//   {"id":"disp-01","doses":[{"comp":1,"h":8,"m":0,"tol":30}, ...]}
// So aceita se o campo "id" for o DESTE dispenser. Preenche a lista, salva
// na flash e retorna true; retorna false se nao era para este dispenser ou
// se o JSON veio invalido.
// --------------------------------------------------------------------------
bool aplicarConfig(const String& payload) {
  JsonDocument doc;
  DeserializationError erro = deserializeJson(doc, payload);
  if (erro) {
    Serial.print("Config invalida (JSON): ");
    Serial.println(erro.c_str());
    return false;
  }

  // Confere o id: so aceita a config endereçada a este dispenser.
  const char* id = doc["id"] | "";
  if (strcmp(id, DISPOSITIVO_ID) != 0) {
    Serial.print("Config para outro id (");
    Serial.print(id);
    Serial.println(") — ignorada.");
    return false;
  }

  JsonArray lista = doc["doses"].as<JsonArray>();
  if (lista.isNull()) {
    Serial.println("Config sem lista 'doses' — ignorada.");
    return false;
  }

  // Guarda as doses atuais para preservar o estado do dia (tomada/alerta/atraso)
  // quando a MESMA dose chega de novo. A config MQTT e retida e reenviada pelo
  // LoRa de tempos em tempos; sem isso, cada reenvio zerava tomadaHoje e o
  // dispenser voltava a detectar "retirada" no mesmo dia.
  Dose antigas[MAX_DOSES];
  int totalAntigas = totalDoses;
  for (int i = 0; i < totalAntigas && i < MAX_DOSES; i++) antigas[i] = doses[i];

  int n = 0;
  for (JsonObject d : lista) {
    if (n >= MAX_DOSES) break;
    doses[n].comp              = d["comp"] | COMPARTIMENTO;
    doses[n].hora              = d["h"]    | 0;
    doses[n].minuto            = d["m"]    | 0;
    doses[n].tolerancia        = d["tol"]  | TOLERANCIA_PADRAO;

    // Se essa mesma dose (comp+hora+minuto) ja existia, mantem o estado do dia.
    // So uma config com horario NOVO comeca com as flags zeradas.
    bool achou = false;
    for (int j = 0; j < totalAntigas; j++) {
      if (antigas[j].comp == doses[n].comp &&
          antigas[j].hora == doses[n].hora &&
          antigas[j].minuto == doses[n].minuto) {
        doses[n].alertaDisparadoHoje  = antigas[j].alertaDisparadoHoje;
        doses[n].atrasosApitados      = antigas[j].atrasosApitados;
        doses[n].tomadaHoje           = antigas[j].tomadaHoje;
        achou = true;
        break;
      }
    }
    if (!achou) {
      doses[n].alertaDisparadoHoje  = false;
      doses[n].atrasosApitados      = 0;
      doses[n].tomadaHoje           = false;
    }
    n++;
  }
  totalDoses = n;
  salvarDosesNaFlash();

  Serial.print("Config aplicada: ");
  Serial.print(totalDoses);
  Serial.println(" dose(s).");
  mostrarOled("Horarios OK", String(totalDoses) + " dose(s)");
  return true;
}

// --------------------------------------------------------------------------
// Le um pacote LoRa que acabou de chegar e tenta aplicar como config.
// Depois volta a escutar.
// --------------------------------------------------------------------------
void tratarConfigLoRa() {
  String payload;
  int estado = radio.readData(payload);
  if (estado == RADIOLIB_ERR_NONE) {
    Serial.print("LoRa recebido (config): ");
    Serial.println(payload);
    aplicarConfig(payload);
  } else {
    Serial.print("Erro ao ler config LoRa: ");
    Serial.println(estado);
  }
  radio.startReceive();   // volta a escutar
}

void setup() {
  Serial.begin(115200);
  delay(300);

  // PIN_SENSOR_IR e lido via analogRead (ADC) — nao precisa de pinMode.
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_LED, LOW);

  // Liga o OLED.
  pinMode(VEXT_CTRL, OUTPUT);
  digitalWrite(VEXT_CTRL, LOW);
  delay(100);
  oled.begin();
  mostrarOled("Dispenser", "Iniciando...");

  // Inicializa o RTC DS1302.
  rtc.Begin();
  // O DS1302 precisa estar com escrita habilitada e rodando ANTES de acertar.
  if (rtc.GetIsWriteProtected()) rtc.SetIsWriteProtected(false);
  if (!rtc.GetIsRunning())       rtc.SetIsRunning(true);

#ifdef ACERTAR_RELOGIO
  // Modo de acerto manual: grava a data/hora REAL definida no #define do topo.
  // Lembre de comentar o #define e regravar depois, senao o relogio reseta
  // para este horario a cada boot.
  Serial.println("ACERTANDO o relogio com a data/hora manual definida no codigo.");
  rtc.SetDateTime(ACERTAR_RELOGIO);
#else
  if (!rtc.IsDateTimeValid()) {
    // Hora invalida (primeira vez ou sem bateria no RTC): ajusta pela
    // data/hora da compilacao. Para a hora REAL, use o #define ACERTAR_RELOGIO.
    Serial.println("RTC sem hora valida — ajustando pela hora de compilacao.");
    rtc.SetDateTime(RtcDateTime(__DATE__, __TIME__));
  }
#endif

  iniciarLoRa();

  // Carrega os horarios salvos na flash. Se nunca recebeu config, fica com
  // zero doses e espera a config do banco chegar por LoRa.
  totalDoses = carregarDosesDaFlash();
  if (totalDoses == 0) {
    Serial.println("Flash sem horarios — aguardando config do banco por LoRa.");
    mostrarOled("Sem horarios", "aguardando banco");
  } else {
    Serial.print("Horarios carregados da flash: ");
    Serial.println(totalDoses);
  }

  // Estado inicial do compartimento.
  medicamentoAntes = medicamentoPresente();

  mostrarOled("Dispenser OK", "Monitorando");
  enviarEvento("heartbeat", COMPARTIMENTO);   // avisa que esta online
  ultimoHeartbeat = millis();
}

void loop() {
  // ---- 0) Config nova chegou por LoRa? aplica antes de tudo ----
  if (configRecebida) {
    configRecebida = false;
    tratarConfigLoRa();
  }

  RtcDateTime agora = rtc.GetDateTime();
  int minutoAgora = agora.Hour() * 60 + agora.Minute();

  // Reseta as flags diarias de TODAS as doses quando o dia muda.
  if (agora.Day() != ultimoDiaProcessado) {
    ultimoDiaProcessado = agora.Day();
    for (int i = 0; i < totalDoses; i++) {
      doses[i].alertaDisparadoHoje  = false;
      doses[i].atrasosApitados      = 0;
      doses[i].tomadaHoje           = false;
    }
  }

  // ---- 1) Detecta a abertura da tampa (= retirada do remedio) ----
  // Prototipo: um sensor. Reporta a retirada no compartimento da 1a dose.
  // presenteAgora = true -> tampa fechada; false -> tampa aberta.
  bool presenteAgora = medicamentoPresente();
  if (medicamentoAntes && !presenteAgora) {
    int comp = (totalDoses > 0) ? doses[0].comp : COMPARTIMENTO;

    // So conta como retirada se a dose desse compartimento AINDA nao foi tomada
    // hoje. Assim, fechar a tampa e abrir de novo nao gera uma segunda retirada.
    bool jaTomada = false;
    for (int i = 0; i < totalDoses; i++) {
      if (doses[i].comp == comp && doses[i].tomadaHoje) jaTomada = true;
    }

    if (!jaTomada) {
      Serial.println("Retirada detectada!");
      mostrarOled("Retirada!", timestampAgora());
      enviarEvento("retirada", comp);
      // Marca como tomada a(s) dose(s) desse compartimento: sem atraso e sem
      // nova retirada depois disso (ate o reset diario).
      for (int i = 0; i < totalDoses; i++) {
        if (doses[i].comp == comp) doses[i].tomadaHoje = true;
      }
    } else {
      Serial.println("Tampa aberta de novo, mas a dose ja foi tomada hoje — ignorado.");
    }
  }
  medicamentoAntes = presenteAgora;

  // ---- 2 e 3) Varre cada dose: alerta no horario e atraso apos a tolerancia ----
  for (int i = 0; i < totalDoses; i++) {
    int minutoDose = doses[i].hora * 60 + doses[i].minuto;

    // 2) Alerta no horario da dose — so se a dose ainda NAO foi tomada.
    //    Se a pessoa ja retirou o remedio antes da hora, nao faz sentido
    //    acionar o buzzer/LED no horario.
    if (!doses[i].alertaDisparadoHoje && !doses[i].tomadaHoje &&
        agora.Hour() == doses[i].hora && agora.Minute() == doses[i].minuto) {
      Serial.print("Horario da dose (comp ");
      Serial.print(doses[i].comp);
      Serial.println(") — acionando alerta.");
      mostrarOled("Hora da dose!", "Comp " + String(doses[i].comp));
      enviarEvento("alerta_disparado", doses[i].comp);
      acionarAlerta();
      doses[i].alertaDisparadoHoje = true;
    }

    // 3) Atraso: apita UMA vez a cada periodo de tolerancia vencido, enquanto o
    //    remedio ainda esta la E a dose NAO foi tomada. Ex.: dose 08:05, tol 30 ->
    //    apita 08:35, 09:05, 09:35... e para quando a pessoa retira (tomadaHoje).
    if (doses[i].alertaDisparadoHoje && !doses[i].tomadaHoje &&
        presenteAgora && doses[i].tolerancia > 0) {
      int minutosDeAtraso = minutoAgora - minutoDose;
      // Quantos periodos de tolerancia ja venceram (1 = passou 1x a tolerancia).
      int periodosVencidos = minutosDeAtraso / doses[i].tolerancia;
      if (periodosVencidos > doses[i].atrasosApitados) {
        Serial.print("Dose em atraso (comp ");
        Serial.print(doses[i].comp);
        Serial.print(") — apito ");
        Serial.println(periodosVencidos);
        mostrarOled("ATRASO", "Comp " + String(doses[i].comp));
        enviarEvento("atraso", doses[i].comp);
        acionarAlerta();
        doses[i].atrasosApitados = periodosVencidos;
      }
    }
  }

  // ---- 4) Heartbeat periodico ----
  if (millis() - ultimoHeartbeat >= HEARTBEAT_MS) {
    enviarEvento("heartbeat", COMPARTIMENTO);
    ultimoHeartbeat = millis();
  }

  delay(200);   // ritmo de amostragem do sensor
}
