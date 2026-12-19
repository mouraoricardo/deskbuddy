#include "rede.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "config.h"
#include "estado.h"
#include "portal.h"
#if __has_include("secrets.h")
#include "secrets.h"
#endif

void comecarLigacao() {
  DadosWifi d;
  if (!lerDadosWifi(d)) {
    Serial.println("WiFi: nenhuma rede configurada");
    return;
  }
  if (d.eapUtilizador.length()) {
    // o metodo e o certificado do secrets.h so servem para a rede do secrets.h
    wpa2_auth_method_t metodo = WPA2_AUTH_PEAP;
    const char *ca = nullptr;
#ifdef WIFI_SSID
    bool doSecrets = d.ssid == WIFI_SSID;
#ifdef WIFI_EAP_METODO
    if (doSecrets) metodo = WIFI_EAP_METODO;
#endif
#ifdef WIFI_EAP_CA_PEM
    if (doSecrets) ca = WIFI_EAP_CA_PEM;
#endif
#endif
    Serial.printf("WiFi: a ligar a \"%s\" (WPA2-Enterprise)\n", d.ssid.c_str());
    WiFi.begin(d.ssid.c_str(), metodo, d.eapIdentidade.c_str(), d.eapUtilizador.c_str(), d.password.c_str(), ca);
  } else {
    Serial.printf("WiFi: a ligar a \"%s\"\n", d.ssid.c_str());
    WiFi.begin(d.ssid.c_str(), d.password.c_str());
  }
}

void ligarWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  comecarLigacao();
}

static bool buscarTempo() {
  HTTPClient http;
  http.setTimeout(5000);
  http.useHTTP10(true);
  String url = String("http://api.open-meteo.com/v1/forecast?latitude=") + String(LATITUDE, 4) +
               "&longitude=" + String(LONGITUDE, 4) + "&current=temperature_2m,weather_code,is_day&timezone=auto";
  if (!http.begin(url)) return false;
  int r = http.GET();
  bool ok = false;
  if (r == 200) {
    JsonDocument doc;
    if (!deserializeJson(doc, http.getStream())) {
      Trinco t;
      tempoAtual.temperatura = doc["current"]["temperature_2m"] | 0.0f;
      tempoAtual.codigo = doc["current"]["weather_code"] | 0;
      tempoAtual.deDia = (doc["current"]["is_day"] | 1) == 1;
      tempoAtual.ok = ok = true;
      Serial.printf("Tempo: %.1f C, codigo %d\n", tempoAtual.temperatura, tempoAtual.codigo);
    }
  } else {
    Serial.printf("Tempo: erro HTTP %d\n", r);
  }
  http.end();
  return ok;
}

static String codificar(const String &s) {
  String r;
  for (char c : s) {
    if (isalnum((unsigned char)c) || c == '-' || c == '.' || c == '_') r += c;
    else {
      char b[4];
      snprintf(b, sizeof b, "%%%02X", (unsigned char)c);
      r += b;
    }
  }
  return r;
}

static bool buscarAcao(int i, WiFiClientSecure &cliente) {
  String simbolo;
  {
    Trinco t;
    simbolo = acoes[i].simbolo;
  }
  HTTPClient http;
  http.setTimeout(6000);
  http.useHTTP10(true);
  String url = "https://query1.finance.yahoo.com/v8/finance/chart/" + codificar(simbolo) + "?interval=1d&range=1d";
  if (!http.begin(cliente, url)) return false;
  http.setUserAgent("Mozilla/5.0 (DeskBuddy)");
  int r = http.GET();
  bool ok = false;
  if (r == 200) {
    JsonDocument filtro;
    filtro["chart"]["result"][0]["meta"]["regularMarketPrice"] = true;
    filtro["chart"]["result"][0]["meta"]["chartPreviousClose"] = true;
    JsonDocument doc;
    if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filtro))) {
      JsonVariant meta = doc["chart"]["result"][0]["meta"];
      float preco = meta["regularMarketPrice"] | 0.0f;
      float antes = meta["chartPreviousClose"] | 0.0f;
      if (preco > 0) {
        Trinco t;
        acoes[i].preco = preco;
        acoes[i].variacao = antes > 0 ? (preco - antes) / antes * 100 : 0;
        acoes[i].ok = ok = true;
      }
    }
  } else {
    Serial.printf("Acao %s: erro HTTP %d\n", simbolo.c_str(), r);
  }
  http.end();
  return ok;
}

static bool buscarGitHub(WiFiClientSecure &cliente) {
  int seguidores = 0, repos = 0, estrelas = 0;
  bool ok = false;
  {
    HTTPClient http;
    http.setTimeout(6000);
    http.useHTTP10(true);
    if (!http.begin(cliente, String("https://api.github.com/users/") + GITHUB_UTILIZADOR)) return false;
    http.setUserAgent("DeskBuddy");
    int r = http.GET();
    if (r == 200) {
      JsonDocument filtro;
      filtro["followers"] = true;
      filtro["public_repos"] = true;
      JsonDocument doc;
      if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filtro))) {
        seguidores = doc["followers"] | 0;
        repos = doc["public_repos"] | 0;
        ok = true;
      }
    } else {
      Serial.printf("GitHub: erro HTTP %d\n", r);
    }
    http.end();
  }
  if (!ok) return false;
  {
    HTTPClient http;
    http.setTimeout(8000);
    http.useHTTP10(true);
    if (http.begin(cliente, String("https://api.github.com/users/") + GITHUB_UTILIZADOR + "/repos?per_page=100")) {
      http.setUserAgent("DeskBuddy");
      if (http.GET() == 200) {
        JsonDocument filtro;
        filtro[0]["stargazers_count"] = true;
        JsonDocument doc;
        if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filtro))) {
          for (JsonVariant r : doc.as<JsonArray>()) estrelas += r["stargazers_count"] | 0;
        }
      }
      http.end();
    }
  }
  Trinco t;
  github.seguidores = seguidores;
  github.repos = repos;
  github.estrelas = estrelas;
  github.ok = true;
  Serial.printf("GitHub: %d seguidores, %d repos, %d estrelas\n", seguidores, repos, estrelas);
  return true;
}

static void tarefaRede(void *) {
  WiFiClientSecure cliente;
  cliente.setInsecure();  // so dados publicos; poupa os certificados
  unsigned long proxTempo = 0, proxAcoes = 0, proxGitHub = 0;
  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      unsigned long agora = millis();
      if ((long)(agora - proxTempo) >= 0) {
        proxTempo = millis() + (buscarTempo() ? TEMPO_INTERVALO_MS : 60000UL);
      }
      if ((long)(agora - proxAcoes) >= 0) {
        bool algum = false;
        for (int i = 0; i < numAcoes; i++) algum |= buscarAcao(i, cliente);
        proxAcoes = millis() + (algum ? ACOES_INTERVALO_MS : 120000UL);
      }
      if ((long)(agora - proxGitHub) >= 0) {
        proxGitHub = millis() + (buscarGitHub(cliente) ? GITHUB_INTERVALO_MS : 300000UL);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

void iniciarTarefaRede() {
  const char *lista[] = ACOES;
  numAcoes = min((int)(sizeof lista / sizeof lista[0]), MAX_ACOES);
  for (int i = 0; i < numAcoes; i++) acoes[i].simbolo = lista[i];
  xTaskCreatePinnedToCore(tarefaRede, "rede", 12288, nullptr, 1, nullptr, 0);
}
