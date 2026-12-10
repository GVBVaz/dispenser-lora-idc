# Levantamento de Requisitos — Dispenser de Medicamentos LoRa

Documento de levantamento formal de requisitos do projeto final da disciplina de
**Internet das Coisas** (ICT/UNIFESP). Este é um dos itens **obrigatórios** da entrega.

## 1. Visão geral do sistema

O sistema é um **dispenser de medicamentos monitorado** que detecta a retirada do
remédio, alerta o paciente nos horários das doses e envia a telemetria por rádio
**LoRa** até um **gateway**, que publica os eventos em um **broker MQTT**. Na nuvem, um
fluxo **Node-RED** consome os tópicos, exibe o status em um **dashboard** para cuidadores
e persiste o histórico em um banco **PostgreSQL**.

```
Nó Dispenser (ESP32 + SX1262)  --LoRa 915 MHz-->  Gateway (ESP32 + Wi-Fi)
                                                        |
                                                        v  MQTT
                                                  Broker MQTT
                                                        |
                                                        v
                                             Node-RED (dashboard + banco)
                                                        |
                                                        v
                                                   PostgreSQL
```

## 2. Decisões de projeto adotadas

| Aspecto | Decisão |
|---|---|
| Rádio LoRa | **SX1262** (Heltec WiFi LoRa 32 V3) em **915 MHz** |
| Sensor de retirada | **Infravermelho TCRT5000** (cru, analógico no GPIO 5) detectando a **abertura da tampa** do compartimento |
| Compartimentos | **1** no protótipo (arquitetura escalável para N) |
| Alerta de dose | **Buzzer + LED** |
| Relógio de tempo real | **DS1302** para timestamp confiável |
| Alimentação (dispenser) | **USB** no protótipo (bateria recarregável fica nos próximos passos) |
| Gateway | Heltec V3 (ESP32-S3 + SX1262 + Wi-Fi), alimentado por USB |
| Sincronismo de horários | **da nuvem para o dispositivo** via LoRa (tópico `config`) |

> Nota: o levantamento inicial previa sensor ultrassônico, alimentação por bateria
> 18650 e configuração por BLE. Ao longo do desenvolvimento, o sensor foi trocado pelo
> **TCRT5000** (melhor leitura), a alimentação do protótipo ficou em **USB**, e os
> horários passaram a ser sincronizados pela nuvem. BLE, bateria e proteção elétrica
> permanecem como próximos passos.

## 3. Legenda das categorias

- **Funcional** — comportamento que o sistema deve apresentar.
- **Comunicação** — relativo à troca de dados (LoRa, MQTT).
- **Dimensional** — relativo a tamanho/encaixe físico (PCI, encapsulamento).
- **Segurança** — proteção elétrica e integridade do circuito.
- **Energia / Não Funcional** — consumo e autonomia.
- **Processo** — relativo ao desenvolvimento (versionamento).

## 4. Requisitos

Legenda de IDs: **RF** = Requisito Funcional · **RNF** = Requisito Não Funcional.

| ID | Requisito | Categoria | Autor(a) | Status |
|---|---|---|---|---|
| RF-01 | Detectar a retirada do medicamento (abertura da tampa) | Funcional | Gabriel | ✅ Implementado |
| RF-02 | Emitir alerta sonoro e visual no horário da dose | Funcional | Luiza | ✅ Implementado |
| RF-03 | Registrar data e horário de cada retirada | Funcional | Robert | ✅ Implementado |
| RF-04 | Classificar dose como "em atraso" fora da janela | Funcional | Robert | ✅ Implementado |
| RF-05 | Transmitir eventos por LoRa até o gateway | Comunicação | Gabriel | ✅ Implementado |
| RF-06 | Publicar eventos recebidos em broker MQTT | Comunicação | Luiza | ✅ Implementado |
| RF-07 | Exibir status diário em dashboard | Funcional | Luiza | ✅ Implementado |
| RF-08 | Sincronizar horários das doses da nuvem para o dispositivo | Funcional | Luiza | ✅ Implementado |
| RF-09 | Armazenar histórico em banco relacional (PostgreSQL/Supabase) | Funcional | Robert | ✅ Implementado |
| RNF-01 | Versionamento do código em Git | Processo | Robert | ✅ Implementado |
| RNF-02 | Projetar e confeccionar a PCI | Dimensional | Gabriel | ✅ Implementado |
| RF-10 | Permitir configuração inicial via BLE | Funcional | Gabriel | 🔲 Próximos passos |
| RNF-03 | Operar por bateria recarregável | Energia | Robert | 🔲 Próximos passos |
| RNF-04 | Proteção contra inversão de polaridade/sobrecorrente | Segurança | Gabriel | 🔲 Próximos passos |
| RNF-05 | Atualização remota de firmware (OTA) | Não Funcional | Gabriel | 🔲 Próximos passos |
| RNF-06 | Encapsulamento impresso em 3D | Dimensional | Gabriel | 🔲 Próximos passos |

A tabela completa — com **Razão**, **Especificação Técnica**, **Requisito de
Desempenho**, **Rotina de Teste** e **Critério de Aceitação** de cada requisito — está
na planilha (.xlsx).

> **Nota de implementação do RF-01:** a "retirada" é detectada pela **abertura da tampa**
> do compartimento (sensor IR TCRT5000 apontado para a tampa), e não pela presença do
> comprimido — um comprimido é pequeno demais para o sensor distinguir de forma
> confiável. Tampa fechada = leitura baixa; abrir a tampa = leitura sobe e dispara o
> evento `retirada`.

## 5. Rastreabilidade com a pontuação da disciplina

| Item da entrega | Requisitos relacionados |
|---|---|
| Validação de circuito (1 pt) | RF-01, RF-02, RF-03 |
| Etapa de nuvem com MQTT (2 pts) | RF-06, RF-07, RF-08 |
| Projeto e confecção da PCI (3 pts) | RNF-02 |
| Comunicação LoRa (obrigatório) | RF-05, RF-06 |
| Documentação (1 pt) | este documento + planilha |
| Versionamento (obrigatório) | RNF-01 |
| **Extra** — banco de dados | RF-09 |
| **Extra** — OTA | RNF-05 *(próximos passos)* |
| **Extra** — encapsulamento 3D | RNF-06 *(próximos passos)* |

## 6. Resumo do estado de entrega

- **11 requisitos implementados** (RF-01 a RF-09, RNF-01 e RNF-02) e validados no
  protótipo e na apresentação.
- **5 requisitos nos próximos passos** (RF-10/BLE, RNF-03/bateria, RNF-04/proteção
  elétrica, RNF-05/OTA e RNF-06/encapsulamento 3D).

> **Nota sobre mudanças em relação ao levantamento inicial:** o sensor ultrassônico deu
> lugar ao **TCRT5000 IR** (detecção pela abertura da tampa); a alimentação do protótipo
> ficou em **USB**; e surgiu o **sincronismo de horários pela nuvem** (RF-08). Os valores
> de desempenho que não se aplicaram ao protótipo (ex.: alcance de 1 km, autonomia de
> 24 h) foram ajustados ou movidos para os próximos passos.
