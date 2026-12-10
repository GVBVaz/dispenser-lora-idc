# Contrato de Dados — Protocolo LoRa e Tópicos MQTT

Este documento define o **contrato de dados** do projeto: o formato das mensagens
trafegadas por LoRa, a árvore de tópicos MQTT e os campos persistidos no banco. É a
referência única para as três frentes do projeto (firmware, nuvem e banco) — todas
devem seguir exatamente o que está aqui descrito para que a integração funcione.

> **Regra de ouro:** se o formato precisar mudar, muda-se **este documento primeiro** e
> as três frentes se ajustam a ele. Ninguém inventa campos por conta própria.

## 1. Fluxo de ponta a ponta

```
Nó Dispenser                Gateway                 Broker MQTT        Node-RED
(ESP32 + SX1262)            (ESP32 + Wi-Fi)                            (nuvem)
      |                          |                        |                |
      |  pacote LoRa (JSON)      |                        |                |
      |------------------------->|                        |                |
      |                          |  publish MQTT          |                |
      |                          |----------------------->|   subscribe    |
      |                          |                        |--------------->|
      |                          |                        |         grava no banco
      |                          |                        |         atualiza dashboard
```

## 2. Payload LoRa (dispenser → gateway)

O nó dispenser transmite cada evento como um **JSON compacto** (chaves curtas para
economizar bytes no ar, já que o LoRa tem payload limitado). Exemplo:

```json
{"id":"disp-01","evt":"retirada","ts":"2026-11-02T08:15:00","comp":1,"fw":"1.0.0"}
```

### Campos

| Campo | Tipo | Obrigatório | Descrição |
|---|---|---|---|
| `id` | string | sim | Identificador único do dispenser (ex.: `disp-01`). |
| `evt` | string | sim | Tipo do evento (ver tabela abaixo). |
| `ts` | string | sim | Timestamp ISO-8601 local lido do RTC (`YYYY-MM-DDTHH:MM:SS`). |
| `comp` | inteiro | sim | Número do compartimento (1 no protótipo; preparado para N). |
| `fw` | string | não | Versão do firmware (útil para o desafio de OTA). |

### Tipos de evento (`evt`)

| Valor | Quando é enviado |
|---|---|
| `retirada` | A tampa do compartimento foi aberta (o sensor IR detecta a abertura, indicando que o remédio foi pego). |
| `alerta_disparado` | O alerta de dose (buzzer + LED) foi acionado no horário programado. |
| `atraso` | A dose não foi retirada dentro da janela de tolerância. |
| `heartbeat` | Sinal de vida periódico (confirma que o dispositivo está operante). |

> **Nota de implementação (firmware):** manter as chaves curtas (`id`, `evt`, `ts`,
> `comp`) e evitar espaços no JSON reduz o tamanho do pacote LoRa. O payload de exemplo
> acima tem ~70 bytes, bem dentro do limite típico do SX1262.

## 3. Árvore de tópicos MQTT (gateway → broker)

O gateway publica cada evento recebido reencaminhando o mesmo JSON do payload LoRa.

| Tópico | Retido? | Payload | Descrição |
|---|---|---|---|
| `dispenser/<id>/evento` | não | JSON do evento (seção 2) | Um por evento recebido via LoRa. |
| `dispenser/<id>/status` | **sim** | `{"online":true,"ts":"..."}` | Presença do dispositivo (online/offline). |
| `dispenser/<id>/config` | **sim** | JSON de configuração (seção 3.1) | Horários das doses de cada compartimento (nuvem → dispositivo). |

- `<id>` é substituído pelo `id` do dispenser (ex.: `dispenser/disp-01/evento`).
- O tópico `status` usa a flag **retida** para que novos assinantes recebam o último
  estado conhecido ao se conectarem.
- **QoS sugerido:** 1 (ao menos uma entrega) para `evento`; garante que a nuvem não
  perca retiradas e atrasos.

### 3.1. Configuração de horários (nuvem → dispositivo)

Este é o **caminho de volta** do contrato: a nuvem informa a cada dispositivo os
horários das doses programadas. A fonte da verdade é a tabela `dose_programada` no
banco. O Node-RED lê a tabela, e para **cada dispositivo** publica no tópico
`dispenser/<id>/config` (com a flag **retida**, para o gateway receber o último
horário conhecido assim que ligar) uma lista com **todos os compartimentos** daquele
dispositivo. O gateway assina esse tópico e repassa a lista por LoRa para o dispositivo
correspondente.

```json
{
  "id": "disp-01",
  "doses": [
    { "comp": 1, "h": 8,  "m": 0,  "tol": 30 },
    { "comp": 1, "h": 20, "m": 0,  "tol": 30 }
  ]
}
```

| Campo | Tipo | Obrigatório | Descrição |
|---|---|---|---|
| `id` | string | sim | Identificador do dispositivo (igual ao da seção 2). |
| `doses` | lista | sim | Horários das doses; uma entrada por compartimento/horário. |
| `doses[].comp` | inteiro | sim | Número do compartimento. |
| `doses[].h` | inteiro | sim | Hora da dose (0–23). |
| `doses[].m` | inteiro | sim | Minuto da dose (0–59). |
| `doses[].tol` | inteiro | não | Janela de tolerância em minutos (padrão 30). |

- Um dispositivo pode ter **vários compartimentos** e cada compartimento **vários
  horários**: cada combinação é uma entrada na lista `doses`.
- O dispositivo aceita apenas a mensagem cujo `id` é o seu; descarta as demais.
- **QoS sugerido:** 1, com flag retida, para o dispositivo nunca ficar sem horário.

### Exemplo de assinatura (teste rápido)

```bash
mosquitto_sub -h <broker> -t 'dispenser/+/evento' -v
```

## 4. Mapeamento evento → banco de dados

Cada mensagem publicada em `dispenser/<id>/evento` vira uma linha na tabela `evento`.
O esquema completo está em [`../banco/esquema_banco.sql`](../banco/esquema_banco.sql).

| Campo do JSON | Coluna na tabela `evento` |
|---|---|
| `id` | `dispositivo_id` (FK para `dispositivo`) |
| `evt` | `tipo` |
| `ts` | `ocorrido_em` |
| `comp` | `compartimento` |
| `fw` | `firmware_versao` |
| (hora de recepção na nuvem) | `recebido_em` |

## 5. Versionamento do contrato

| Versão | Data | Mudança |
|---|---|---|
| 1.0 | 2026-11 | Versão inicial: payload JSON, tópicos MQTT, mapeamento para o banco. |
| 1.1 | 2026-11 | Adicionado o tópico `dispenser/<id>/config` (seção 3.1): horários das doses da nuvem para o dispositivo, por compartimento. |

> Qualquer alteração de campo ou tópico incrementa a versão e é comunicada às três
> frentes.
