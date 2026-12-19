#pragma once
// Dados partilhados entre a parte grafica (loop) e as tarefas de rede e Bluetooth.
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Protege tudo o que esta aqui. Segura-o so o tempo de copiar.
extern SemaphoreHandle_t trinco;

struct Trinco {
  Trinco() { xSemaphoreTake(trinco, portMAX_DELAY); }
  ~Trinco() { xSemaphoreGive(trinco); }
};

// ---------- tempo (meteorologia) ----------
struct DadosTempo {
  bool ok = false;
  float temperatura = 0;
  int codigo = 0;
  bool deDia = true;
};
extern DadosTempo tempoAtual;

// ---------- acoes ----------
constexpr int MAX_ACOES = 4;
struct Acao {
  String simbolo;
  bool ok = false;
  float preco = 0;
  float variacao = 0;  // percentagem desde o fecho anterior
};
extern Acao acoes[MAX_ACOES];
extern int numAcoes;

// ---------- GitHub ----------
struct DadosGitHub {
  bool ok = false;
  int seguidores = 0;
  int repos = 0;
  int estrelas = 0;
};
extern DadosGitHub github;

// ---------- Claude (Bluetooth) ----------
struct DadosClaude {
  bool ligado = false;          // ligacao BLE ativa
  bool seguro = false;          // ligacao encriptada
  uint32_t codigoEmparelhar = 0;  // mostra-se no ecra enquanto o Windows pede o codigo
  bool aEmparelhar = false;
  unsigned long ultimoSnapshot = 0;
  int total = 0, aCorrer = 0, aEsperar = 0;
  String msg;
  String entrada;               // linha mais recente do historico
  long tokensHoje = 0;
  String pedidoId, pedidoFerramenta, pedidoDica;  // pedido de autorizacao pendente
  int aprovados = 0, negados = 0;
};
extern DadosClaude claude;
