# Configuração do Blynk IoT

O medidor conversa com o Blynk IoT pela **API HTTP** (`ny3.blynk.cloud`), através do ESP8266 com firmware AT:

- **leitura dos comandos** a cada 3 s: `/external/api/get` (não conta mensagem no plano gratuito);
- **envio das medições** a cada 5 min, ou na hora em eventos (queda, pagamento, corte): `/external/api/batch/update`;
- **widgets em cinza** (desabilitados) conforme a situação: `/external/api/update/property` (`isDisabled`).

O plano gratuito não permite exportar o template, então a configuração está descrita abaixo para ser recriada.
O token do dispositivo fica só no arquivo `credenciais.h`, que **não** vai para o repositório.
Para usar o projeto, copie o `credenciais_exemplo.h` com o nome `credenciais.h` e preencha:

```c
/*
 * credenciais.h
 */

#ifndef INC_CREDENCIAIS_H_
#define INC_CREDENCIAIS_H_

#define WIFI_NOME        "(exemplo)"
#define WIFI_SENHA       "(exemplo)"

#define BLYNK_TOKEN      "(exemplo)"
#define BLYNK_SERVIDOR   "ny3.blynk.cloud"

#endif /* INC_CREDENCIAIS_H_ */
```

## Datastreams (Virtual Pins)

| Pino | Nome | Sentido | Tipo | Mín | Máx | Decimais | Unidade | Widget sugerido |
|---|---|---|---|---|---|---|---|---|
| V0 | Saldo | medidor → app | Double | -10 | 50 | #.## | R$ | Label / Value Display |
| V1 | Geração solar | medidor → app | Double | 0 | 2 | #.## | W | Gauge |
| V2 | Geração eólica | medidor → app | Double | 0 | 0.5 | #.## | W | Gauge |
| V3 | Bateria residencial | medidor → app | Integer | 0 | 100 | # | % | Level / Gauge |
| V4 | Bateria do veículo | medidor → app | Integer | 0 | 100 | # | % | Level / Gauge |
| V5 | Consumo residencial | medidor → app | Double | 0 | 50 | #.## | W | Gauge / Chart |
| V6 | Status | medidor → app | String | – | – | – | – | Label |
| V7 | Energia consumida | medidor → app | Double | 0 | 10000 | #.## | Wh | Value Display / Chart |
| V8 | Solar (liga/desliga) | app → medidor | Integer | 0 | 1 | # | – | Switch |
| V9 | Eólica (liga/desliga) | app → medidor | Integer | 0 | 1 | # | – | Switch |
| V10 | Luz interna | app → medidor | Integer | 0 | 1 | # | – | Switch |
| V11 | Luz externa | app → medidor | Integer | 0 | 1 | # | – | Switch |
| V12 | Luz da jacuzzi | app → medidor | Integer | 0 | 1 | # | – | Switch |
| V13 | Luz do estacionamento | app → medidor | Integer | 0 | 1 | # | – | Switch |
| V14 | Aquecedor da jacuzzi | app → medidor | Integer | 0 | 1 | # | – | Switch |
| V15 | Ventilador | app → medidor | Integer | 0 | 100 | # | % | Slider |
| V16 | Rede (1 normal / 0 queda simulada) | app → medidor | Integer | 0 | 1 | # | – | Switch |
| V17 | Carregar bateria (0 nenhuma / 1 casa / 2 carro) | app → medidor | Integer | 0 | 2 | # | – | Segmented Switch |
| V18 | Crédito pré-pago (recarga) | app ↔ medidor | Double | 0 | 100 | #.## | R$ | Numeric Input |
| V19 | No-break na queda (0 casa / 1 carro / 2 nenhuma) | app ↔ medidor | Integer | 0 | 2 | # | – | Segmented Switch |

## Regras que aparecem no aplicativo

- **Rede normal:** V19 fica cinza; V17 liberado.
- **Queda de rede (V16 = 0):** V17 fica cinza; V19 é liberado e o medidor coloca sozinho **V19 = 0** (bateria da casa assume). Escolhendo outra opção no V19, o comando do app passa a valer.
- **Recarga da bateria da casa pela rede (V17 = 1):** V8 e V9 ficam cinza e a geração solar/eólica é cortada, mesmo com os botões em ON (limite de 3 A na entrada da bateria). Ao sair da recarga, a geração volta se V8/V9 estiverem em ON.
- **Recarga pré-paga (V18 > 0):** o medidor simula o pagamento (aguardando → redirecionando → aprovado), soma o valor ao saldo e devolve **V18 = 0**.

## Limites do plano gratuito

- 30 000 mensagens/mês: o firmware só envia os valores que mudaram e tem trava de 900 mensagens/dia.
- 20 datastreams (V0 a V19, todos em uso).
