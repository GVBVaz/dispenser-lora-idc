# Dispenser de Medicamentos LoRa — Internet das Coisas (UNIFESP)

Projeto final da disciplina de Internet das Coisas do ICT/UNIFESP. O sistema é um
**dispenser de medicamentos** que monitora a adesão ao tratamento: um sensor IR detecta
a **abertura da tampa** do compartimento (indicando que o remédio foi pego), o
dispositivo alerta nos horários das doses e envia os eventos por
rádio **LoRa** até um **gateway**, que publica em um **broker MQTT**. Na nuvem, um fluxo
**Node-RED** exibe um **dashboard** para o cuidador e grava o histórico em um banco
**PostgreSQL**.

```
Dispenser → LoRa → Gateway → MQTT → Node-RED → PostgreSQL
```

## 👥 Integrantes do Grupo
* **Gabriel Vaz Baruel** — 176.323 — Circuito, firmware e PCI
* **Luiza Dugois Silva Alves** — 177.115 — LoRa, MQTT e sincronismo
* **Robert Angelo de Souza Santos** — 163.984 — Banco de dados e dashboard

## 🧩 Tecnologias
- **Hardware:** 2x Heltec WiFi LoRa 32 V3 (ESP32-S3 + SX1262), sensor IR TCRT5000, RTC DS1302, buzzer e LED.
- **Firmware:** C/C++ no **Arduino IDE** (RadioLib, PubSubClient, ArduinoJson, U8g2, Rtc by Makuna).
- **Comunicação:** LoRa 915 MHz entre dispenser e gateway; MQTT (Mosquitto) do gateway à nuvem.
- **Nuvem:** Node-RED (fluxos + dashboard) e PostgreSQL hospedado no Supabase.
- **PCI:** projetada no KiCad, face única, fabricada por corrosão química.

## 📁 Estrutura do Repositório
* `firmware/dispenser/` — firmware do nó dispenser (lê o sensor IR e o RTC, alerta e transmite por LoRa).
* `firmware/gateway/` — firmware do nó gateway (recebe LoRa, conecta Wi-Fi e publica em MQTT).
* `firmware/README.md` — guia de instalação, ligações e testes do firmware.
* `hardware/pcb/` — projeto da PCI no KiCad (esquemático, layout, Gerbers e PDF de fabricação).
* `hardware/3d_model/` — reservado para o encapsulamento 3D (próximos passos; ainda não implementado).
* `cloud/nodered/` — fluxo Node-RED de configuração das doses (`fluxo_config_doses.json`).
* `doc/` — documentação do projeto:
  * `doc/requisitos/` — levantamento de requisitos (planilha + markdown).
  * `doc/arquitetura/protocolo.md` — contrato de dados (payload LoRa + tópicos MQTT).
  * `doc/banco/esquema_banco.sql` — esquema do banco PostgreSQL.
  * `doc/node-red/flows.json` — fluxo principal do Node-RED (dashboard + gravação no banco).
  * `doc/plano_de_projeto.md` — planejamento e registro de decisões.

## 🚀 Como Executar

### Firmware (dispenser e gateway)
1. Instale o **Arduino IDE** e o suporte à placa **Heltec WiFi LoRa 32 (V3)**.
2. Instale as bibliotecas e siga as ligações e testes descritos em
   [`firmware/README.md`](firmware/README.md).
3. No gateway, crie o `config.h` a partir de `config.exemplo.h` (Wi-Fi + broker MQTT).

### Nuvem (Node-RED)
1. Importe `doc/node-red/flows.json` na sua instância do Node-RED.
2. Configure o broker MQTT e a conexão com o banco PostgreSQL (Supabase), com as
   credenciais em variáveis de ambiente.
3. Aplique o esquema `doc/banco/esquema_banco.sql` no banco.

## 📊 Estado do projeto
Dos 14 requisitos levantados, **9 foram implementados**: detecção da retirada, alerta
sonoro/visual, data e hora da retirada, dose em atraso, eventos por LoRa, publicação em
MQTT, dashboard do dia, histórico em banco e versionamento em Git. Os demais (BLE,
encapsulamento, bateria recarregável, proteção elétrica e OTA) ficam como próximos passos.
