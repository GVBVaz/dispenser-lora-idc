# Plano de Projeto — Dispenser de Medicamentos LoRa

Documento de planejamento e divisão de tarefas do projeto final de Internet das Coisas
(ICT/UNIFESP). Serve como guia para a equipe e como registro das decisões.

> **Status:** projeto concluído e apresentado. Este documento foi atualizado ao final
> para refletir o que foi efetivamente entregue.

## 1. Integrantes e frentes de trabalho

| Integrante | Frente principal | Responsabilidades |
|---|---|---|
| **Gabriel Vaz Baruel** | Circuito, firmware e PCI | Firmware do dispenser e do gateway, projeto e confecção da PCI. |
| **Luiza Dugois Silva Alves** | LoRa, MQTT e sincronismo | Comunicação LoRa, broker MQTT, sincronismo dos horários (nuvem → dispositivo). |
| **Robert Angelo de Souza Santos** | Banco de dados e dashboard | Esquema PostgreSQL (Supabase), fluxo Node-RED e dashboard. |

> As frentes são o foco principal de cada um, mas o trabalho foi colaborativo. Cada
> pessoa tem commits próprios que comprovam a contribuição individual.

## 2. Checklist de itens OBRIGATÓRIOS

- [x] Levantamento de requisitos — planilha + versão em markdown
- [x] Versionamento de código no Git — repositório em uso, com PRs
- [x] Etapa de nuvem em Node-RED — fluxo + dashboard
- [x] Uso de comunicação LoRa — validado entre as duas placas
- [x] Documentação do projeto da PCI — `hardware/pcb/`
- [x] Apresentação com evidências de funcionamento — demonstração ao vivo

## 3. Pontuação-alvo

| Item | Pontos | Status |
|---|---|---|
| Validação de circuito | 1 | concluído |
| Etapa de nuvem com MQTT | 2 | concluído |
| Projeto e confecção da PCI | 3 | concluído |
| Documentação | 1 | concluído |
| Apresentação e arguição (individual) | 3 | concluído |
| **Extra** — banco de dados para histórico | +1 | concluído |
| **Extra** — atualização remota de firmware (OTA) | +1 | próximos passos |
| **Extra** — encapsulamento impresso em 3D | +1 | próximos passos |

## 4. Fases do projeto

### Fase 0 — Fundação
- [x] Estrutura do repositório
- [x] Levantamento de requisitos (14 requisitos; 9 implementados)
- [x] Contrato de dados (protocolo LoRa + tópicos MQTT + schema do banco)

### Fase 1 — Desenvolvimento em paralelo
- [x] **Firmware dispenser:** sensor IR TCRT5000 (leitura analógica), RTC DS1302, alerta, envio LoRa
- [x] **Firmware gateway:** recebe LoRa, conecta Wi-Fi, publica MQTT
- [x] **Nuvem:** broker MQTT (Mosquitto) + fluxo Node-RED + dashboard
- [x] **Banco:** schema PostgreSQL no Supabase + gravação via Node-RED
- [x] **Sincronismo:** horários das doses descem da nuvem ao dispositivo via LoRa (tópico `config`)
- [x] **PCI:** esquemático e layout no KiCad (face única)

### Fase 2 — Integração e fabricação
- [x] Integração ponta a ponta (dispenser → gateway → nuvem → banco → dashboard)
- [x] Confecção física da PCI (corrosão química)
- [ ] Encapsulamento 3D *(próximos passos)*
- [ ] OTA *(próximos passos)*

### Fase 3 — Entrega
- [x] Documentação final (incl. documentação da PCI)
- [x] Coleta de evidências de funcionamento (fotos, prints do dashboard, demonstração)
- [x] Apresentação

## 5. Convenções de trabalho

- **Branches por tarefa:** `feat/...`, `docs/...`, `fix/...`. Nunca commitar direto na `main`.
- **Pull Requests** revisados antes do merge na `main`.
- **Commits no padrão convencional:** `feat:`, `fix:`, `docs:`, `chore:`.
- **Contrato de dados é fonte única:** mudanças de formato alteram o
  [`doc/arquitetura/protocolo.md`](./arquitetura/protocolo.md) primeiro.

## 6. Decisões de projeto relevantes (registro)

- **Sensor:** trocamos o ultrassônico inicial pelo **infravermelho TCRT5000**; e, do
  módulo, passamos para o **componente cru** com leitura **analógica** (GPIO 5, pull-up
  de 100 kΩ), que deu a melhor leitura.
- **RTC:** DS1302 (3 fios), com acerto de hora manual e bateria CR2032.
- **Rádio:** SX1262 da Heltec V3, 915 MHz, via biblioteca RadioLib 8.0.0.
- **PCI:** face única, trilhas de 1 mm, plano de GND, Heltec e RTC em soquetes
  (para devolução dos módulos da universidade), fabricada por corrosão química.
- **Banco:** PostgreSQL hospedado no **Supabase**, acessado pelo Node-RED.

## 7. Artefatos de referência

| Documento | Caminho |
|---|---|
| Requisitos (planilha) | `doc/requisitos/IoT - Requisitos, Especificações Técnicas e Testes.xlsx` |
| Requisitos (legível) | `doc/requisitos/levantamento_requisitos.md` |
| Contrato de dados | `doc/arquitetura/protocolo.md` |
| Esquema do banco | `doc/banco/esquema_banco.sql` |
| Documentação da PCI | `hardware/pcb/` |
| Fluxos Node-RED | `doc/node-red/flows.json` e `cloud/nodered/fluxo_config_doses.json` |
