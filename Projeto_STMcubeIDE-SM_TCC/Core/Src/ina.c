/*
 * ina.c
 * ina.c - leitura dos INA219 e INA226 com HAL_I2C_Mem_Write e HAL_I2C_Mem_Read
 */

#include "ina.h"

// Registradores (iguais nos dois CIs)
#define REG_CONFIG   0x00
#define REG_SHUNT    0x01
#define REG_BUS      0x02
#define REG_POWER    0x03
#define REG_CURRENT  0x04
#define REG_CAL      0x05

// Configurações (ver Seção 3.1.2)
#define CONFIG_INA219 0x19E7  // 16 V, ±320 mV, 12 bits, média de 16 amostras no shunt, contínuo
#define CONFIG_INA226 0x4527  // média de 16 amostras, 1,1 ms por conversão, contínuo

static HAL_StatusTypeDef escreve_registrador(INA_Sensor *s, uint8_t reg, uint16_t valor)
{
	uint8_t dados[2];
	dados[0] = valor >> 8;     // o INA recebe primeiro o byte mais significativo
	dados[1] = valor & 0xFF;
	return HAL_I2C_Mem_Write(s->hi2c, s->endereco << 1, reg, I2C_MEMADD_SIZE_8BIT, dados, 2, 10);
}

static HAL_StatusTypeDef le_registrador(INA_Sensor *s, uint8_t reg, uint16_t *valor)
{
	uint8_t dados[2];
	HAL_StatusTypeDef st = HAL_I2C_Mem_Read(s->hi2c, s->endereco << 1, reg, I2C_MEMADD_SIZE_8BIT, dados, 2, 10);
	*valor = (dados[0] << 8) | dados[1];
	return st;
}

void INA_Inicia(INA_Sensor *s)
{
	uint16_t config;

	if (s->tipo == TIPO_INA226) config = CONFIG_INA226;
	else config = CONFIG_INA219;

	s->ok = 0;
	if (escreve_registrador(s, REG_CONFIG, config) != HAL_OK) return;
	if (escreve_registrador(s, REG_CAL, s->cal) != HAL_OK) return;
	s->ok = 1;
}

void INA_Le(INA_Sensor *s)
{
	uint16_t bruto_bus, bruto_corrente;

	if (le_registrador(s, REG_BUS, &bruto_bus) != HAL_OK ||
	    le_registrador(s, REG_CURRENT, &bruto_corrente) != HAL_OK) {
		// sensor não respondeu: zera as leituras e tenta reiniciar na próxima verificação
		s->ok = 0;
		s->tensao_V = 0;
		s->corrente_A = 0;
		s->potencia_W = 0;
		return;
	}
	s->ok = 1;

	// Tensão de barramento
	if (s->tipo == TIPO_INA226)
		s->tensao_V = bruto_bus * 0.00125f;          // LSB de 1,25 mV
	else
		s->tensao_V = (bruto_bus >> 3) * 0.004f;     // LSB de 4 mV, dados a partir do bit 3

	// Corrente: o registrador é com sinal (complemento de 2)
	s->corrente_A = (int16_t)bruto_corrente * s->lsb_corrente_mA / 1000.0f;

	// Potência calculada como P = V x I (Eq. 3 reduzida a P = V0.I0), mantendo o sinal
	s->potencia_W = s->tensao_V * s->corrente_A;
}

// Se o INA reiniciar por subtensão, ele perde a calibração e passa a ler corrente zero.
// Esta função confere o registrador 0x05 e reescreve a configuração se necessário.
void INA_VerificaCalibracao(INA_Sensor *s)
{
	uint16_t cal_lido;

	if (le_registrador(s, REG_CAL, &cal_lido) != HAL_OK || cal_lido != s->cal) {
		INA_Inicia(s);
	}
}

