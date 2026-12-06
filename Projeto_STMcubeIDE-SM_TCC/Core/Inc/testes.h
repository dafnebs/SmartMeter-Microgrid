/* testes.h - modos de teste do medidor (ver testes.c) */
#ifndef TESTES_H
#define TESTES_H

#include <stdint.h>

extern volatile uint8_t modo_teste;   // 1 = um teste está rodando (o botão PA15 é dele)

void teste_mosfets(void);   // MODO_TESTE 1
void teste_saldo(void);     // MODO_TESTE 2

#endif
