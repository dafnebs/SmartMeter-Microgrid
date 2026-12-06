/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Medidor Inteligente - Microrrede CC de Unidade Autoconsumidora
  *                   TCC Engenharia Elétrica - UTFPR Curitiba
  *                   por Dafne Bruno
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "i2c.h"
#include "rtc.h"
#include "spi.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include "ina.h"
#include "st7735.h"
#include "esp_blynk.h"
#include "medidor.h"
#include "testes.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

// Pinos dos MOSFETs e estados do medidor: ver medidor.h (usado também por testes.c)

// ===================== Créditos e tarifas =====================
#define SALDO_INICIAL        20.00f   // R$ na primeira vez que o medidor liga
#define SALDO_ALARME          2.00f   // abaixo disso: alarme de saldo baixo
#define TEMPO_EMERGENCIA_MS  (10UL * 60UL * 1000UL)  // crédito emergencial: 10 min (o teste de saldo encurta)
// O protótipo representa uma residência em escala 1:1000 (W no protótipo = kW na casa).
// Assim, 10 W medidos são cobrados como 10 kW, e o saldo varia de forma visível nos ensaios.
#define ESCALA_ENERGIA     1000.0f

// ===================== Baterias =====================
// A escolha de qual bateria carrega (V17) e qual alimenta a casa na queda (V19) é manual, pelo Blynk.
// Fator dos divisores de tensão (V_bateria / V_pino). Com 100 kOhm / 100 kOhm, o fator é 2.
#define FATOR_DIV_RES          2.0f   // PA1, baterias 18650 residenciais
#define FATOR_DIV_VE           2.0f   // PA2, LiPo do veículo

// ===================== Limites de corrente =====================
#define CORRENTE_MAX_REDE      9.0f   // A, orçamento da fonte de 10 A (INA226)
#define CORRENTE_MAX_V2H       0.9f   // A, limite do TP4333 (1 A) com margem
#define TENSAO_MIN_REDE        4.4f   // V, abaixo disso considera queda real da fonte

// ===================== Blynk (respeitar 30.000 mensagens/mês) =====================
#define INTERVALO_LEITURA_MS   3000UL            // lê os botões a cada 3 s (leitura não conta mensagem)
#define INTERVALO_ENVIO_MS     (5UL * 60UL * 1000UL)  // envia os dados a cada 5 min (se mudaram)
#define LIMITE_MSG_DIA         900               // trava de segurança: ~27.000 por mês
#define INTERVALO_WIFI_MS      (60UL * 1000UL)   // tenta reconectar o Wi-Fi a cada 1 min

#define N_TELAS 4

// ===================== Modo de teste (arquivo testes.c) =====================
// 0 = funcionamento normal do medidor
// 1 = teste dos MOSFETs (pares PMOS + NMOS), um por vez, pelo botão PA15
// 2 = teste do ciclo de saldo (alarme -> emergencial -> corte -> recarga -> religação)
// Nos testes 1 e 2 o medidor não conecta no Wi-Fi nem no Blynk.
#define MODO_TESTE  0

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

// ---------- Monitores de corrente (Tabela 7) ----------
//                         barramento  end.  tipo         CAL   LSB (mA)
INA_Sensor ina_ve       = {&hi2c1,     0x40, TIPO_INA219, 4096, 0.1f}; // veículo (+ carga, - descarga)
INA_Sensor ina_luz_a    = {&hi2c1,     0x41, TIPO_INA219, 4096, 0.1f}; // 6 lâmpadas (2 grupos de 3)
INA_Sensor ina_luz_b    = {&hi2c1,     0x44, TIPO_INA219, 4096, 0.1f}; // 4 lâmpadas + ventilador
INA_Sensor ina_jacuzzi  = {&hi2c1,     0x45, TIPO_INA219, 4096, 0.1f}; // aquecedor
INA_Sensor ina_eolica   = {&hi2c2,     0x40, TIPO_INA219, 4096, 0.1f};
INA_Sensor ina_ip_in    = {&hi2c2,     0x41, TIPO_INA219, 4096, 0.2f}; // R050 (piggyback)
INA_Sensor ina_ip_out   = {&hi2c2,     0x44, TIPO_INA219, 4096, 0.2f}; // R050 (piggyback)
INA_Sensor ina_solar    = {&hi2c2,     0x45, TIPO_INA219, 4096, 0.1f};
INA_Sensor ina_rede     = {&hi2c3,     0x40, TIPO_INA226, 2048, 0.5f}; // R005 (piggyback)
INA_Sensor ina_mcu      = {&hi2c3,     0x45, TIPO_INA219, 4096, 0.1f}; // barramento de 3,3 V

// ---------- Tela e botão ----------
volatile uint8_t tela = 0;           // tela atual do display (muda pelo botão PA15)
volatile uint8_t tela_mudou = 1;
volatile uint32_t t_ultimo_botao = 0;

// ---------- Relógio ----------
volatile int8_t hora_simulada = -1;           // -1 = hora real (RTC); 0 a 23 = hora de teste (botão segurado)
uint8_t hora = 0, minuto = 0, dia_atual = 0;

// ---------- Medições ----------
float p_cargas = 0;      // W, iluminação + ventilador + jacuzzi
float p_ve = 0;          // W, + carregando (G2V), - descarregando (V2H)
float p_solar = 0, p_eolica = 0;
float p_faturada = 0;    // W, potência retirada da rede pelos ramos (sem o medidor)
float p_luz_int = 0, p_luz_ext = 0, p_luz_est = 0, p_luz_jcz = 0, p_fan = 0;  // W por circuito
float bat_res_v = 0, bat_ve_v = 0;          // tensões (média móvel)
float bat_res_pct = 0, bat_ve_pct = 0;      // níveis em %
uint8_t ve_conectado = 0;

// ---------- Energia e créditos (Eqs. 5 e 11) ----------
float energia_consumida_Wh = 0;
float energia_gerada_Wh = 0;
float saldo = SALDO_INICIAL;
float tarifa = 0;          // R$/kWh do posto atual
float fp_teorico = 1.0f;   // fator de potência do cenário (Tabela 3)
uint8_t posto = 0;         // índice do posto tarifário

// ---------- Estados ----------
// Ciclo de pré-pagamento (Paiva e Jannuzzi): estados PP_ em medidor.h
uint8_t estado_pp = PP_NORMAL;
uint32_t t_inicio_emergencia = 0;
uint32_t tempo_emergencia_ms = TEMPO_EMERGENCIA_MS;   // variável para o teste de saldo poder encurtar

// Situação da rede: estados REDE_ em medidor.h
uint8_t estado_rede = REDE_NORMAL;
uint32_t t_inicio_queda = 0;

// Pagamento simulado
#define PAG_LIVRE          0
#define PAG_AGUARDANDO     1
#define PAG_REDIRECIONANDO 2
uint8_t estado_pag = PAG_LIVRE;
uint32_t t_pagamento = 0;
float valor_recarga = 0;
uint8_t ignora_recarga = 0;   // evita repetir a mesma recarga até o Blynk zerar o V18

// Religação escalonada (uma carga por vez, a cada 2 s)
uint8_t cargas_liberadas = 6;  // 0 a 6 cargas liberadas
uint32_t t_religacao = 0;

// Proteção da fonte
uint8_t jacuzzi_bloqueada = 0;
uint32_t t_bloqueio_jacuzzi = 0;

// ---------- Comandos vindos do Blynk ----------
uint8_t cmd_solar = 0, cmd_eolica = 0;   // gerações começam desligadas; liga pelo Blynk
uint8_t cmd_luz_int = 0, cmd_luz_ext = 0, cmd_luz_jcz = 0, cmd_luz_est = 0;
uint8_t cmd_jacuzzi = 0, cmd_fan = 0;
uint8_t cmd_rede = 1;
uint8_t cmd_recarga = 0;     // V17: 0 nenhuma, 1 recarrega bateria residencial, 2 recarrega veículo (G2V)
// V19 (3 opções): quem alimenta a casa na queda de rede. 0 = bateria da casa, 1 = carro (V2H), 2 = nenhuma.
// Quando a rede cai, o medidor coloca sozinho a bateria da casa (V19 = 0);
// se no Blynk for escolhida outra opção, o comando do Blynk passa a valer.
uint8_t cmd_nobreak = 0;
uint8_t v19_pendente = 0;    // 1 = falta avisar o Blynk que o V19 voltou para 0 (bateria da casa)

// ---------- Saídas (o que vai para os GPIOs) ----------
uint8_t out_rede = 0, out_ip_in = 0, out_ip_out = 0, out_tp_in = 0, out_tp_out = 0;
uint8_t out_solar = 0, out_eolica = 0;
uint8_t out_luz_int = 0, out_luz_ext = 0, out_luz_jcz = 0, out_luz_est = 0, out_jacuzzi = 0;
uint8_t out_fan = 0;
uint8_t ip_out_anterior = 0;
uint32_t t_ultimo_key = 0;


// ---------- Comunicação ----------
uint8_t wifi_ok = 0;
uint8_t falhas_blynk = 0;    // leituras seguidas sem resposta do Blynk
uint8_t hora_sincronizada = 0;
uint16_t mensagens_hoje = 0;
char mensagem_status[40] = "Iniciando";
char mensagem_enviada[40] = "";
uint8_t envio_urgente = 1;
// últimos valores enviados (para só enviar o que mudou)
float env_saldo = -1, env_solar = -1, env_eolica = -1, env_bat_res = -1;
float env_bat_ve = -1, env_cargas = -1, env_energia = -1;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);

/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

// =====================================================================
// Funções auxiliares
// =====================================================================

// Escreve um número com casas decimais sem usar %f (o printf do STM32 não tem float).
// Exemplo: formata(texto, 12.345, 2) -> "12.35"
void formata(char *texto, float valor, int casas)
{
	int32_t inteiro, fracao, mult = 1;
	int i;
	char sinal[2] = "";

	for (i = 0; i < casas; i++) mult = mult * 10;

	if (valor < 0) {
		sinal[0] = '-'; sinal[1] = 0;
		valor = -valor;
	}
	inteiro = (int32_t)valor;
	fracao = (int32_t)((valor - inteiro) * mult + 0.5f);
	if (fracao >= mult) { inteiro++; fracao -= mult; }

	if (casas == 0) sprintf(texto, "%s%ld", sinal, (long)inteiro);
	else if (casas == 1) sprintf(texto, "%s%ld.%01ld", sinal, (long)inteiro, (long)fracao);
	else sprintf(texto, "%s%ld.%02ld", sinal, (long)inteiro, (long)fracao);
}

void escreve_mosfet(GPIO_TypeDef *porta, uint16_t pino, uint8_t ligado)
{
	if (ligado) HAL_GPIO_WritePin(porta, pino, GPIO_PIN_SET);
	else HAL_GPIO_WritePin(porta, pino, GPIO_PIN_RESET);
}

void desliga_todos_mosfets(void)
{
	out_rede = 0; out_ip_in = 0; out_ip_out = 0; out_tp_in = 0; out_tp_out = 0;
	out_solar = 0; out_eolica = 0;
	out_luz_int = 0; out_luz_ext = 0; out_luz_jcz = 0; out_luz_est = 0; out_jacuzzi = 0;
	out_fan = 0;
}

// Simula o toque curto no botão KEY do IP5310 (liga o boost): pulso baixo de 150 ms
void pulso_key_ip5310(void)
{
	HAL_GPIO_WritePin(KEY_IP5310_GPIO_Port, KEY_IP5310_Pin, GPIO_PIN_RESET);
	HAL_Delay(150);
	HAL_GPIO_WritePin(KEY_IP5310_GPIO_Port, KEY_IP5310_Pin, GPIO_PIN_SET);
	t_ultimo_key = HAL_GetTick();
}

void muda_status(const char *texto)
{
	strncpy(mensagem_status, texto, sizeof(mensagem_status) - 1);
}

// =====================================================================
// Relógio (RTC) e tabela de tarifas
// =====================================================================

void le_relogio(void)
{
	RTC_TimeTypeDef t;
	RTC_DateTypeDef d;

	// A HAL exige ler a hora e depois a data
	HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN);
	HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN);

	minuto = t.Minutes;
	if (hora_simulada >= 0) hora = hora_simulada;   // modo de teste
	else hora = t.Hours;

	// zera o contador de mensagens na virada do dia
	if (d.Date != dia_atual) {
		dia_atual = d.Date;
		mensagens_hoje = 0;
	}
}

void ajusta_relogio(uint8_t h, uint8_t m, uint8_t s, uint8_t dia, uint8_t mes, uint16_t ano)
{
	RTC_TimeTypeDef t = {0};
	RTC_DateTypeDef d = {0};

	t.Hours = h; t.Minutes = m; t.Seconds = s;
	d.Date = dia; d.Month = mes; d.Year = ano - 2000; d.WeekDay = RTC_WEEKDAY_MONDAY;
	HAL_RTC_SetTime(&hrtc, &t, RTC_FORMAT_BIN);
	HAL_RTC_SetDate(&hrtc, &d, RTC_FORMAT_BIN);
}

// Tabela 3: postos tarifários, tarifa e FP teórico por faixa de horário
#define POSTO_FORA       0
#define POSTO_GRATUITO   1
#define POSTO_INTERM     2
#define POSTO_PONTA      3

void atualiza_tarifa(void)
{
	if (hora < 6)        { posto = POSTO_FORA;     tarifa = 1.00f; fp_teorico = 0.94f; }
	else if (hora < 11)  { posto = POSTO_FORA;     tarifa = 1.00f; fp_teorico = 0.98f; }
	else if (hora < 14)  { posto = POSTO_GRATUITO; tarifa = 0.00f; fp_teorico = 0.92f; }
	else if (hora < 17)  { posto = POSTO_INTERM;   tarifa = 1.50f; fp_teorico = 0.95f; }
	else if (hora < 20)  { posto = POSTO_PONTA;    tarifa = 2.50f; fp_teorico = 0.93f; }
	else if (hora < 22)  { posto = POSTO_INTERM;   tarifa = 1.50f; fp_teorico = 0.95f; }
	else                 { posto = POSTO_FORA;     tarifa = 1.00f; fp_teorico = 0.96f; }
}

// =====================================================================
// Medições
// =====================================================================

// Lê um canal do ADC1 (conversão única)
uint32_t le_adc(uint32_t canal)
{
	ADC_ChannelConfTypeDef config = {0};
	uint32_t valor = 0;

	config.Channel = canal;
	config.Rank = 1;
	config.SamplingTime = ADC_SAMPLETIME_480CYCLES;  // tempo longo: o divisor é de 100 kOhm
	HAL_ADC_ConfigChannel(&hadc1, &config);

	HAL_ADC_Start(&hadc1);
	if (HAL_ADC_PollForConversion(&hadc1, 10) == HAL_OK) {
		valor = HAL_ADC_GetValue(&hadc1);
	}
	HAL_ADC_Stop(&hadc1);
	return valor;
}

// Converte a tensão de uma célula de lítio em porcentagem: reta de 3,0 V (0 %) até 4,2 V (100 %)
float porcentagem_bateria(float v)
{
	float pct = (v - 3.0f) / (4.2f - 3.0f) * 100.0f;
	if (pct < 0) pct = 0;
	if (pct > 100) pct = 100;
	return pct;
}

void le_baterias(void)
{
	// VREFINT_CAL: valor do ADC medido na fábrica com VDDA = 3,3 V
	uint16_t vrefint_cal = *((uint16_t *)0x1FFF7A2A);
	uint32_t adc_vref = le_adc(ADC_CHANNEL_VREFINT);
	float vdda = 3.3f;
	float v_res, v_ve;

	if (adc_vref > 0) vdda = 3.3f * vrefint_cal / adc_vref;   // tensão real do barramento de 3,3 V

	// divisor de tensão: a bateria tem FATOR_DIV vezes a tensão do pino
	v_res = le_adc(ADC_CHANNEL_1) * vdda / 4095.0f * FATOR_DIV_RES;   // PA1, baterias 18650
	v_ve  = le_adc(ADC_CHANNEL_2) * vdda / 4095.0f * FATOR_DIV_VE;    // PA2, LiPo do veículo

	// média móvel para filtrar o ruído
	if (bat_res_v == 0) bat_res_v = v_res;
	if (bat_ve_v == 0) bat_ve_v = v_ve;
	bat_res_v = 0.9f * bat_res_v + 0.1f * v_res;
	bat_ve_v  = 0.9f * bat_ve_v  + 0.1f * v_ve;

	bat_res_pct = porcentagem_bateria(bat_res_v);

	// abaixo de 1 V, o veículo está fora do wallbox
	if (bat_ve_v < 1.0f) {
		ve_conectado = 0;
		bat_ve_pct = 0;
	} else {
		ve_conectado = 1;
		bat_ve_pct = porcentagem_bateria(bat_ve_v);
	}
}

// Divide a potência de cada INA219 entre os circuitos que ele alimenta (rateio).
//   INA 0x41: iluminação interna (PA3) 50 % e externa (PA11) 50 %
//   INA 0x44: estacionamento (PB5) 42,85 %, luz da jacuzzi (PA12) 42,85 % e ventilador (PB8) 14,3 %
// Só entram na divisão os circuitos que estão ligados.
void divide_potencias(void)
{
	float peso_int = out_luz_int ? 50.0f : 0;
	float peso_ext = out_luz_ext ? 50.0f : 0;
	float soma_a = peso_int + peso_ext;

	float peso_est = out_luz_est ? 42.85f : 0;
	float peso_jcz = out_luz_jcz ? 42.85f : 0;
	float peso_fan = 14.3f * out_fan / 100.0f;	// ventilador: o peso acompanha a razão cíclica do PWM (14,3 % do ramo a 100 %)
	float soma_b = peso_est + peso_jcz + peso_fan;

	p_luz_int = 0; p_luz_ext = 0; p_luz_est = 0; p_luz_jcz = 0; p_fan = 0;

	if (soma_a > 0) {
		p_luz_int = ina_luz_a.potencia_W * peso_int / soma_a;
		p_luz_ext = ina_luz_a.potencia_W * peso_ext / soma_a;
	}
	if (soma_b > 0) {
		p_luz_est = ina_luz_b.potencia_W * peso_est / soma_b;
		p_luz_jcz = ina_luz_b.potencia_W * peso_jcz / soma_b;
		p_fan     = ina_luz_b.potencia_W * peso_fan / soma_b;
	}
}

void le_sensores(void)
{
	INA_Le(&ina_ve);
	INA_Le(&ina_luz_a);
	INA_Le(&ina_luz_b);
	INA_Le(&ina_jacuzzi);
	INA_Le(&ina_eolica);
	INA_Le(&ina_ip_in);
	INA_Le(&ina_ip_out);
	INA_Le(&ina_solar);
	INA_Le(&ina_rede);
	INA_Le(&ina_mcu);

	// INA sem nada ligado (tensão quase zero): a corrente lida é ruído, considera zero
	if (ina_ve.tensao_V < 0.5f)     { ina_ve.corrente_A = 0;     ina_ve.potencia_W = 0; }
	if (ina_solar.tensao_V < 0.5f)  { ina_solar.corrente_A = 0;  ina_solar.potencia_W = 0; }
	if (ina_eolica.tensao_V < 0.5f) { ina_eolica.corrente_A = 0; ina_eolica.potencia_W = 0; }

	p_cargas = ina_luz_a.potencia_W + ina_luz_b.potencia_W + ina_jacuzzi.potencia_W;
	divide_potencias();
	p_ve = ina_ve.potencia_W;
	p_solar = ina_solar.potencia_W;
	p_eolica = ina_eolica.potencia_W;
	if (p_solar < 0) p_solar = 0;
	if (p_eolica < 0) p_eolica = 0;

	le_baterias();
}

void verifica_calibracoes(void)
{
	INA_VerificaCalibracao(&ina_ve);
	INA_VerificaCalibracao(&ina_luz_a);
	INA_VerificaCalibracao(&ina_luz_b);
	INA_VerificaCalibracao(&ina_jacuzzi);
	INA_VerificaCalibracao(&ina_eolica);
	INA_VerificaCalibracao(&ina_ip_in);
	INA_VerificaCalibracao(&ina_ip_out);
	INA_VerificaCalibracao(&ina_solar);
	INA_VerificaCalibracao(&ina_rede);
	INA_VerificaCalibracao(&ina_mcu);
}

// =====================================================================
// Energia e créditos
// =====================================================================

// Eq. (5): E_k = E_(k-1) + P_k . dt     e     Eq. (11): C_k = C_(k-1) - T(h) . dE_k
void calcula_energia(float dt_h)
{
	float de_Wh;

	// Energia faturada: soma dos INA219 dos ramos, sem o consumo do próprio medidor.
	// Só existe retirada da rede quando o par da rede está fechado.
	p_faturada = 0;
	if (out_rede) {
		p_faturada = p_cargas;
		if (p_ve > 0) p_faturada += p_ve;                         // recarga do veículo (G2V)
		if (ina_ip_in.potencia_W > 0) p_faturada += ina_ip_in.potencia_W;  // recarga da bateria
	}

	de_Wh = p_faturada * dt_h;
	energia_consumida_Wh += de_Wh;
	energia_gerada_Wh += (p_solar + p_eolica) * dt_h;

	// débito do saldo: W do protótipo -> kW da casa (escala), Wh -> kWh (/1000)
	saldo = saldo - tarifa * (de_Wh * ESCALA_ENERGIA / 1000.0f);
}

// Guarda saldo e energia nos registradores de backup do RTC
// (mantidos no reset; mantidos sem alimentação só se houver bateria no pino VBAT)
void salva_dados(void)
{
	HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR0, 0xBEEF);
	HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR1, (uint32_t)(int32_t)(saldo * 100.0f));
	HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR2, (uint32_t)(energia_consumida_Wh * 100.0f));
	HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR3, (uint32_t)(energia_gerada_Wh * 100.0f));
}

void recupera_dados(void)
{
	if (HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR0) == 0xBEEF) {
		saldo = (int32_t)HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR1) / 100.0f;
		energia_consumida_Wh = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR2) / 100.0f;
		energia_gerada_Wh = HAL_RTCEx_BKUPRead(&hrtc, RTC_BKP_DR3) / 100.0f;
	}
}

// Máquina de estados do pré-pagamento: crédito -> alarme -> emergencial -> corte -> religação
void atualiza_prepagamento(void)
{
	switch (estado_pp) {
	case PP_NORMAL:
		if (saldo < SALDO_ALARME) {
			estado_pp = PP_ALARME;
			muda_status("Saldo baixo");
		}
		break;

	case PP_ALARME:
		if (saldo >= SALDO_ALARME) {
			estado_pp = PP_NORMAL;
			muda_status("Normal");
		} else if (saldo <= 0) {
			estado_pp = PP_EMERGENCIA;
			t_inicio_emergencia = HAL_GetTick();
			muda_status("Credito emergencial");
			envio_urgente = 1;
		}
		break;

	case PP_EMERGENCIA:
		if (saldo > 0) {
			estado_pp = PP_NORMAL;
			muda_status("Normal");
		} else if (HAL_GetTick() - t_inicio_emergencia > tempo_emergencia_ms) {
			estado_pp = PP_CORTE;
			muda_status("Corte: sem credito");
			salva_dados();
			envio_urgente = 1;
		}
		break;

	case PP_CORTE:
		if (saldo > 0) {
			estado_pp = PP_NORMAL;
			cargas_liberadas = 0;          // religação escalonada
			t_religacao = HAL_GetTick();
			muda_status("Religando cargas");
			envio_urgente = 1;
		}
		break;
	}
}

// Recarga simulada: aguardando pagamento -> redirecionando para a API -> aprovado
void atualiza_pagamento(void)
{
	char valor[12];

	if (estado_pag == PAG_AGUARDANDO && HAL_GetTick() - t_pagamento > 5000) {
		estado_pag = PAG_REDIRECIONANDO;
		t_pagamento = HAL_GetTick();
		muda_status("Redirecionando API");
		envio_urgente = 1;
	} else if (estado_pag == PAG_REDIRECIONANDO && HAL_GetTick() - t_pagamento > 4000) {
		saldo = saldo + valor_recarga;
		estado_pag = PAG_LIVRE;
		ignora_recarga = 1;
		formata(valor, valor_recarga, 2);
		sprintf(mensagem_status, "Pago: R$ %s", valor);
		salva_dados();
		tela_mudou = 1;
		envio_urgente = 1;
	}
}

// =====================================================================
// Rede: queda simulada, no-break e função desligamento
// =====================================================================

void religa_rede(void)
{
	estado_rede = REDE_NORMAL;
	cargas_liberadas = 0;              // religa uma carga por vez (blackstart)
	t_religacao = HAL_GetTick();
	muda_status("Rede religada");
	envio_urgente = 1;
}

// Função desligamento: salva tudo, avisa a plataforma e desliga todos os MOSFETs
void funcao_desligamento(const char *motivo)
{
	estado_rede = REDE_DESLIGADO;
	desliga_todos_mosfets();
	muda_status(motivo);
	salva_dados();
	envio_urgente = 1;
	tela_mudou = 1;
}

void atualiza_rede(void)
{
	static uint8_t leituras_baixas = 0;

	// Queda real da fonte: tensão do INA226 abaixo do limite em 3 leituras seguidas
	if (ina_rede.ok && out_rede && ina_rede.tensao_V < TENSAO_MIN_REDE) leituras_baixas++;
	else leituras_baixas = 0;
	if (leituras_baixas >= 3 && estado_rede == REDE_NORMAL) {
		funcao_desligamento("Queda de tensao rede");
		return;
	}

	switch (estado_rede) {
	case REDE_NORMAL:
		if (cmd_rede == 0) {                      // botão de queda no Blynk
			estado_rede = REDE_QUEDA;
			t_inicio_queda = HAL_GetTick();
			cmd_nobreak = 0;          // a bateria da casa assume sozinha
			v19_pendente = 1;         // avisa o Blynk (V19 = 0) na próxima conversa
			muda_status("Queda: nobreak ativo");
			salva_dados();
			envio_urgente = 1;
			tela_mudou = 1;
		}
		break;

	case REDE_QUEDA:
		if (cmd_rede == 1) {
			religa_rede();
			tela_mudou = 1;
		}
		break;

	case REDE_DESLIGADO:
		if (cmd_rede == 1) {                      // religação pelo Blynk
			religa_rede();
			tela_mudou = 1;
		}
		break;
	}
}

// =====================================================================
// Decisão dos MOSFETs
// =====================================================================

void decide_saidas(void)
{
	uint8_t pode_cargas = 1;

	// começa com tudo desligado e liga só o que foi pedido
	desliga_todos_mosfets();

	if (estado_rede == REDE_DESLIGADO) return;   // tudo desligado

	// ---------- Geração: manual pelo Blynk (V8 solar, V9 eólica) ----------
	out_solar = cmd_solar;
	out_eolica = cmd_eolica;

	// ---------- Corte por falta de crédito ----------
	if (estado_pp == PP_CORTE) {
		out_rede = 0;          // abre o relé de corte (par da rede)
		return;                // cargas e baterias ficam desligadas
	}

	// ---------- Fonte do barramento ----------
	if (estado_rede == REDE_QUEDA) {
		// Queda de rede: a bateria escolhida no Blynk (V19) assume o barramento
		out_rede = 0;
		if (cmd_nobreak == 0) out_ip_out = 1;                       // bateria da casa (IP5310) - automático
		if (cmd_nobreak == 1 && ve_conectado) out_tp_out = 1;       // carro (V2H, TP4333), escolhido no Blynk
		// cmd_nobreak == 2: nenhuma bateria (cortada pelo Blynk)
	} else {
		// Rede normal: recarga da bateria escolhida no Blynk (V17)
		out_rede = 1;
		if (cmd_recarga == 1) out_ip_in = 1;                        // bateria residencial
		if (cmd_recarga == 2 && ve_conectado) out_tp_in = 1;        // veículo (G2V)
	}

	// ---------- Cargas residenciais ----------
	if (!out_rede && !out_ip_out && !out_tp_out) pode_cargas = 0;   // barramento sem fonte

	if (pode_cargas) {
		out_luz_int = cmd_luz_int;
		out_luz_ext = cmd_luz_ext;
		out_luz_jcz = cmd_luz_jcz;
		out_luz_est = cmd_luz_est;
		out_jacuzzi = cmd_jacuzzi;
		out_fan     = cmd_fan;
	}

	// Jacuzzi (carga de alta potência): bloqueada durante a recarga da bateria residencial
	// e quando a corrente da fonte chega perto do limite
	if (out_ip_in) out_jacuzzi = 0;
	if (ina_rede.corrente_A > CORRENTE_MAX_REDE) {
		jacuzzi_bloqueada = 1;
		t_bloqueio_jacuzzi = HAL_GetTick();
	}
	if (jacuzzi_bloqueada && HAL_GetTick() - t_bloqueio_jacuzzi > 60000) jacuzzi_bloqueada = 0;
	if (jacuzzi_bloqueada) out_jacuzzi = 0;

	// V2H: o TP4333 fornece no máximo 1 A, então as cargas maiores são desligadas
	if (out_tp_out) {
		float i_cargas = ina_luz_a.corrente_A + ina_luz_b.corrente_A + ina_jacuzzi.corrente_A;
		out_jacuzzi = 0;
		if (i_cargas > CORRENTE_MAX_V2H) out_luz_ext = 0;
		if (i_cargas > CORRENTE_MAX_V2H + 0.3f) out_luz_est = 0;
		if (i_cargas > CORRENTE_MAX_V2H + 0.6f) out_luz_jcz = 0;
	}

	// Religação escalonada: libera uma carga a cada 2 s, evitando o pico de corrente
	if (cargas_liberadas < 6 && HAL_GetTick() - t_religacao > 2000) {
		cargas_liberadas++;
		t_religacao = HAL_GetTick();
	}
	if (cargas_liberadas < 1) out_luz_int = 0;
	if (cargas_liberadas < 2) out_luz_ext = 0;
	if (cargas_liberadas < 3) out_luz_est = 0;
	if (cargas_liberadas < 4) out_luz_jcz = 0;
	if (cargas_liberadas < 5) out_fan = 0;
	if (cargas_liberadas < 6) out_jacuzzi = 0;
}

// Intertravamentos: regras que nunca podem ser quebradas, conferidas por último
void intertravamentos(void)
{
	// IP5310: entrada e saída nunca juntas (laço bateria -> barramento -> carregador)
	if (out_ip_in && out_ip_out) out_ip_in = 0;
	// IP5310 e TP4333 nunca alimentam o barramento ao mesmo tempo
	if (out_ip_out && out_tp_out) out_tp_out = 0;
	// TP4333: entrada e saída nunca juntas
	if (out_tp_in && out_tp_out) out_tp_in = 0;
	// Recarga da bateria residencial: veículo parado (nem G2V nem V2H) e jacuzzi desligada
	if (out_ip_in) { out_tp_in = 0; out_tp_out = 0; out_jacuzzi = 0; }
	// Recarga da bateria residencial pela rede: corta as gerações solar e eólica
	// Recarga da bateria residencial pela rede: corta a solar e a eólica para a corrente
	// que entra na bateria não passar de 3 A (no Blynk, V8 e V9 ficam cinza)
	if (out_ip_in) { out_solar = 0; out_eolica = 0; }
	// Rede e baterias nunca alimentam o barramento juntas
	if (out_rede && out_ip_out) out_ip_out = 0;
	if (out_rede && out_tp_out) out_tp_out = 0;
}

// Escreve nos GPIOs: primeiro desliga, depois liga (abre antes de fechar)
void aplica_saidas(void)
{
	// 1º passo: desliga o que deve ficar desligado
	if (!out_rede)    escreve_mosfet(REDE_PORT, REDE_PIN, 0);
	if (!out_ip_out)  escreve_mosfet(IP_OUT_PORT, IP_OUT_PIN, 0);
	if (!out_ip_in)   escreve_mosfet(IP_IN_PORT, IP_IN_PIN, 0);
	if (!out_tp_out)  escreve_mosfet(TP_OUT_PORT, TP_OUT_PIN, 0);
	if (!out_tp_in)   escreve_mosfet(TP_IN_PORT, TP_IN_PIN, 0);
	if (!out_solar)   escreve_mosfet(SOLAR_PORT, SOLAR_PIN, 0);
	if (!out_eolica)  escreve_mosfet(EOLICA_PORT, EOLICA_PIN, 0);
	if (!out_luz_int) escreve_mosfet(LUZ_INT_PORT, LUZ_INT_PIN, 0);
	if (!out_luz_ext) escreve_mosfet(LUZ_EXT_PORT, LUZ_EXT_PIN, 0);
	if (!out_luz_jcz) escreve_mosfet(LUZ_JCZ_PORT, LUZ_JCZ_PIN, 0);
	if (!out_luz_est) escreve_mosfet(LUZ_EST_PORT, LUZ_EST_PIN, 0);
	if (!out_jacuzzi) escreve_mosfet(JACUZZI_PORT, JACUZZI_PIN, 0);
	HAL_Delay(5);

	// 2º passo: liga o que deve ficar ligado
	if (out_rede)    escreve_mosfet(REDE_PORT, REDE_PIN, 1);
	if (out_ip_out)  escreve_mosfet(IP_OUT_PORT, IP_OUT_PIN, 1);
	if (out_ip_in)   escreve_mosfet(IP_IN_PORT, IP_IN_PIN, 1);
	if (out_tp_out)  escreve_mosfet(TP_OUT_PORT, TP_OUT_PIN, 1);
	if (out_tp_in)   escreve_mosfet(TP_IN_PORT, TP_IN_PIN, 1);
	if (out_solar)   escreve_mosfet(SOLAR_PORT, SOLAR_PIN, 1);
	if (out_eolica)  escreve_mosfet(EOLICA_PORT, EOLICA_PIN, 1);
	if (out_luz_int) escreve_mosfet(LUZ_INT_PORT, LUZ_INT_PIN, 1);
	if (out_luz_ext) escreve_mosfet(LUZ_EXT_PORT, LUZ_EXT_PIN, 1);
	if (out_luz_jcz) escreve_mosfet(LUZ_JCZ_PORT, LUZ_JCZ_PIN, 1);
	if (out_luz_est) escreve_mosfet(LUZ_EST_PORT, LUZ_EST_PIN, 1);
	if (out_jacuzzi) escreve_mosfet(JACUZZI_PORT, JACUZZI_PIN, 1);

	// Ventilador: D = CCR / (ARR + 1), com ARR = 99 -> CCR = % (Eq. 12)
	__HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, out_fan);

	// IP5310: quando a saída é conectada, gera o toque no KEY para ligar o boost.
	// Se o boost entrou em repouso (corrente quase zero), repete o toque a cada 10 s.
	if (out_ip_out && !ip_out_anterior) {
		HAL_Delay(50);
		pulso_key_ip5310();
	} else if (out_ip_out && ina_ip_out.corrente_A < 0.02f && HAL_GetTick() - t_ultimo_key > 10000) {
		pulso_key_ip5310();
	}
	ip_out_anterior = out_ip_out;
}

// =====================================================================
// Display (mostrador doméstico - IHD)
// =====================================================================

// Escreve uma linha inteira (22 caracteres), apagando o que sobrou da anterior
void linha_display(uint8_t linha, const char *texto, uint16_t cor)
{
	char buf[23];
	int i, n = strlen(texto);

	for (i = 0; i < 22; i++) {
		if (i < n) buf[i] = texto[i];
		else buf[i] = ' ';
	}
	buf[22] = 0;
	ST7735_Texto(1, 2 + linha * 12, buf, cor, COR_PRETO, 1);
}

void atualiza_display(void)
{
	char t[40], a[12], b[12];
	uint16_t cor_posto;
	const char *nome_posto;

	if (tela_mudou) {
		ST7735_PreencheTela(COR_PRETO);
		tela_mudou = 0;
	}

	// ---------- Telas de evento (têm prioridade) ----------
	if (estado_rede == REDE_DESLIGADO) {
		linha_display(1, "  SISTEMA DESLIGADO", COR_VERMELHO);
		linha_display(3, mensagem_status, COR_BRANCO);
		linha_display(5, "Dados salvos e", COR_BRANCO);
		linha_display(6, "enviados a Copel", COR_BRANCO);
		linha_display(8, "Aguardando religacao", COR_AMARELO);
		return;
	}
	if (estado_rede == REDE_QUEDA) {
		uint32_t passou_s = (HAL_GetTick() - t_inicio_queda) / 1000;
		uint32_t resta_s = 0;
		if (passou_s < 1800) resta_s = 1800 - passou_s;   // 30 min (apenas mensagem)

		linha_display(0, "  QUEDA DE ENERGIA", COR_VERMELHO);
		if (out_ip_out) linha_display(2, "Nobreak: bateria res.", COR_AMARELO);
		else if (out_tp_out) linha_display(2, "Nobreak: veiculo V2H", COR_AMARELO);
		else if (cmd_nobreak == 2) linha_display(2, "Baterias cortadas", COR_VERMELHO);
		else linha_display(2, "Carro desconectado", COR_VERMELHO);
		sprintf(t, "Desligamento em %02lu:%02lu", (unsigned long)(resta_s / 60), (unsigned long)(resta_s % 60));
		linha_display(3, t, COR_BRANCO);
		formata(a, bat_res_pct, 0);
		formata(b, bat_ve_pct, 0);
		sprintf(t, "Bat res %s%%  VE %s%%", a, b);
		linha_display(5, t, COR_BRANCO);
		formata(a, p_cargas, 2);
		sprintf(t, "Cargas %s W", a);
		linha_display(6, t, COR_BRANCO);
		linha_display(8, "Aguardando religacao", COR_CIANO);
		linha_display(9, "pela distribuidora", COR_CIANO);
		return;
	}
	if (estado_pag != PAG_LIVRE) {
		formata(a, valor_recarga, 2);
		linha_display(1, "  RECARGA PRE-PAGA", COR_CIANO);
		sprintf(t, "Valor: R$ %s", a);
		linha_display(3, t, COR_BRANCO);
		if (estado_pag == PAG_AGUARDANDO) linha_display(5, "Aguardando pagamento", COR_AMARELO);
		else linha_display(5, "Redirecionando API", COR_AMARELO);
		linha_display(6, "(simulacao)", COR_CINZA);
		return;
	}

	// ---------- Cabeçalho: hora e posto tarifário com sua cor ----------
	if (posto == POSTO_GRATUITO)     { cor_posto = COR_VERDE;    nome_posto = "GRATUITO"; }
	else if (posto == POSTO_FORA)    { cor_posto = COR_AZUL;     nome_posto = "FORA PONTA"; }
	else if (posto == POSTO_INTERM)  { cor_posto = COR_AMARELO;  nome_posto = "INTERMED."; }
	else                             { cor_posto = COR_VERMELHO; nome_posto = "PONTA"; }

	sprintf(t, "%02d:%02d%s %s", hora, minuto, (hora_simulada >= 0) ? "S" : " ", wifi_ok ? "WiFi" : "----");
	linha_display(0, t, COR_BRANCO);

	formata(a, tarifa, 2);
	sprintf(t, "%-10s R$%s/kWh", nome_posto, a);
	ST7735_Texto(1, 14, t, COR_PRETO, cor_posto, 1);

	// ---------- Telas trocadas pelo botão PA15 ----------
	switch (tela) {
	case 0: // Resumo
		formata(a, saldo, 2);
		sprintf(t, "Saldo R$ %s", a);
		linha_display(2, t, (estado_pp == PP_NORMAL) ? COR_VERDE : COR_VERMELHO);
		if (estado_pp == PP_ALARME) linha_display(3, "Alarme: saldo baixo", COR_AMARELO);
		else if (estado_pp == PP_EMERGENCIA) linha_display(3, "Credito emergencial", COR_LARANJA);
		else if (estado_pp == PP_CORTE) linha_display(3, "CORTE: recarregue", COR_VERMELHO);
		else linha_display(3, "Credito OK", COR_VERDE);
		formata(a, fp_teorico, 2);
		sprintf(t, "FP %s indutivo", a);
		linha_display(4, t, COR_BRANCO);
		formata(a, p_faturada, 2);
		sprintf(t, "Rede: %s W", a);
		linha_display(5, t, COR_BRANCO);
		formata(a, p_solar + p_eolica, 2);
		sprintf(t, "Geracao: %s W", a);
		linha_display(6, t, COR_BRANCO);
		linha_display(8, mensagem_status, COR_CINZA);
		break;

	case 1: // Consumo por circuito
		formata(a, p_luz_int, 2);   sprintf(t, "Luz interna %s W", a);  linha_display(2, t, COR_BRANCO);
		formata(a, p_luz_ext, 2);   sprintf(t, "Luz externa %s W", a);  linha_display(3, t, COR_BRANCO);
		formata(a, p_luz_est, 2);   sprintf(t, "Estacionam. %s W", a);  linha_display(4, t, COR_BRANCO);
		formata(a, p_luz_jcz, 2);   sprintf(t, "Luz jacuzzi %s W", a);  linha_display(5, t, COR_BRANCO);
		formata(a, p_fan, 2);       sprintf(t, "Ventilador  %s W", a);  linha_display(6, t, COR_BRANCO);
		formata(a, ina_jacuzzi.potencia_W, 2); sprintf(t, "Jacuzzi     %s W", a); linha_display(7, t, COR_BRANCO);
		formata(a, p_cargas, 2);    sprintf(t, "Total       %s W", a);  linha_display(8, t, COR_AMARELO);
		formata(a, energia_consumida_Wh, 2); sprintf(t, "Energia     %s Wh", a); linha_display(9, t, COR_BRANCO);
		break;

	case 2: // Produção
		linha_display(2, "PRODUCAO (envio Copel)", COR_CIANO);
		formata(a, p_solar, 2);
		sprintf(t, "Solar   %s W %s", a, out_solar ? "" : (cmd_solar && out_ip_in) ? "(rec.)" : "(off)");
		linha_display(3, t, COR_BRANCO);
		formata(a, p_eolica, 2);
		sprintf(t, "Eolica  %s W %s", a, out_eolica ? "" : (cmd_eolica && out_ip_in) ? "(rec.)" : "(off)");
		linha_display(4, t, COR_BRANCO);
		formata(a, p_solar + p_eolica, 2);
		sprintf(t, "Total   %s W", a);
		linha_display(5, t, COR_AMARELO);
		formata(a, energia_gerada_Wh, 2);
		sprintf(t, "Energia %s Wh", a);
		linha_display(7, t, COR_BRANCO);
		break;

	case 3: // Baterias
		linha_display(2, "BATERIAS", COR_CIANO);
		formata(a, bat_res_pct, 0);
		formata(b, bat_res_v, 2);
		sprintf(t, "Residencial %s%% %sV", a, b);
		linha_display(3, t, COR_BRANCO);
		if (out_ip_in) linha_display(4, " carregando (rede)", COR_VERDE);
		else if (out_ip_out) linha_display(4, " alimentando a casa", COR_AMARELO);
		else linha_display(4, " em espera", COR_CINZA);
		if (ve_conectado) {
			formata(a, bat_ve_pct, 0);
			formata(b, bat_ve_v, 2);
			sprintf(t, "Veiculo %s%% %sV", a, b);
		} else {
			sprintf(t, "Veiculo desconectado");
		}
		linha_display(6, t, COR_BRANCO);
		formata(a, p_ve, 2);
		if (out_tp_in) sprintf(t, " G2V %s W", a);
		else if (out_tp_out) sprintf(t, " V2H %s W", a);
		else sprintf(t, " parado");
		linha_display(7, t, COR_BRANCO);
		break;
	}
}

// =====================================================================
// Blynk (supervisão remota, como o SCADA da distribuidora)
// =====================================================================

// Lê os comandos (leitura não consome mensagens do plano gratuito)
void blynk_le_comandos(void)
{
	float v;

	if (!Blynk_Le("V8&V9&V10&V11&V12&V13&V14&V15&V16&V17&V18&V19")) {
		// 3 leituras seguidas sem resposta: considera sem internet ("----" no display)
		if (falhas_blynk < 255) falhas_blynk++;
		if (falhas_blynk >= 3) wifi_ok = 0;
		return;
	}
	falhas_blynk = 0;
	wifi_ok = 1;      // respondeu: internet ok

	if (Blynk_ValorPino("V8", &v))  cmd_solar   = (v > 0.5f);
	if (Blynk_ValorPino("V9", &v))  cmd_eolica  = (v > 0.5f);
	if (Blynk_ValorPino("V10", &v)) cmd_luz_int = (v > 0.5f);
	if (Blynk_ValorPino("V11", &v)) cmd_luz_ext = (v > 0.5f);
	if (Blynk_ValorPino("V12", &v)) cmd_luz_jcz = (v > 0.5f);
	if (Blynk_ValorPino("V13", &v)) cmd_luz_est = (v > 0.5f);
	if (Blynk_ValorPino("V14", &v)) cmd_jacuzzi = (v > 0.5f);
	if (Blynk_ValorPino("V15", &v)) {
		if (v < 0) v = 0;
		if (v > 100) v = 100;
		cmd_fan = (uint8_t)v;
	}
	if (Blynk_ValorPino("V16", &v)) cmd_rede = (v > 0.5f);
	if (Blynk_ValorPino("V17", &v)) cmd_recarga = (uint8_t)v;    // 0 nenhuma, 1 residencial, 2 veículo
	// V19 só é lido depois que o Blynk recebeu o "V19 = 0" da queda (senão valeria a escolha antiga)
	if (!v19_pendente && Blynk_ValorPino("V19", &v)) {
		if (v < 0.5f) cmd_nobreak = 0;          // casa
		else if (v < 1.5f) cmd_nobreak = 1;     // carro
		else cmd_nobreak = 2;                   // nenhuma
	}

	// Recarga: um valor maior que zero no V18 inicia o pagamento simulado
	if (Blynk_ValorPino("V18", &v)) {
		if (v <= 0) ignora_recarga = 0;
		else if (!ignora_recarga && estado_pag == PAG_LIVRE) {
			valor_recarga = v;
			estado_pag = PAG_AGUARDANDO;
			t_pagamento = HAL_GetTick();
			muda_status("Aguardando pagamento");
			envio_urgente = 1;
			tela_mudou = 1;
		}
	}

}

// Acrescenta "Vx=valor" na lista de envio se o valor mudou mais que a tolerância
void adiciona_se_mudou(char *lista, uint8_t *quantidade, const char *pino,
                       float valor, float *ultimo, float tolerancia, int casas)
{
	char num[14], item[24];
	float diferenca = valor - *ultimo;

	if (diferenca < 0) diferenca = -diferenca;
	if (diferenca < tolerancia) return;

	formata(num, valor, casas);
	sprintf(item, "%s%s=%s", (*quantidade > 0) ? "&" : "", pino, num);
	strcat(lista, item);
	*quantidade = *quantidade + 1;
	*ultimo = valor;
}

// Envia os dados que mudaram. Cada valor enviado conta como uma mensagem no Blynk.
void blynk_envia_dados(void)
{
	char lista[300] = "";
	uint8_t n = 0;
	uint8_t i, j;

	if (mensagens_hoje >= LIMITE_MSG_DIA) return;   // trava de segurança do plano gratuito

	adiciona_se_mudou(lista, &n, "V0", saldo, &env_saldo, 0.01f, 2);
	adiciona_se_mudou(lista, &n, "V1", p_solar, &env_solar, 0.05f, 2);
	adiciona_se_mudou(lista, &n, "V2", p_eolica, &env_eolica, 0.05f, 2);
	adiciona_se_mudou(lista, &n, "V3", bat_res_pct, &env_bat_res, 1.0f, 0);
	adiciona_se_mudou(lista, &n, "V4", bat_ve_pct, &env_bat_ve, 1.0f, 0);
	adiciona_se_mudou(lista, &n, "V5", p_cargas, &env_cargas, 0.1f, 2);
	adiciona_se_mudou(lista, &n, "V7", energia_consumida_Wh, &env_energia, 0.01f, 2);

	// Mensagem de status (V6): troca os espaços por %20 para caber no endereço
	if (strcmp(mensagem_status, mensagem_enviada) != 0) {
		char item[80];
		j = 0;
		if (n > 0) item[j++] = '&';
		item[j++] = 'V'; item[j++] = '6'; item[j++] = '=';
		for (i = 0; mensagem_status[i] != 0 && j < 75; i++) {
			if (mensagem_status[i] == ' ') { item[j++] = '%'; item[j++] = '2'; item[j++] = '0'; }
			else if (mensagem_status[i] == '$') { item[j++] = '%'; item[j++] = '2'; item[j++] = '4'; }
			else if (mensagem_status[i] == ':') { item[j++] = '%'; item[j++] = '3'; item[j++] = 'A'; }
			else item[j++] = mensagem_status[i];
		}
		item[j] = 0;
		strcat(lista, item);
		n++;
		strcpy(mensagem_enviada, mensagem_status);
	}

	// Pagamento aprovado: zera o campo de recarga no aplicativo
	if (ignora_recarga) {
		strcat(lista, (n > 0) ? "&V18=0" : "V18=0");
		n++;
	}

	if (n == 0) return;   // nada mudou, nada é enviado

	if (Blynk_Envia(lista)) {
		mensagens_hoje += n;
	} else {
		// falhou: força o reenvio de tudo na próxima vez
		env_saldo = -1; env_solar = -1; env_eolica = -1; env_bat_res = -1;
		env_bat_ve = -1; env_cargas = -1; env_energia = -1;
		mensagem_enviada[0] = 0;
	}
}

// Deixa cinza (desabilitado) no aplicativo o que não pode ser usado no momento:
//   rede normal               -> V19 (no-break) cinza, V17 (recarga) liberado
//   queda                     -> V17 (recarga) cinza, V19 (no-break) liberado
//   recarga da bateria da casa -> V8 (solar) e V9 (eólica) cinza: cortadas mesmo em ON
// Só conversa com o Blynk quando alguma situação muda.
void blynk_atualiza_widgets(void)
{
	static int8_t ultimo_queda = -1, ultimo_corte = -1;
	int8_t queda = (estado_rede == REDE_QUEDA);
	int8_t corte_geracao = out_ip_in;      // recarga pela rede em andamento

	// Queda de rede: o V19 volta para "bateria da casa" no aplicativo
	if (v19_pendente) {
		if (Blynk_Envia("V19=0")) {
			v19_pendente = 0;
			mensagens_hoje++;
		}
	}

	if (queda != ultimo_queda) {
		if (Blynk_Propriedade("v19", "isDisabled", queda ? "false" : "true") &&
		    Blynk_Propriedade("v17", "isDisabled", queda ? "true" : "false")) ultimo_queda = queda;
	}

	if (corte_geracao != ultimo_corte) {
		const char *cinza = corte_geracao ? "true" : "false";
		if (Blynk_Propriedade("v8", "isDisabled", cinza) &&
		    Blynk_Propriedade("v9", "isDisabled", cinza)) ultimo_corte = corte_geracao;
	}
}

// Botão PA15, lido a cada 1 ms pelo SysTick (chamada no stm32f4xx_it.c).
//   toque curto (menos de 1 s)  -> troca a tela
//   segurar                     -> depois de 1 s, +1 h e mais +1 h a cada 1 s enquanto segura
//                                  (a hora aparece na tela uma por uma, com "S" ao lado)
//   10 s depois de soltar        -> volta sozinho para a hora real
void botao_tick(void)
{
	static uint16_t ms_apertado = 0;
	static uint8_t avancou = 0;        // 1 = este aperto já avançou a hora (não troca a tela ao soltar)
	static uint16_t ms_sem_mexer = 0;

	if (modo_teste) return;   // nos testes (testes.c) o botão é lido pela função de teste

	if (HAL_GPIO_ReadPin(BTN_TELA_GPIO_Port, BTN_TELA_Pin) == GPIO_PIN_RESET) {
		ms_sem_mexer = 0;
		if (ms_apertado < 60000) {
			ms_apertado++;
			// a cada 1 s segurado: +1 h (em 1 s, 2 s, 3 s...)
			if (ms_apertado % 1000 == 0) {
				if (hora_simulada < 0) hora_simulada = hora;
				hora_simulada = (hora_simulada + 1) % 24;
				hora = hora_simulada;
				avancou = 1;
				tela_mudou = 1;       // redesenha já (também durante a conversa com o Blynk)
			}
		}
	} else {
		// soltou depois de um toque curto: troca a tela
		if (ms_apertado >= 50 && !avancou) {
			tela = (tela + 1) % N_TELAS;
			tela_mudou = 1;
		}
		ms_apertado = 0;
		avancou = 0;

		// hora simulada: 10 s depois de soltar, volta para a hora real
		if (hora_simulada >= 0) {
			ms_sem_mexer++;
			if (ms_sem_mexer >= 10000) {
				hora_simulada = -1;
				ms_sem_mexer = 0;
				tela_mudou = 1;
			}
		} else {
			ms_sem_mexer = 0;
		}
	}
}

// Redesenha a tela quando o botão pediu (tela_mudou = 1).
// Chamada pelo laço principal e também enquanto o ESP está respondendo ao Blynk.
uint8_t display_liberado = 0;   // 1 = o boot terminou e as telas do medidor podem ser desenhadas

void atualiza_tela_se_mudou(void)
{
	if (!display_liberado || !tela_mudou) return;
	le_relogio();        // hora real ou simulada
	atualiza_tarifa();   // posto e cor do cabeçalho na hora certa
	atualiza_display();
}

// Chamada pelo esp_blynk.c enquanto espera a resposta do ESP
void ESP_Espera(void)
{
	atualiza_tela_se_mudou();
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

	uint32_t t_medicao = 0, t_leitura_blynk = 0, t_envio_blynk = 0, t_wifi = 0;
	uint32_t t_salva = 0, t_calibracao = 0, t_ntp = 0;
	uint32_t agora;
	float dt_h;

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_RTC_Init();
  MX_TIM4_Init();
  MX_ADC1_Init();
  MX_I2C1_Init();
  MX_I2C2_Init();
  MX_I2C3_Init();
  MX_SPI2_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */

	// Segurança: todos os MOSFETs começam desligados (os GPIOs já iniciam em nível baixo)
	desliga_todos_mosfets();
	aplica_saidas();

	// PWM do ventilador (TIM4 canal 3, PB8), começa com razão cíclica 0 %
	HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_3);
	__HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, 0);

	// Display: tela de apresentação (também serve para conferir as cores)
	ST7735_Inicia();
	ST7735_Texto(3, 10, "SMART METER", COR_BRANCO, COR_PRETO, 2);
	ST7735_Texto(10, 40, "Microrrede CC", COR_CIANO, COR_PRETO, 1);
	ST7735_Texto(10, 56, "por Dafne Bruno", COR_BRANCO, COR_PRETO, 1);
	ST7735_Texto(10, 80, "VERMELHO", COR_VERMELHO, COR_PRETO, 1);
	ST7735_Texto(10, 92, "VERDE", COR_VERDE, COR_PRETO, 1);
	ST7735_Texto(10, 104, "AZUL", COR_AZUL, COR_PRETO, 1);

	// Monitores de corrente: escreve configuração e calibração (CAL)
	INA_Inicia(&ina_ve);
	INA_Inicia(&ina_luz_a);
	INA_Inicia(&ina_luz_b);
	INA_Inicia(&ina_jacuzzi);
	INA_Inicia(&ina_eolica);
	INA_Inicia(&ina_ip_in);
	INA_Inicia(&ina_ip_out);
	INA_Inicia(&ina_solar);
	INA_Inicia(&ina_rede);
	INA_Inicia(&ina_mcu);

	// Botão PA15 como entrada com pull-up (não depende da configuração do .ioc)
	{
		GPIO_InitTypeDef g = {0};
		g.Pin = BTN_TELA_Pin;
		g.Mode = GPIO_MODE_INPUT;
		g.Pull = GPIO_PULLUP;
		HAL_GPIO_Init(BTN_TELA_GPIO_Port, &g);

	}

#if MODO_TESTE == 1
	teste_mosfets();      // testes.c: não volta para o medidor
#elif MODO_TESTE == 2
	teste_saldo();        // testes.c: não volta para o medidor
#endif

	// Saldo e energia guardados antes do último reset
	recupera_dados();

	// Wi-Fi e hora da internet
	ESP_Inicia();
	ST7735_Texto(10, 116, "Conectando Wi-Fi...", COR_AMARELO, COR_PRETO, 1);
	wifi_ok = ESP_ConectaWiFi();
	t_wifi = HAL_GetTick();

	// Depois do reset: sempre a hora real, buscada na internet (tenta por até 10 s)
	hora_simulada = -1;
	if (wifi_ok) {
		uint8_t h, m, s, d, me;
		uint16_t an;
		int tentativa;
		for (tentativa = 0; tentativa < 10 && !hora_sincronizada; tentativa++) {
			if (ESP_LeHoraNTP(&h, &m, &s, &d, &me, &an)) {
				ajusta_relogio(h, m, s, d, me, an);
				hora_sincronizada = 1;
			} else {
				HAL_Delay(1000);
			}
		}
	}

	// primeira leitura das baterias e dos comandos antes de ligar qualquer coisa
	le_sensores();
	if (wifi_ok) blynk_le_comandos();

	// Religação inicial escalonada: fecha a rede e libera uma carga a cada 2 s
	religa_rede();
	muda_status("Normal");

	// Limpa a tela de vez antes de começar (reinicia o display e apaga tudo)
	ST7735_Inicia();
	tela_mudou = 1;
	display_liberado = 1;

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */

	  agora = HAL_GetTick();

	  		// ---------- A cada 1 s: medição, energia, decisões e display ----------
	  		if (agora - t_medicao >= 1000) {
	  			dt_h = (agora - t_medicao) / 3600000.0f;   // intervalo em horas
	  			if (t_medicao == 0) dt_h = 0;
	  			t_medicao = agora;

	  			le_relogio();
	  			atualiza_tarifa();
	  			le_sensores();
	  			calcula_energia(dt_h);
	  			atualiza_prepagamento();
	  			atualiza_pagamento();
	  			atualiza_rede();
	  			decide_saidas();
	  			intertravamentos();
	  			aplica_saidas();
	  			atualiza_display();
	  		}

	  		// troca de tela ou de hora pelo botão: atualiza na hora
	  		atualiza_tela_se_mudou();
			// ---------- Display: reinicia 5 s depois de ligar e reforça a cada 5 s ----------
			{
				static uint8_t reiniciou = 0;
				static uint32_t t_reforco = 0;
				if (!reiniciou && agora > 5000) {
					reiniciou = 1;
					ST7735_Inicia();          // garante a tela limpa depois de um reset
					tela_mudou = 1;
				}
				if (agora - t_reforco >= 5000) {
					t_reforco = agora;
					ST7735_Reforca();         // se a tela ficou branca ou girou, volta sozinha
				}
			}

	  		// ---------- A cada 3 s: lê os botões do Blynk ----------
	  		if (wifi_ok && agora - t_leitura_blynk >= INTERVALO_LEITURA_MS) {
	  			t_leitura_blynk = agora;
	  			blynk_le_comandos();
	  			blynk_atualiza_widgets();
	  		}

	  		// ---------- A cada 5 min, ou num evento: envia os dados ----------
	  		if (wifi_ok && (envio_urgente || agora - t_envio_blynk >= INTERVALO_ENVIO_MS)) {
	  			t_envio_blynk = agora;
	  			envio_urgente = 0;
	  			blynk_envia_dados();
	  		}

	  		// ---------- Sem internet: tenta de novo a cada 1 min ----------
	  		// O ESP volta sozinho para o hotspot quando ele reaparece; basta testar o Blynk.
	  		// Se em 5 tentativas não voltar, conecta de novo do zero (leva alguns segundos).
	  		if (!wifi_ok && agora - t_wifi >= INTERVALO_WIFI_MS) {
	  			static uint8_t tentativas = 0;
	  			t_wifi = agora;
	  			tentativas++;
	  			blynk_le_comandos();
	  			if (!wifi_ok && tentativas >= 5) {
	  				tentativas = 0;
	  				wifi_ok = ESP_ConectaWiFi();
	  			}
	  			if (wifi_ok) tentativas = 0;
	  		}

	  		// ---------- Hora da internet (até conseguir, depois a cada 6 h) ----------
	  		if (wifi_ok && (agora - t_ntp >= (hora_sincronizada ? 21600000UL : 30000UL))) {
	  			uint8_t h, m, s, d, me;
	  			uint16_t an;
	  			t_ntp = agora;
	  			if (ESP_LeHoraNTP(&h, &m, &s, &d, &me, &an)) {
	  				ajusta_relogio(h, m, s, d, me, an);
	  				hora_sincronizada = 1;
	  			}
	  		}

	  		// ---------- A cada 1 min: salva os dados; a cada 10 s: confere os INA ----------
	  		if (agora - t_salva >= 60000) {
	  			t_salva = agora;
	  			salva_dados();
	  		}
	  		if (agora - t_calibracao >= 10000) {
	  			t_calibracao = agora;
	  			verifica_calibracoes();
	  		}
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE|RCC_OSCILLATORTYPE_LSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.LSEState = RCC_LSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 25;
  RCC_OscInitStruct.PLL.PLLN = 200;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
