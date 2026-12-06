# Ensaios de bancada

Este documento registra dois ensaios que não fazem parte do vídeo de demonstração:

1. o **teste dos MOSFETs** (pares PMOS + pré-driver NMOS), feito durante a montagem para localizar falhas de solda;
2. o **ramo do veículo elétrico** (G2V e V2H), que ficou **pendente** porque o módulo carregador TP4333 foi danificado.

## 1. Teste dos MOSFETs (`MODO_TESTE 1`)

Os ramos de rede, bateria residencial e geração usam um PMOS no lado positivo (AO4407A ou AO3401A) acionado por um NMOS IRLML6344. Na montagem, os PMOS e os NMOS foram testados separados; este ensaio testa cada par **em conjunto**, já soldado na placa.

### Como executar

1. No início do `main.c`, coloque `#define MODO_TESTE 1` e grave o firmware.
2. O display mostra **"TESTE MOSFET n/5"**, o nome do ramo, o estado (LIGADO/DESLIGADO), o nível lido no GPIO e a tensão e a corrente do INA do ramo.
3. **Toque curto** no botão PA15 liga ou desliga o MOSFET; **segurar 1 s** passa para o próximo.
4. Nesse modo o medidor não conecta no Wi-Fi nem no Blynk. Para voltar ao funcionamento normal, `#define MODO_TESTE 0`.

| Passo | GPIO | Ramo | Condição montada pelo código | Esperado com o MOSFET LIGADO |
|---|---|---|---|---|
| 1/5 | PB1 | saída do IP5310 (no-break) | rede (PB2) aberta, luz interna ligada, pulso no KEY do IP5310 | luz interna acende pela bateria; INA 0x44 (I2C2) mostra corrente |
| 2/5 | PB0 | entrada do IP5310 (recarga) | rede fechada | LEDs azuis do IP5310 acendem; INA 0x41 (I2C2) mostra corrente |
| 3/5 | PA7 | solar → CN3065 → bateria | rede fechada; painel iluminado | tensão do painel cai e LED vermelho do CN3065 acende |
| 4/5 | PA6 | eólica (ME2108) → CN3065 → bateria | rede fechada; turbina ou fonte na entrada | corrente no INA 0x40 (I2C2) e LED vermelho do CN3065 |
| 5/5 | PB2 | rede | luz interna ligada | luz acende só com o par fechado |

### Diagnóstico de um par que não conduz

Com o MOSFET LIGADO, medir em relação ao GND:

| Ponto | Esperado | Se der diferente |
|---|---|---|
| GPIO do STM32 | ≈ 2,7 V | 0 V: pino não configurado como saída |
| Gate do NMOS | ≈ 2,5 a 2,8 V | 0 V: resistor ou solda aberta entre GPIO e gate |
| Source do NMOS | 0 V | acima de 0: source sem ligação com o GND |
| Drain do NMOS = gate do PMOS | ≈ 0 V | igual ao source do PMOS: NMOS não conduz |
| Drain do PMOS | igual ao source | 0 V: PMOS aberto |

Teste rápido: encostar um fio entre o **gate do PMOS e o GND**. Se o ramo passar a funcionar, o PMOS e a carga estão bons e o defeito está no NMOS ou na ligação entre os dois.

### Resultados

| GPIO | Ramo | Resultado | Observação |
|---|---|---|---|
| PB1 | saída do IP5310 | aprovado | luz interna acendeu pela bateria |
| PB0 | entrada do IP5310 | aprovado após correção | NMOS não puxava o gate do PMOS; resolvido ressoldando o trecho |
| PA7 | solar | aprovado | com lâmpada halógena: 6,46 V em aberto → 4,62 V e 5 mA ligado; LED do CN3065 aceso |
| PA6 | eólica | aprovado após correção | mesmo defeito do PB0, resolvido ressoldando; com fonte de 3 V na entrada do ME2108: 4,64 V e 72 mA |
| PB2 | rede | aprovado | confirmado na operação normal (cargas acendem com a rede e apagam na queda) |
| PA5 / PA4 | entrada / saída do TP4333 | não ensaiado | ver seção 2 |

Com pouca luz, a corrente da solar fica baixa porque o CN3065 reduz a corrente para não derrubar a tensão do painel abaixo de cerca de 4,5 V.

## 2. Ramo do veículo elétrico: G2V e V2H (pendente)

**Situação:** não ensaiado. O módulo carregador TP4333 do wallbox foi danificado por inversão de polaridade na ligação da bateria do veículo, durante o reparo do conector. Os MOSFETs de entrada (PA5) e de saída (PA4) do TP4333 também devem ser conferidos quando o módulo for trocado.

O firmware já trata o veículo. O roteiro abaixo descreve o ensaio a fazer depois da troca do módulo, com a bateria do veículo carregada e o display na tela **Baterias**.

### Como o firmware trata o veículo

- **Detecção:** o veículo é considerado conectado quando a tensão da bateria no PA2 (divisor 100 kΩ / 100 kΩ) passa de 1 V.
- **G2V (recarga pela rede):** V17 = 2 fecha a entrada do TP4333 (PA5). A geração solar e eólica continua ligada: o corte de geração só vale para a recarga da bateria residencial.
- **V2H (veículo alimenta a casa):** numa queda de rede com V19 = Carro, a saída do TP4333 (PA4) alimenta o barramento. Como o TP4333 fornece até 1 A, o aquecedor da jacuzzi fica desligado e, acima de 0,9 A de carga, o medidor corta a luz externa, depois a do estacionamento e depois a da jacuzzi.
- **Medição:** INA219 0x40 do I2C1 (`ina_ve`): corrente positiva na recarga (G2V) e negativa na descarga (V2H).

### Roteiro do ensaio

1. Sem o carro: display mostra **"Veiculo desconectado"**; no app, V4 em 0 %.
2. Encaixar o carro no wallbox: em cerca de 20 s aparece **"Veiculo x% y V"** e **"parado"**; o V4 mostra o nível.
3. **V17 = 2:** a linha passa para **"G2V x W"** e a bateria do carro começa a subir.
4. **V17 = 0**, depois **V16 = 0** com **V19 = Carro:** a tela de queda mostra **"Nobreak: veiculo V2H"**.
5. **V16 = 1** para religar a rede.

No Live Expressions: `ina_ve.corrente_A` positiva no G2V e negativa no V2H, com `bat_ve_v` subindo ou descendo.

### Cuidados ao trocar o TP4333

1. Conferir com o multímetro que o **+ da bateria do veículo vai no B+** do módulo e o **− no B−**.
2. Antes de soldar, medir a resistência entre os fios de B+ e B−: não pode haver curto.
3. Ligar primeiro só o carregador no micro USB do módulo, com uma fonte de bancada no lugar da bateria (3,7 V, limite de 100 mA), e conferir que a tensão sobe para cerca de 4,2 V.
4. Só então ligar a bateria do veículo, acompanhando a temperatura nos primeiros minutos.
