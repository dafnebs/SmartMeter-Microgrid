# Medidor inteligente pré-pago para microrrede CC autoconsumidora

Protótipo de medidor inteligente (smart meter) de baixo custo, com crédito pré-pago, para uma microrrede de corrente contínua com geração solar e eólica, bateria residencial e veículo elétrico (G2V/V2G).

Trabalho de Conclusão de Curso – Engenharia Elétrica – UTFPR
Autora: Dafne Bruno

## Documentação

O texto completo do Trabalho de Conclusão de Curso está disponível em [Texto Base TCC](Docs_TCC/2025_1_20_final.pdf).

![Protótipo do medidor inteligente](Docs_TCC/foto_capa.jpg)

## Vídeo

Demonstração das funcionalidades: [Link](https://youtu.be/bFn6WSGy0EQ)

## Funcionalidades

- Medição de tensão, corrente e potência por circuito (INA219 e INA226 em três barramentos I2C)
- Crédito pré-pago com tarifa por posto horário: alarme de saldo baixo, crédito emergencial, corte e religação escalonada
- Recarga pré-paga simulada pelo aplicativo
- Geração solar e eólica carregando a bateria residencial (CN3065)
- Recarga da bateria residencial pela rede, com corte automático da geração (limite de 3 A)
- Queda de rede com no-break automático pela bateria residencial, ou pelo veículo (V2H), escolhido no aplicativo
- Mostrador doméstico (display ST7735) com 4 telas e cores por posto tarifário
- Supervisão e comando remotos pelo Blynk IoT (ESP8266 com firmware AT)

## Hardware

| Função | Componente | Pinos do STM32 |
|---|---|---|
| Microcontrolador | STM32F411CEU6 (Black Pill) | – |
| Wi-Fi | ESP8266 NodeMCU (firmware AT) | USART1: PA9 / PA10 |
| Display | ST7735 (SPI) | SPI2: PB13, PB15, PB12 (A0), PB14 (CS) |
| Medição | INA219 / INA226 | I2C1, I2C2, I2C3 |
| Rede (par PMOS) | AO4407A + IRLML6344 | PB2 |
| Bateria residencial | IP5310 (entrada / saída) | PB0 / PB1, KEY em PB9 |
| Veículo | TP4333 (entrada G2V / saída V2H) | PA5 / PA4 |
| Solar / eólica | AO3401A + IRLML6344 → CN3065 | PA7 / PA6 |
| Iluminação | NMOS no lado baixo | PA3, PA11, PA12, PB5 |
| Aquecedor da jacuzzi | NMOS no lado baixo | PA0 |
| Ventilador | PWM 25 kHz (TIM4 canal 3) | PB8 |
| Botão de tela | – | PA15 |
| Tensão das baterias | divisor 100 kΩ / 100 kΩ + ADC | PA1 (residencial), PA2 (veículo) |

## Estrutura do repositório

```
SM-TCC/
├── SM-TCC.ioc              configuração dos pinos e periféricos (STM32CubeMX)
├── Core/
│   ├── Inc/
│   │   ├── medidor.h       pinos dos MOSFETs e estados do medidor
│   │   ├── testes.h
│   │   ├── ina.h  st7735.h  fonte.h  esp_blynk.h
│   │   └── credenciais_exemplo.h   modelo (o credenciais.h real não vai para o repositório)
│   └── Src/
│       ├── main.c          firmware do medidor
│       ├── testes.c        modos de teste (MOSFETs e ciclo de saldo)
│       └── ina.c  st7735.c  esp_blynk.c
BLYNK.md                    configuração do aplicativo Blynk
```

## Como compilar o firmware

1. Abra a pasta `SM-TCC` no STM32CubeIDE (File → Import → Existing Projects into Workspace).
2. Abra o `SM-TCC.ioc` e clique em **Project → Generate Code** para recriar a pasta `Drivers` (HAL da ST).
3. Copie `Core/Inc/credenciais_exemplo.h` para `Core/Inc/credenciais.h` e preencha a rede Wi-Fi e o token do Blynk.
4. Compile e grave com **Run**.

## Modos de teste

No início do `main.c`, `#define MODO_TESTE` escolhe o modo:

| Valor | Modo |
|---|---|
| 0 | funcionamento normal do medidor |
| 1 | teste dos MOSFETs: um par PMOS + NMOS por vez, pelo botão de tela |
| 2 | teste do ciclo de saldo: alarme, emergencial, corte, recarga e religação em cerca de 1 minuto |

Nos modos 1 e 2 o medidor não conecta no Wi-Fi nem no Blynk.

## Aplicativo

Configuração do Blynk (datastreams, widgets e regras): [BLYNK.md](Arquivos_Software/BLYNK.md)

## Ensaios
Teste dos MOSFETs e ramo do veículo (pendente): [TESTES.md](Arquivos_Software/TESTES.md)
