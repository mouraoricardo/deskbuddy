#pragma once
// Ponte Bluetooth (Nordic UART) para a app Claude desktop (Developer > Open Hardware Buddy).
// Protocolo: https://github.com/anthropics/claude-desktop-buddy/blob/main/REFERENCE.md
#include <Arduino.h>

void iniciarClaude();
// Processa as linhas recebidas. Chamar no loop.
void tratarClaude();
// Responde ao pedido de autorizacao pendente. true = aprovar uma vez, false = negar.
void decidirClaude(bool aprovar);
// true se a app mandou dados nos ultimos 30 s.
bool claudeAtivo();
