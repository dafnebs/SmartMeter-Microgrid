/* st7735.h - driver simples do display TFT 1,8" ST7735 (160 x 128) usando a HAL
 *
 * Ligações (definidas no CubeIDE):
 *   PB13 SPI2_SCK  -> SCK do display
 *   PB15 SPI2_MOSI -> SDA do display
 *   PB12 DISP_A0   -> A0 (DC) do display: 0 = comando, 1 = dado
 *   PB14 DISP_CS   -> CS do display: 0 = selecionado
 *   RST do display: pull-up de 10 kOhm + botão (não usa GPIO)
 */
#ifndef ST7735_H
#define ST7735_H

#include "main.h"

// Tamanho da tela na horizontal (paisagem)
#define TELA_LARGURA 160
#define TELA_ALTURA  128

// MADCTL: define a rotação e a ordem das cores.
// 0xA0 = paisagem. Se a imagem aparecer espelhada, teste 0x60.
// Se o vermelho aparecer azul (e vice-versa), some 0x08 (ex.: 0xA8 ou 0x68).
#define ST7735_MADCTL 0xA0

// Alguns displays têm a imagem deslocada 1 ou 2 pixels (versão "green tab").
// Se aparecer uma faixa de lixo na borda, ajuste estes valores.
#define ST7735_DESLOC_X 0
#define ST7735_DESLOC_Y 0

// Cores no formato RGB565
#define COR_PRETO    0x0000
#define COR_BRANCO   0xFFFF
#define COR_VERMELHO 0xF800
#define COR_VERDE    0x07E0
#define COR_AZUL     0x001F
#define COR_AMARELO  0xFFE0
#define COR_CIANO    0x07FF
#define COR_LARANJA  0xFD20
#define COR_CINZA    0x8410

void ST7735_Inicia(void);
void ST7735_Limpa(void);
void ST7735_Reforca(void);
void ST7735_PreencheTela(uint16_t cor);
void ST7735_Retangulo(uint16_t x, uint16_t y, uint16_t largura, uint16_t altura, uint16_t cor);
void ST7735_Texto(uint16_t x, uint16_t y, const char *texto, uint16_t cor, uint16_t fundo, uint8_t escala);

#endif
