/* st7735.c - driver simples do display ST7735 com a HAL do STM32
 * Baseado na sequência de inicialização do datasheet do ST7735 e na
 * biblioteca stm32-st7735 (afiskon). Usa o SPI2 em modo Transmit Only Master.
 */
#include "st7735.h"
#include "spi.h"
#include "fonte.h"
#include <string.h>

// ---------- funções de baixo nível ----------

static void seleciona(void)   { HAL_GPIO_WritePin(DISP_CS_GPIO_Port, DISP_CS_Pin, GPIO_PIN_RESET); }
static void deseleciona(void) { HAL_GPIO_WritePin(DISP_CS_GPIO_Port, DISP_CS_Pin, GPIO_PIN_SET); }

// Envia um comando (A0 = 0)
static void envia_comando(uint8_t cmd)
{
	HAL_GPIO_WritePin(DISP_A0_GPIO_Port, DISP_A0_Pin, GPIO_PIN_RESET);
	HAL_SPI_Transmit(&hspi2, &cmd, 1, 10);
}

// Envia dados (A0 = 1)
static void envia_dados(uint8_t *dados, uint16_t tamanho)
{
	HAL_GPIO_WritePin(DISP_A0_GPIO_Port, DISP_A0_Pin, GPIO_PIN_SET);
	HAL_SPI_Transmit(&hspi2, dados, tamanho, 100);
}

// Envia um comando seguido de seus parâmetros
static void comando_com_dados(uint8_t cmd, uint8_t *dados, uint16_t tamanho)
{
	seleciona();
	envia_comando(cmd);
	if (tamanho > 0) envia_dados(dados, tamanho);
	deseleciona();
}

// Define a "janela" da tela que vai receber os próximos pixels
static void define_janela(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
	uint8_t d[4];

	x0 += ST7735_DESLOC_X; x1 += ST7735_DESLOC_X;
	y0 += ST7735_DESLOC_Y; y1 += ST7735_DESLOC_Y;

	envia_comando(0x2A); // CASET: colunas
	d[0] = 0; d[1] = x0; d[2] = 0; d[3] = x1;
	envia_dados(d, 4);

	envia_comando(0x2B); // RASET: linhas
	d[0] = 0; d[1] = y0; d[2] = 0; d[3] = y1;
	envia_dados(d, 4);

	envia_comando(0x2C); // RAMWR: a partir daqui vêm os pixels
}

// ---------- inicialização ----------

void ST7735_Inicia(void)
{
	uint8_t d[16];

	// Depois de um reset do microcontrolador, o display pode ter recebido lixo pelo SPI.
	// Por isso: CS em alto, espera, e dois resets por software seguidos.
	deseleciona();
	HAL_Delay(120);

	comando_com_dados(0x01, d, 0);   // SWRESET: reset por software
	HAL_Delay(150);
	comando_com_dados(0x01, d, 0);   // segundo SWRESET, para garantir
	HAL_Delay(150);
	comando_com_dados(0x11, d, 0);   // SLPOUT: sai do modo dormir
	HAL_Delay(500);

	d[0] = 0x01; d[1] = 0x2C; d[2] = 0x2D;
	comando_com_dados(0xB1, d, 3);   // FRMCTR1: taxa de quadros
	comando_com_dados(0xB2, d, 3);   // FRMCTR2
	d[3] = 0x01; d[4] = 0x2C; d[5] = 0x2D;
	comando_com_dados(0xB3, d, 6);   // FRMCTR3

	d[0] = 0x07;
	comando_com_dados(0xB4, d, 1);   // INVCTR

	d[0] = 0xA2; d[1] = 0x02; d[2] = 0x84;
	comando_com_dados(0xC0, d, 3);   // PWCTR1: alimentação
	d[0] = 0xC5;
	comando_com_dados(0xC1, d, 1);   // PWCTR2
	d[0] = 0x0A; d[1] = 0x00;
	comando_com_dados(0xC2, d, 2);   // PWCTR3
	d[0] = 0x8A; d[1] = 0x2A;
	comando_com_dados(0xC3, d, 2);   // PWCTR4
	d[0] = 0x8A; d[1] = 0xEE;
	comando_com_dados(0xC4, d, 2);   // PWCTR5
	d[0] = 0x0E;
	comando_com_dados(0xC5, d, 1);   // VMCTR1

	comando_com_dados(0x20, d, 0);   // INVOFF: sem inversão de cores
	comando_com_dados(0x38, d, 0);   // IDMOFF: sai do modo de 8 cores, se tiver entrado

	d[0] = ST7735_MADCTL;
	comando_com_dados(0x36, d, 1);   // MADCTL: rotação

	d[0] = 0x05;
	comando_com_dados(0x3A, d, 1);   // COLMOD: 16 bits por pixel (RGB565)

	comando_com_dados(0x13, d, 0);   // NORON: modo normal (sai do modo parcial)
	HAL_Delay(10);
	comando_com_dados(0x29, d, 0);   // DISPON: liga a tela
	HAL_Delay(100);

	ST7735_Limpa();
}

// Apaga a memória inteira do display (132 x 162), inclusive as bordas fora da área visível
void ST7735_Limpa(void)
{
	static uint8_t linha[162 * 2];   // zeros = preto
	uint16_t i;
	uint8_t d[4];

	memset(linha, 0, sizeof(linha));

	seleciona();
	envia_comando(0x2A);              // colunas 0 a 161
	d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 161;
	envia_dados(d, 4);
	envia_comando(0x2B);              // linhas 0 a 131
	d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 131;
	envia_dados(d, 4);
	envia_comando(0x2C);
	for (i = 0; i < 132; i++) {
		envia_dados(linha, sizeof(linha));
	}
	deseleciona();
}

// ---------- desenho ----------

void ST7735_Retangulo(uint16_t x, uint16_t y, uint16_t largura, uint16_t altura, uint16_t cor)
{
	static uint8_t linha[TELA_LARGURA * 2]; // uma linha de pixels
	uint16_t i;

	if (x >= TELA_LARGURA || y >= TELA_ALTURA) return;
	if (x + largura > TELA_LARGURA) largura = TELA_LARGURA - x;
	if (y + altura > TELA_ALTURA) altura = TELA_ALTURA - y;

	for (i = 0; i < largura; i++) {
		linha[2 * i]     = cor >> 8;   // byte mais significativo primeiro
		linha[2 * i + 1] = cor & 0xFF;
	}

	seleciona();
	define_janela(x, y, x + largura - 1, y + altura - 1);
	for (i = 0; i < altura; i++) {
		envia_dados(linha, largura * 2);
	}
	deseleciona();
}

void ST7735_PreencheTela(uint16_t cor)
{
	ST7735_Retangulo(0, 0, TELA_LARGURA, TELA_ALTURA, cor);
}

// Desenha um caractere; escala 1 = 7x12 pixels, escala 2 = 14x24 pixels
static void desenha_caractere(uint16_t x, uint16_t y, char c, uint16_t cor, uint16_t fundo, uint8_t escala)
{
	static uint8_t buffer[FONTE_LARGURA * 2 * FONTE_ALTURA * 2 * 2]; // cabe a escala 2
	uint16_t largura = FONTE_LARGURA * escala;
	uint16_t altura  = FONTE_ALTURA * escala;
	uint16_t lin, col, k = 0;
	uint16_t pixel;

	if (c < 32 || c > 126) c = '?';
	if (x + largura > TELA_LARGURA || y + altura > TELA_ALTURA) return;

	for (lin = 0; lin < altura; lin++) {
		uint8_t bits = fonte_7x12[c - 32][lin / escala];
		for (col = 0; col < largura; col++) {
			if (bits & (0x80 >> (col / escala))) pixel = cor;
			else pixel = fundo;
			buffer[k++] = pixel >> 8;
			buffer[k++] = pixel & 0xFF;
		}
	}

	seleciona();
	define_janela(x, y, x + largura - 1, y + altura - 1);
	envia_dados(buffer, k);
	deseleciona();
}

void ST7735_Texto(uint16_t x, uint16_t y, const char *texto, uint16_t cor, uint16_t fundo, uint8_t escala)
{
	if (escala < 1) escala = 1;
	if (escala > 2) escala = 2;

	while (*texto) {
		desenha_caractere(x, y, *texto, cor, fundo, escala);
		x += FONTE_LARGURA * escala;
		texto++;
	}
}

// Reenvia a configuração básica ao display (não é chamada no main atual; fica disponível)
void ST7735_Reforca(void)
{
	uint8_t d;

	comando_com_dados(0x11, &d, 0);   // SLPOUT
	HAL_Delay(5);
	d = ST7735_MADCTL;
	comando_com_dados(0x36, &d, 1);   // rotação
	d = 0x05;
	comando_com_dados(0x3A, &d, 1);   // 16 bits por pixel
	comando_com_dados(0x13, &d, 0);   // NORON
	comando_com_dados(0x29, &d, 0);   // DISPON
}
