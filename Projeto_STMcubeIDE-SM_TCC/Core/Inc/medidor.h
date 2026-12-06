/* medidor.h - definições usadas pelo main.c e pelo testes.c */
#ifndef MEDIDOR_H
#define MEDIDOR_H

#include "main.h"
#include "ina.h"

// ===================== MOSFETs (nível alto = ligado) =====================
// Pares PMOS com pré-driver NMOS e cargas com NMOS no lado baixo:
// em todos os casos, GPIO em 1 liga e GPIO em 0 desliga.
#define REDE_PORT       GPIOB
#define REDE_PIN        GPIO_PIN_2    // par AO4407A da rede (queda/religação)
#define IP_OUT_PORT     GPIOB
#define IP_OUT_PIN      GPIO_PIN_1    // saída do IP5310 para o barramento (no-break)
#define IP_IN_PORT      GPIOB
#define IP_IN_PIN       GPIO_PIN_0    // entrada do IP5310 (recarga da bateria residencial)
#define SOLAR_PORT      GPIOA
#define SOLAR_PIN       GPIO_PIN_7    // geração solar -> bateria residencial
#define EOLICA_PORT     GPIOA
#define EOLICA_PIN      GPIO_PIN_6    // geração eólica -> bateria residencial
#define TP_IN_PORT      GPIOA
#define TP_IN_PIN       GPIO_PIN_5    // entrada do TP4333 (G2V: recarga do veículo)
#define TP_OUT_PORT     GPIOA
#define TP_OUT_PIN      GPIO_PIN_4    // saída do TP4333 (V2H: veículo -> barramento)
#define LUZ_INT_PORT    GPIOA
#define LUZ_INT_PIN     GPIO_PIN_3    // iluminação interna
#define LUZ_EXT_PORT    GPIOA
#define LUZ_EXT_PIN     GPIO_PIN_11   // iluminação externa
#define LUZ_JCZ_PORT    GPIOA
#define LUZ_JCZ_PIN     GPIO_PIN_12   // iluminação da jacuzzi
#define LUZ_EST_PORT    GPIOB
#define LUZ_EST_PIN     GPIO_PIN_5    // iluminação do estacionamento
#define JACUZZI_PORT    GPIOA
#define JACUZZI_PIN     GPIO_PIN_0    // aquecedor (jacuzzi)
// Ventilador: PB8, TIM4 canal 3 (PWM de 25 kHz, CCR de 0 a 100 = razão cíclica em %)
// ===================== Estados =====================
// Ciclo de pré-pagamento (Paiva e Jannuzzi)
#define PP_NORMAL      0
#define PP_ALARME      1
#define PP_EMERGENCIA  2
#define PP_CORTE       3

// Situação da rede
#define REDE_NORMAL     0
#define REDE_QUEDA      1   // queda simulada pelo Blynk: no-break (baterias) assume
#define REDE_DESLIGADO  2   // baterias esgotadas ou queda real: função desligamento

// ===================== Variáveis do main.c usadas pelos testes =====================
extern INA_Sensor ina_ve, ina_luz_a, ina_luz_b, ina_jacuzzi, ina_eolica;
extern INA_Sensor ina_ip_in, ina_ip_out, ina_solar, ina_rede, ina_mcu;
extern volatile uint8_t tela, tela_mudou;
extern float saldo;
extern uint8_t estado_pp, estado_rede, cargas_liberadas;
extern uint32_t tempo_emergencia_ms;
extern uint8_t cmd_solar, cmd_eolica, cmd_luz_int, cmd_luz_ext, cmd_luz_jcz, cmd_luz_est;
extern uint8_t cmd_jacuzzi, cmd_fan, cmd_rede, cmd_recarga, cmd_nobreak;
extern char mensagem_status[40];

// ===================== Funções do main.c usadas pelos testes =====================
void formata(char *texto, float valor, int casas);
void escreve_mosfet(GPIO_TypeDef *porta, uint16_t pino, uint8_t ligado);
void pulso_key_ip5310(void);
void muda_status(const char *texto);
void linha_display(uint8_t linha, const char *texto, uint16_t cor);
void atualiza_display(void);
void le_relogio(void);
void atualiza_tarifa(void);
void le_sensores(void);
void atualiza_prepagamento(void);
void atualiza_rede(void);
void religa_rede(void);
void decide_saidas(void);
void intertravamentos(void);
void aplica_saidas(void);
void salva_dados(void);
void recupera_dados(void);

#endif
