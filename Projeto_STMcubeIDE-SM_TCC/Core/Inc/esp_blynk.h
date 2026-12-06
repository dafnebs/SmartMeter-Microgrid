/* esp_blynk.h - comunicação com o ESP8266 (firmware AT) e com a API HTTP do Blynk
 *
 * O ESP8266 não recebe nenhum programa novo: ele continua com o firmware AT.
 * O Black Pill envia comandos AT pela USART1 (PA9 TX / PA10 RX, 115200 8N1)
 * e o ESP faz as requisições HTTP para a nuvem do Blynk:
 *   envio:   GET /external/api/batch/update?token=...&V0=...&V1=...
 *   leitura: GET /external/api/get?token=...&V8&V9...
 */
#ifndef ESP_BLYNK_H
#define ESP_BLYNK_H

#include "main.h"

// 0 = HTTP (porta 80, mais leve); 1 = HTTPS/SSL (porta 443), caso o servidor recuse HTTP
#define USAR_SSL 0

#define TAMANHO_RX 1500

extern char resposta_esp[TAMANHO_RX];

void ESP_Espera(void);
void ESP_Inicia(void);
uint8_t ESP_ComandoAT(const char *comando, const char *espera, uint32_t timeout_ms);
uint8_t ESP_ConectaWiFi(void);
uint8_t ESP_LeHoraNTP(uint8_t *hora, uint8_t *minuto, uint8_t *segundo,
                      uint8_t *dia, uint8_t *mes, uint16_t *ano);

uint8_t Blynk_Envia(const char *parametros);
uint8_t Blynk_Le(const char *pinos);
uint8_t Blynk_ValorPino(const char *pino, float *valor);
uint8_t Blynk_Propriedade(const char *pino, const char *propriedade, const char *valor);

#endif
