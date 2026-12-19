#include "claude_ble.h"
#include <NimBLEDevice.h>
#include <ArduinoJson.h>
#include <sys/time.h>
#include "config.h"
#include "estado.h"

static const char *UUID_SERVICO = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
static const char *UUID_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";  // app -> placa
static const char *UUID_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";  // placa -> app

static NimBLEServer *servidor = nullptr;
static NimBLECharacteristic *tx = nullptr;
static uint16_t ligacao = BLE_HS_CONN_HANDLE_NONE;
static String nomeDispositivo;

// bytes recebidos (tarefa do Bluetooth) a espera de serem lidos no loop
static String recebido;

static void enviar(const String &linha) {
  if (!tx || ligacao == BLE_HS_CONN_HANDLE_NONE) return;
  String s = linha + "\n";
  size_t mtu = servidor->getPeerMTU(ligacao);
  size_t bloco = mtu > 3 ? mtu - 3 : 20;
  for (size_t i = 0; i < s.length(); i += bloco) {
    String parte = s.substring(i, min(s.length(), i + bloco));
    tx->setValue((uint8_t *)parte.c_str(), parte.length());
    tx->notify();
    delay(4);
  }
}

static void responder(const char *cmd, bool ok, const char *erro = nullptr) {
  JsonDocument d;
  d["ack"] = cmd;
  d["ok"] = ok;
  d["n"] = 0;
  if (erro) d["error"] = erro;
  String s;
  serializeJson(d, s);
  enviar(s);
}

class Servidor : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *s, ble_gap_conn_desc *desc) override {
    ligacao = desc->conn_handle;
    Trinco t;
    claude.ligado = true;
    claude.seguro = false;
    Serial.println("Claude: ligado por Bluetooth");
  }
  void onDisconnect(NimBLEServer *s) override {
    ligacao = BLE_HS_CONN_HANDLE_NONE;
    Trinco t;
    claude.ligado = false;
    claude.seguro = false;
    claude.aEmparelhar = false;
    claude.pedidoId = "";
    claude.ultimoSnapshot = 0;
    Serial.println("Claude: desligado");
  }
  uint32_t onPassKeyRequest() override {
    Trinco t;
    claude.aEmparelhar = true;
    Serial.printf("Claude: codigo de emparelhamento %06lu\n", (unsigned long)claude.codigoEmparelhar);
    return claude.codigoEmparelhar;
  }
  void onAuthenticationComplete(ble_gap_conn_desc *desc) override {
    Trinco t;
    claude.aEmparelhar = false;
    claude.seguro = desc->sec_state.encrypted;
    Serial.printf("Claude: emparelhamento %s\n", desc->sec_state.encrypted ? "ok" : "falhou");
  }
};

class Rx : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *c) override {
    std::string v = c->getValue();
    Trinco t;
    if (recebido.length() < 8192) recebido.concat(v.c_str(), v.length());
  }
};

void iniciarClaude() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_BT);
  char nome[40];
  snprintf(nome, sizeof nome, "%s %02X%02X", CLAUDE_NOME, mac[4], mac[5]);
  nomeDispositivo = nome;

  NimBLEDevice::init(nome);
  NimBLEDevice::setMTU(247);
#if CLAUDE_SEGURO
  {
    Trinco t;
    claude.codigoEmparelhar = esp_random() % 1000000;
  }
  NimBLEDevice::setSecurityAuth(true, true, true);  // bonding, MITM, Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEDevice::setSecurityPasskey(claude.codigoEmparelhar);
  const uint32_t propRx = NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC;
  const uint32_t propTx = NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC;
#else
  const uint32_t propRx = NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR;
  const uint32_t propTx = NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ;
#endif

  servidor = NimBLEDevice::createServer();
  servidor->setCallbacks(new Servidor());
  NimBLEService *svc = servidor->createService(UUID_SERVICO);
  tx = svc->createCharacteristic(UUID_TX, propTx);
  NimBLECharacteristic *rx = svc->createCharacteristic(UUID_RX, propRx);
  rx->setCallbacks(new Rx());
  svc->start();

  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData dadosAdv;
  dadosAdv.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  dadosAdv.setCompleteServices(NimBLEUUID(UUID_SERVICO));
  NimBLEAdvertisementData dadosResp;
  dadosResp.setName(nome);
  adv->setAdvertisementData(dadosAdv);
  adv->setScanResponseData(dadosResp);
  adv->start();
  Serial.printf("Claude: a anunciar como \"%s\"\n", nome);
}

static void tratarLinha(const String &linha) {
  JsonDocument d;
  if (deserializeJson(d, linha)) return;

  if (d["cmd"].is<const char *>()) {
    String cmd = d["cmd"].as<String>();
    if (cmd == "status") {
      JsonDocument r;
      r["ack"] = "status";
      r["ok"] = true;
      JsonObject data = r["data"].to<JsonObject>();
      data["name"] = nomeDispositivo;
      {
        Trinco t;
        data["sec"] = claude.seguro;
        data["stats"]["appr"] = claude.aprovados;
        data["stats"]["deny"] = claude.negados;
      }
      data["sys"]["up"] = millis() / 1000;
      data["sys"]["heap"] = ESP.getFreeHeap();
      String s;
      serializeJson(r, s);
      enviar(s);
    } else if (cmd == "name" || cmd == "owner") {
      responder(cmd.c_str(), true);
    } else if (cmd == "unpair") {
      NimBLEDevice::deleteAllBonds();
      responder("unpair", true);
    } else if (cmd == "char_begin" || cmd == "file" || cmd == "chunk" || cmd == "file_end" || cmd == "char_end") {
      responder(cmd.c_str(), false, "personagens GIF nao suportadas neste DeskBuddy");
    } else {
      responder(cmd.c_str(), false, "comando desconhecido");
    }
    return;
  }

  if (d["time"].is<JsonArray>()) {
    // so usa a hora da app se ainda nao a tiver pela internet
    if (time(nullptr) < 1700000000) {
      timeval tv{(time_t)(d["time"][0] | 0L), 0};
      settimeofday(&tv, nullptr);
    }
    return;
  }

  if (d["evt"].is<const char *>()) return;  // eventos de fim de turno: ignorados por agora

  // snapshot
  Trinco t;
  claude.ultimoSnapshot = millis();
  claude.total = d["total"] | 0;
  claude.aCorrer = d["running"] | 0;
  claude.aEsperar = d["waiting"] | 0;
  claude.msg = d["msg"] | "";
  claude.entrada = d["entries"][0] | "";
  claude.tokensHoje = d["tokens_today"] | 0L;
  if (d["prompt"].is<JsonObject>()) {
    claude.pedidoId = d["prompt"]["id"] | "";
    claude.pedidoFerramenta = d["prompt"]["tool"] | "";
    claude.pedidoDica = d["prompt"]["hint"] | "";
  } else {
    claude.pedidoId = "";
  }
}

void tratarClaude() {
  for (;;) {
    String linha;
    int fim;
    {
    Trinco t;
    fim = recebido.indexOf('\n');
    if (fim >= 0) {
      linha = recebido.substring(0, fim);
      recebido.remove(0, fim + 1);
    }
    }
    if (fim < 0) break;
    linha.trim();
    if (linha.length()) tratarLinha(linha);
  }
}

void decidirClaude(bool aprovar) {
  String id;
  {
    Trinco t;
    id = claude.pedidoId;
    if (id.isEmpty()) return;
    claude.pedidoId = "";
    if (aprovar) claude.aprovados++;
    else claude.negados++;
  }
  JsonDocument d;
  d["cmd"] = "permission";
  d["id"] = id;
  d["decision"] = aprovar ? "once" : "deny";
  String s;
  serializeJson(d, s);
  enviar(s);
  Serial.printf("Claude: %s %s\n", aprovar ? "aprovado" : "negado", id.c_str());
}

bool claudeAtivo() {
  Trinco t;
  return claude.ligado && claude.ultimoSnapshot && millis() - claude.ultimoSnapshot < 30000;
}
