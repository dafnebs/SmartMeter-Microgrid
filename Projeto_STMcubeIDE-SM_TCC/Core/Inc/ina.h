/*
 * ina.h - leitura dos monitores INA219 e INA226 por acesso direto aos registradores
 * Os valores de calibração seguem as Eqs. (6) a (10) da Seção 2.4.3:
 *   INA226 0x40³ (rede), shunt R005 : CAL = 2048 (0x0800), Current_LSB = 0,5 mA, config 0x4527
 *   INA219 com shunt R100           : CAL = 4096 (0x1000), Current_LSB = 0,1 mA, config 0x19E7
 *   INA219 0x41² e 0x44² (R050)     : CAL = 4096 (0x1000), Current_LSB = 0,2 mA, config 0x19E7
 *
 * Calibração experimental (etapa futura): medir a corrente com amperímetro em série
 * e trocar o CAL do sensor por  CAL_corr = trunc(CAL x I_amperimetro / I_INA).
 */

#ifndef INC_INA_H_
#define INC_INA_H_

#include "main.h"

#define TIPO_INA219 0
#define TIPO_INA226 1

typedef struct {
	I2C_HandleTypeDef *hi2c;   // barramento: &hi2c1, &hi2c2 ou &hi2c3
	uint8_t  endereco;         // endereço de 7 bits (0x40, 0x41, 0x44 ou 0x45)
	uint8_t  tipo;             // TIPO_INA219 ou TIPO_INA226
	uint16_t cal;              // valor do registrador de calibração (0x05)
	float    lsb_corrente_mA;  // Current_LSB em mA

	// resultados da última leitura
	float tensao_V;            // tensão do barramento
	float corrente_A;          // corrente (com sinal)
	float potencia_W;          // potência = tensão x corrente (com sinal)
	uint8_t ok;                // 1 = sensor respondeu
} INA_Sensor;

void INA_Inicia(INA_Sensor *s);
void INA_Le(INA_Sensor *s);
void INA_VerificaCalibracao(INA_Sensor *s);

#endif /* INC_INA_H_ */
