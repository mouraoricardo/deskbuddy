#pragma once
// Definicoes do DeskBuddy que podes mudar.

// Fuso horario de Portugal continental (muda a hora sozinho no verao/inverno).
#define FUSO_HORARIO "WET0WEST,M3.5.0/1,M10.5.0"

// Local para o tempo (Open-Meteo, sem chave). Por omissao: Lisboa.
#define LATITUDE   38.72
#define LONGITUDE  -9.14

// Noite: o DeskBuddy dorme e baixa o brilho entre estas horas.
#define NOITE_INICIO 23
#define NOITE_FIM    7

#define BRILHO_DIA   200   // 0 a 255
#define BRILHO_NOITE 20

// De quanto em quanto tempo atualiza o tempo.
#define TEMPO_INTERVALO_MS (15UL * 60UL * 1000UL)

// Acoes e indices (simbolos do Yahoo Finance), ate 4. Exemplos: "AAPL", "^GSPC", "EURUSD=X", "BTC-EUR", "EDP.LS".
#define ACOES {"^GSPC", "NVDA", "EURUSD=X", "BTC-EUR"}
#define ACOES_INTERVALO_MS (10UL * 60UL * 1000UL)

// Utilizador do GitHub para os contadores (seguidores, repositorios publicos, estrelas).
#define GITHUB_UTILIZADOR "mouraoricardo"
#define GITHUB_INTERVALO_MS (30UL * 60UL * 1000UL)

// Bluetooth para a app Claude desktop. O nome tem de comecar por "Claude".
#define CLAUDE_NOME "Claude DeskBuddy"
// Pedir codigo de emparelhamento (recomendado). Se o Windows se recusar a emparelhar, poe 0.
#define CLAUDE_SEGURO 1

// Sem ninguem carregar nos botoes durante isto, fica aborrecido.
#define TEDIO_MS (10UL * 60UL * 1000UL)

// Frases inspiradoras em baloes: de quanto em quanto tempo (ao acaso entre estes dois valores).
#define INSPIRACAO_MIN_MS (20UL * 60UL * 1000UL)
#define INSPIRACAO_MAX_MS (40UL * 60UL * 1000UL)
