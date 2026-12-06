/* testes.c - modos de teste do medidor (fora do funcionamento normal)
 *
 *   MODO_TESTE 1 (main.c): teste dos MOSFETs, um por vez, pelo botão PA15
 *   MODO_TESTE 2 (main.c): teste do ciclo de saldo (alarme, emergencial, corte, recarga, religação)
 *
 * Nos dois testes o medidor não conecta no Wi-Fi nem no Blynk.
 */
#include <stdio.h>
#include "testes.h"
#include "medidor.h"
#include "tim.h"
#include "st7735.h"

volatile uint8_t modo_teste = 0;   // 1 = o botão PA15 é lido pelos testes (o botao_tick do main.c fica parado)
uint8_t teste_passo = 0;           // MOSFET em teste (0 = PB1, 1 = PB0, ...) - Live Expressions
uint8_t teste_ligado = 0;          // 1 = GPIO do MOSFET em nível alto        - Live Expressions

// =====================================================================
// TESTE DOS MOSFETs (pares PMOS AO4407A/AO3401A + pré-driver NMOS IRLML6344)
// =====================================================================
// Testa um MOSFET por vez, sem Blynk e sem as regras do medidor.
//   toque curto no botão PA15 -> liga/desliga o MOSFET em teste
//   segurar 1 s               -> passa para o próximo MOSFET
// O display mostra o estado do GPIO e a tensão/corrente do INA do ramo.
// Com o MOSFET LIGADO, a tensão entre dreno e source do PMOS deve ficar perto de 0 V.

typedef struct {
	const char *nome;        // aparece no display
	GPIO_TypeDef *porta;     // GPIO do MOSFET em teste
	uint16_t pino;
	INA_Sensor *ina;         // INA que mede a corrente desse ramo
	uint8_t rede_ligada;     // 1 = par da rede (PB2) fechado durante o teste
	uint8_t liga_luz;        // 1 = liga a luz interna (PA3) como carga
	uint8_t pulso_key;       // 1 = dá o toque no KEY do IP5310 ao ligar
	const char *dica;        // o que deve acontecer com o MOSFET ligado
} PassoTeste;

#define N_PASSOS_TESTE 5

const PassoTeste passos_teste[N_PASSOS_TESTE] = {
	// PB1: saída do IP5310. Rede aberta e luz interna ligada: a luz só acende se a bateria assumir.
	{"PB1 saida IP5310",   IP_OUT_PORT, IP_OUT_PIN, &ina_ip_out, 0, 1, 1, "Luz interna acende"},
	// PB0: entrada do IP5310 (recarga pela rede)
	{"PB0 entrada IP5310", IP_IN_PORT,  IP_IN_PIN,  &ina_ip_in,  1, 0, 0, "LEDs azuis do IP"},
	// PA7: solar -> CN3065 (só passa corrente com o painel acima de ~4,4 V)
	{"PA7 solar",          SOLAR_PORT,  SOLAR_PIN,  &ina_solar,  1, 0, 0, "Painel > 4,4 V"},
	// PA6: eólica -> CN3065 (só passa corrente com a turbina/ME2108 acima de ~4,4 V)
	{"PA6 eolica",         EOLICA_PORT, EOLICA_PIN, &ina_eolica, 1, 0, 0, "Turbina > 4,4 V"},
	// PB2: par da rede. Luz interna ligada: acende só com o par fechado.
	{"PB2 rede",           REDE_PORT,   REDE_PIN,   &ina_rede,   0, 1, 0, "Luz interna acende"},
	// PA5 e PA4 (TP4333) ficam de fora enquanto o módulo do carro está queimado
};

// Desliga todos os GPIOs dos MOSFETs e o ventilador
void teste_desliga_tudo(void)
{
	escreve_mosfet(REDE_PORT, REDE_PIN, 0);
	escreve_mosfet(IP_OUT_PORT, IP_OUT_PIN, 0);
	escreve_mosfet(IP_IN_PORT, IP_IN_PIN, 0);
	escreve_mosfet(TP_OUT_PORT, TP_OUT_PIN, 0);
	escreve_mosfet(TP_IN_PORT, TP_IN_PIN, 0);
	escreve_mosfet(SOLAR_PORT, SOLAR_PIN, 0);
	escreve_mosfet(EOLICA_PORT, EOLICA_PIN, 0);
	escreve_mosfet(LUZ_INT_PORT, LUZ_INT_PIN, 0);
	escreve_mosfet(LUZ_EXT_PORT, LUZ_EXT_PIN, 0);
	escreve_mosfet(LUZ_JCZ_PORT, LUZ_JCZ_PIN, 0);
	escreve_mosfet(LUZ_EST_PORT, LUZ_EST_PIN, 0);
	escreve_mosfet(JACUZZI_PORT, JACUZZI_PIN, 0);
	__HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, 0);
}

// Coloca o circuito na condição do passo e liga (ou não) o MOSFET em teste
void teste_aplica(const PassoTeste *p, uint8_t ligado)
{
	teste_desliga_tudo();
	HAL_Delay(5);                                      // abre tudo antes de fechar

	if (p->rede_ligada) escreve_mosfet(REDE_PORT, REDE_PIN, 1);
	if (p->liga_luz) escreve_mosfet(LUZ_INT_PORT, LUZ_INT_PIN, 1);

	if (ligado) {
		escreve_mosfet(p->porta, p->pino, 1);
		if (p->pulso_key) {
			HAL_Delay(50);
			pulso_key_ip5310();                        // liga o boost do IP5310
		}
	}
}

// Lê o botão PA15: 0 = nada, 1 = toque curto (ao soltar), 2 = segurou 1 s
uint8_t teste_le_botao(void)
{
	static uint16_t ms = 0;
	static uint8_t ja_avisou = 0;

	if (HAL_GPIO_ReadPin(BTN_TELA_GPIO_Port, BTN_TELA_Pin) == GPIO_PIN_RESET) {
		if (ms < 60000) ms += 10;                      // esta função é chamada a cada 10 ms
		if (ms >= 1000 && !ja_avisou) {
			ja_avisou = 1;
			return 2;
		}
	} else {
		uint8_t foi_toque = (ms >= 50 && !ja_avisou);
		ms = 0;
		ja_avisou = 0;
		if (foi_toque) return 1;
	}
	return 0;
}

// Desenha a tela do teste com as leituras do INA do passo atual
void teste_mostra(const PassoTeste *p)
{
	char t[40], a[12];
	uint8_t nivel = (HAL_GPIO_ReadPin(p->porta, p->pino) == GPIO_PIN_SET);

	sprintf(t, "TESTE MOSFET %d/%d", teste_passo + 1, N_PASSOS_TESTE);
	linha_display(0, t, COR_CIANO);
	linha_display(2, p->nome, COR_BRANCO);
	linha_display(3, teste_ligado ? "Estado: LIGADO" : "Estado: DESLIGADO",
	              teste_ligado ? COR_VERDE : COR_CINZA);
	sprintf(t, "GPIO lido: %d", nivel);
	linha_display(4, t, COR_BRANCO);

	if (p->ina->ok) {
		formata(a, p->ina->tensao_V, 2);
		sprintf(t, "INA V: %s V", a);
		linha_display(5, t, COR_BRANCO);
		formata(a, p->ina->corrente_A * 1000.0f, 0);
		sprintf(t, "INA I: %s mA", a);
		linha_display(6, t, COR_AMARELO);
	} else {
		linha_display(5, "INA nao responde", COR_VERMELHO);
		linha_display(6, "", COR_BRANCO);
	}

	linha_display(7, p->rede_ligada ? "Rede (PB2): fechada" : "Rede (PB2): aberta", COR_CINZA);
	sprintf(t, "Ligado: %s", p->dica);
	linha_display(8, t, COR_CINZA);
	linha_display(9, "Toque:liga Seg:prox", COR_CIANO);
}

// Laço do teste: nunca retorna. Para voltar ao medidor, MODO_TESTE = 0.
void teste_mosfets(void)
{
	uint32_t t_tela = 0, t_reforco = 0;
	uint8_t b;

	modo_teste = 1;
	teste_passo = 0;
	teste_ligado = 0;
	teste_aplica(&passos_teste[teste_passo], teste_ligado);
	ST7735_PreencheTela(COR_PRETO);

	while (1) {
		b = teste_le_botao();
		if (b == 1) {                                  // toque: liga/desliga
			teste_ligado = !teste_ligado;
			teste_aplica(&passos_teste[teste_passo], teste_ligado);
			t_tela = 0;                                // atualiza a tela na hora
		} else if (b == 2) {                           // segurou: próximo MOSFET (começa desligado)
			teste_passo = (teste_passo + 1) % N_PASSOS_TESTE;
			teste_ligado = 0;
			teste_aplica(&passos_teste[teste_passo], teste_ligado);
			ST7735_PreencheTela(COR_PRETO);
			t_tela = 0;
		}

		// a cada 500 ms: lê o INA do ramo e atualiza a tela
		if (t_tela == 0 || HAL_GetTick() - t_tela >= 500) {
			t_tela = HAL_GetTick();
			INA_Le(passos_teste[teste_passo].ina);
			teste_mostra(&passos_teste[teste_passo]);
		}

		// a cada 5 s: reforça a configuração do display (ruído)
		if (HAL_GetTick() - t_reforco >= 5000) {
			t_reforco = HAL_GetTick();
			ST7735_Reforca();
		}

		HAL_Delay(10);
	}
}

// =====================================================================
// TESTE DO SALDO (ciclo do pré-pagamento)
// =====================================================================
// Mostra no display o que acontece quando o saldo acaba, usando as mesmas
// funções do medidor (atualiza_prepagamento, decide_saidas, intertravamentos...).
// Para o teste durar ~1 minuto:
//   - o consumo é simulado: o saldo cai R$ 0,10 por segundo;
//   - o crédito emergencial dura 20 s (no medidor são 10 min).
// Sequência esperada (tela de Resumo):
//   1) Saldo R$ 2,50: "Credito OK", luzes ligadas
//   2) Abaixo de R$ 2,00: "Alarme: saldo baixo" (luzes continuam)
//   3) Saldo chega a zero: "Credito emergencial" por 20 s (luzes continuam)
//   4) Fim do emergencial: "CORTE: recarregue" - rede aberta e cargas desligadas
//   5) 10 s depois: recarga simulada de R$ 5,00
//   6) Religação escalonada: uma luz a cada 2 s
//   7) "Teste concluido" - toque no botão para repetir
// No fim, o saldo verdadeiro (guardado antes do teste) é devolvido.

#define TESTE_SALDO_INICIAL   2.50f
#define TESTE_CONSUMO_SEG     0.10f    // R$ por segundo (consumo simulado)
#define TESTE_RECARGA         5.00f
#define TESTE_EMERGENCIA_MS   20000UL
#define TESTE_ESPERA_CORTE_MS 10000UL

uint8_t teste_etapa = 0;   // 0 = consumindo, 1 = em corte, 2 = religando, 3 = concluído (Live Expressions)

void teste_saldo_inicia(void)
{
	saldo = TESTE_SALDO_INICIAL;
	estado_pp = PP_NORMAL;
	tempo_emergencia_ms = TESTE_EMERGENCIA_MS;

	// cargas de iluminação ligadas, sem jacuzzi, ventilador, geração ou recarga
	cmd_luz_int = 1; cmd_luz_ext = 1; cmd_luz_jcz = 1; cmd_luz_est = 1;
	cmd_jacuzzi = 0; cmd_fan = 0;
	cmd_solar = 0; cmd_eolica = 0;
	cmd_rede = 1; cmd_recarga = 0; cmd_nobreak = 0;

	religa_rede();
	cargas_liberadas = 6;               // começa com tudo ligado
	muda_status("Teste de saldo");
	teste_etapa = 0;
	tela = 0;                           // tela de Resumo (saldo e situação)
	tela_mudou = 1;
}

// Laço do teste: nunca retorna. Para voltar ao medidor, MODO_TESTE = 0.
void teste_saldo(void)
{
	uint32_t t_seg = 0, t_reforco = 0, t_corte = 0;
	float saldo_verdadeiro;

	modo_teste = 1;

	// guarda o saldo verdadeiro para devolver no fim do teste
	recupera_dados();
	saldo_verdadeiro = saldo;

	teste_saldo_inicia();

	while (1) {
		// toque no botão: recomeça o teste
		if (teste_le_botao() == 1) {
			teste_saldo_inicia();
			t_seg = 0;
		}

		// a cada 1 s: mesma sequência do laço do medidor
		if (t_seg == 0 || HAL_GetTick() - t_seg >= 1000) {
			t_seg = HAL_GetTick();

			le_relogio();
			atualiza_tarifa();
			le_sensores();

			// consumo simulado enquanto as cargas estão ligadas
			if (teste_etapa == 0) saldo = saldo - TESTE_CONSUMO_SEG;

			atualiza_prepagamento();
			atualiza_rede();
			decide_saidas();
			intertravamentos();
			aplica_saidas();

			if (teste_etapa == 0 && estado_pp == PP_CORTE) {
				teste_etapa = 1;                       // entrou em corte
				t_corte = HAL_GetTick();
			} else if (teste_etapa == 1 && HAL_GetTick() - t_corte >= TESTE_ESPERA_CORTE_MS) {
				saldo = saldo + TESTE_RECARGA;         // recarga simulada
				teste_etapa = 2;
			} else if (teste_etapa == 2 && estado_pp == PP_NORMAL && cargas_liberadas >= 6) {
				teste_etapa = 3;
				muda_status("Teste concluido");
				tela_mudou = 1;

				// devolve o saldo verdadeiro e o tempo normal do emergencial
				saldo = saldo_verdadeiro;
				salva_dados();
				tempo_emergencia_ms = 10UL * 60UL * 1000UL;
			}

			atualiza_display();
		}

		if (HAL_GetTick() - t_reforco >= 5000) {
			t_reforco = HAL_GetTick();
			ST7735_Reforca();
		}

		HAL_Delay(10);
	}
}
