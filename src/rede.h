#pragma once
// WiFi e tarefa de fundo que vai buscar o tempo, as acoes e o GitHub.
void ligarWifi();
// Tenta ligar a rede guardada (ou a do secrets.h), sem mudar o modo do WiFi.
void comecarLigacao();
void iniciarTarefaRede();
