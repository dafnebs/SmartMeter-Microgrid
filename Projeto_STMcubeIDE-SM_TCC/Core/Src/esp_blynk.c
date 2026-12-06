/* esp_blynk.c - comandos AT para o ESP8266 e requisições HTTP para o Blynk */
#include "esp_blynk.h"
#include "usart.h"
#include "credenciais.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

char resposta_esp[TAMANHO_RX];     // tudo o que o ESP responde fica aqui
static volatile uint16_t pos_rx = 0;
static uint8_t byte_rx;             // byte recebido pela interrupção
static char requisicao[700];        // texto da requisição HTTP

// ---------- recepção pela interrupção da USART1 ----------

void ESP_Inicia(void)
{
	pos_rx = 0;
	resposta_esp[0] = 0;
	HAL_UART_Receive_IT(&huart1, &byte_rx, 1);  // recebe 1 byte por vez
}

// Chamada pela HAL a cada byte recebido
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
	if (huart->Instance == USART1) {
		if (pos_rx < TAMANHO_RX - 1) {
			resposta_esp[pos_rx] = byte_rx;
			pos_rx++;
			resposta_esp[pos_rx] = 0;   // mantém o texto sempre terminado em zero
		}
		HAL_UART_Receive_IT(&huart1, &byte_rx, 1);  // prepara o próximo byte
	}
}

// Se acontecer erro de recepção (por exemplo, overrun), volta a receber
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
	if (huart->Instance == USART1) {
		HAL_UART_Receive_IT(&huart1, &byte_rx, 1);
	}
}

static void limpa_resposta(void)
{
	__disable_irq();
	pos_rx = 0;
	resposta_esp[0] = 0;
	__enable_irq();
}

// Chamada sem parar enquanto o código espera o ESP responder.
// O main.c usa para redesenhar o display quando o botão é tocado.
// "__weak": se o main.c não tiver essa função, usa esta vazia.
__weak void ESP_Espera(void)
{
}
// Espera aparecer um texto na resposta. Retorna 1 se apareceu, 0 se deu erro ou tempo esgotado.
static uint8_t espera_texto(const char *espera, uint32_t timeout_ms)
{
	uint32_t inicio = HAL_GetTick();

	while (HAL_GetTick() - inicio < timeout_ms) {
			ESP_Espera();
			if (strstr(resposta_esp, espera) != NULL) return 1;
			if (strstr(resposta_esp, "ERROR") != NULL) return 0;
			if (strstr(resposta_esp, "FAIL") != NULL) return 0;
		}
	return 0;
}

// Envia um comando AT (o \r\n é colocado aqui) e espera a resposta indicada
uint8_t ESP_ComandoAT(const char *comando, const char *espera, uint32_t timeout_ms)
{
	limpa_resposta();
	HAL_UART_Transmit(&huart1, (uint8_t *)comando, strlen(comando), 100);
	HAL_UART_Transmit(&huart1, (uint8_t *)"\r\n", 2, 10);
	return espera_texto(espera, timeout_ms);
}

// ---------- Wi-Fi ----------

uint8_t ESP_ConectaWiFi(void)
{
	char cmd[120];

	if (!ESP_ComandoAT("AT", "OK", 1000)) {
		ESP_ComandoAT("AT+RST", "ready", 5000);   // tenta reiniciar o ESP uma vez
		if (!ESP_ComandoAT("AT", "OK", 1000)) return 0;
	}
	ESP_ComandoAT("ATE0", "OK", 1000);           // desliga o eco dos comandos
	ESP_ComandoAT("AT+CWMODE=1", "OK", 1000);    // modo estação (cliente da rede Wi-Fi)
	ESP_ComandoAT("AT+CIPMUX=0", "OK", 1000);    // uma conexão por vez
#if USAR_SSL
	ESP_ComandoAT("AT+CIPSSLSIZE=4096", "OK", 1000);
#endif

	sprintf(cmd, "AT+CWJAP=\"%s\",\"%s\"", WIFI_NOME, WIFI_SENHA);
	if (!ESP_ComandoAT(cmd, "OK", 20000)) return 0;

	// Configura o relógio da internet (NTP), fuso de Brasília (-3)
	ESP_ComandoAT("AT+CIPSNTPCFG=1,-3,\"pool.ntp.org\"", "OK", 2000);
	return 1;
}

// Lê a hora da internet. Retorna 1 se conseguiu.
// Resposta esperada: +CIPSNTPTIME:Tue Nov 24 18:35:00 2026
uint8_t ESP_LeHoraNTP(uint8_t *hora, uint8_t *minuto, uint8_t *segundo,
                      uint8_t *dia, uint8_t *mes, uint16_t *ano)
{
	const char *meses = "JanFebMarAprMayJunJulAugSepOctNovDec";
	char semana[4], nome_mes[4];
	int d, h, m, s, a;
	char *p;
	char *achou;

	if (!ESP_ComandoAT("AT+CIPSNTPTIME?", "OK", 2000)) return 0;

	p = strstr(resposta_esp, "+CIPSNTPTIME:");
	if (p == NULL) return 0;
	p += 13;

	if (sscanf(p, "%3s %3s %d %d:%d:%d %d", semana, nome_mes, &d, &h, &m, &s, &a) != 7) return 0;
	if (a < 2025) return 0;   // ainda não sincronizou (o ESP devolve 1970)

	achou = strstr(meses, nome_mes);
	if (achou == NULL) return 0;

	*mes = (achou - meses) / 3 + 1;
	*dia = d; *hora = h; *minuto = m; *segundo = s; *ano = a;
	return 1;
}

// ---------- HTTP ----------

// Faz um GET no servidor do Blynk. A resposta completa fica em resposta_esp.
static uint8_t requisicao_http(const char *caminho)
{
	char cmd[100];
	uint16_t tamanho;

#if USAR_SSL
	sprintf(cmd, "AT+CIPSTART=\"SSL\",\"%s\",443", BLYNK_SERVIDOR);
#else
	sprintf(cmd, "AT+CIPSTART=\"TCP\",\"%s\",80", BLYNK_SERVIDOR);
#endif
	if (!ESP_ComandoAT(cmd, "OK", 6000)) {
		ESP_ComandoAT("AT+CIPCLOSE", "OK", 1000);
		return 0;
	}

	tamanho = snprintf(requisicao, sizeof(requisicao),
			"GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n",
			caminho, BLYNK_SERVIDOR);

	sprintf(cmd, "AT+CIPSEND=%d", tamanho);
	if (!ESP_ComandoAT(cmd, ">", 2000)) {
		ESP_ComandoAT("AT+CIPCLOSE", "OK", 1000);
		return 0;
	}

	limpa_resposta();
	HAL_UART_Transmit(&huart1, (uint8_t *)requisicao, tamanho, 500);

	// o servidor responde e fecha a conexão ("CLOSED")
	espera_texto("CLOSED", 6000);

	if (strstr(resposta_esp, " 200 ") != NULL) return 1;   // HTTP/1.1 200 OK
	return 0;
}

// Envia valores para o Blynk. Exemplo de parametros: "V0=12.50&V3=80"
uint8_t Blynk_Envia(const char *parametros)
{
	static char caminho[400];
	snprintf(caminho, sizeof(caminho), "/external/api/batch/update?token=%s&%s",
			BLYNK_TOKEN, parametros);
	return requisicao_http(caminho);
}

// Lê vários pinos de uma vez. Exemplo de pinos: "V8&V9&V10"
// Resposta do Blynk: {"V8":1,"V9":0,"V10":1}
uint8_t Blynk_Le(const char *pinos)
{
	static char caminho[300];
	snprintf(caminho, sizeof(caminho), "/external/api/get?token=%s&%s", BLYNK_TOKEN, pinos);
	return requisicao_http(caminho);
}

// Procura um pino na última resposta e converte o número. Ex.: Blynk_ValorPino("V10", &valor)
uint8_t Blynk_ValorPino(const char *pino, float *valor)
{
	char procura[12];
	char *p;

	sprintf(procura, "\"%s\":", pino);   // fica "V10":
	p = strstr(resposta_esp, procura);
	if (p == NULL) return 0;

	p += strlen(procura);
	if (*p == '"') p++;                    // alguns valores vêm entre aspas

	*valor = strtof(p, NULL);
	return 1;
}

// Muda uma propriedade de um widget no aplicativo. Exemplo: deixar o V19 cinza:
//   Blynk_Propriedade("v19", "isDisabled", "true");
uint8_t Blynk_Propriedade(const char *pino, const char *propriedade, const char *valor)
{
	static char caminho[200];
	snprintf(caminho, sizeof(caminho), "/external/api/update/property?token=%s&pin=%s&%s=%s",
			BLYNK_TOKEN, pino, propriedade, valor);
	return requisicao_http(caminho);
}
