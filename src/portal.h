#pragma once
// Configuracao do WiFi sem computador.
// Quando o DeskBuddy nao consegue ligar ao WiFi, cria a sua propria rede ("DeskBuddy-XXXX")
// e mostra um QR code. O telemovel le o QR, junta-se a essa rede e abre uma pagina
// onde se escolhe a rede e a palavra-passe. Fica guardado na flash e a placa reinicia.
#include <Arduino.h>

// Dados de WiFi em uso: os guardados pela pagina ou, se nao houver, os do secrets.h.
struct DadosWifi {
  String ssid, password;
  String eapUtilizador, eapIdentidade;  // vazio = rede normal (WPA2-Personal)
};
bool lerDadosWifi(DadosWifi &d);

// Chamar no loop: abre o portal quando o WiFi falha e trata dos pedidos da pagina.
void tratarPortal(unsigned long agoraMs, bool wifiLigado);
// Abre o portal ja (por exemplo, ao carregar nos dois botoes).
void abrirPortal(bool aMao = true);
void fecharPortal();
bool portalManual();  // aberto com os botoes (o WiFi pode estar a funcionar)
bool portalAtivo();

// Para o ecra.
String portalRede();      // nome da rede do DeskBuddy
String portalPassword();  // palavra-passe dessa rede
bool portalTemCliente();  // ha um telemovel ligado a rede do DeskBuddy
// Texto para o QR code: entrar na rede (sem cliente) ou abrir a pagina (com cliente).
String portalTextoQR();
