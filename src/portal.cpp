#include "portal.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "rede.h"
#if __has_include("secrets.h")
#include "secrets.h"
#endif

// Sem WiFi durante isto, abre o portal. No arranque espera menos; depois de ja ter estado
// ligado da mais tempo, para um router a reiniciar nao abrir o portal sem necessidade.
constexpr unsigned long ESPERA_ARRANQUE_MS = 30000;
constexpr unsigned long ESPERA_PERDA_MS = 180000;
// Com o portal aberto e ninguem ligado a ele, volta a tentar a rede guardada de tanto em tanto.
constexpr unsigned long NOVA_TENTATIVA_MS = 60000;

static WebServer servidor(80);
static DNSServer dns;
static bool ativo = false;
static bool manual = false;      // aberto com os botoes: fica aberto mesmo com o WiFi a funcionar
static bool teveCliente = false;
static unsigned long abertoEm = 0;
constexpr unsigned long MANUAL_MAX_MS = 300000;  // aberto a mao e ninguem apareceu: fecha ao fim de 5 min
static String nomeRede, senhaRede;
static unsigned long reiniciarEm = 0;
static unsigned long proximaTentativa = 0;

// ---------- dados guardados ----------

bool lerDadosWifi(DadosWifi &d) {
  Preferences p;
  if (p.begin("wifi", false)) {  // false: cria o espaco se nao existir (evita um erro no arranque)
    d.ssid = p.getString("ssid", "");
    d.password = p.getString("pass", "");
    d.eapUtilizador = p.getString("eapu", "");
    d.eapIdentidade = p.getString("eapi", "");
    p.end();
  }
  if (d.ssid.length()) return true;
#ifdef WIFI_SSID
  d.ssid = WIFI_SSID;
  d.password = WIFI_PASSWORD;
#ifdef WIFI_EAP_UTILIZADOR
  d.eapUtilizador = WIFI_EAP_UTILIZADOR;
#ifdef WIFI_EAP_IDENTIDADE
  d.eapIdentidade = WIFI_EAP_IDENTIDADE;
#endif
#endif
  return true;
#else
  return false;
#endif
}

static void guardarDadosWifi(const DadosWifi &d) {
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", d.ssid);
  p.putString("pass", d.password);
  p.putString("eapu", d.eapUtilizador);
  p.putString("eapi", d.eapIdentidade);
  p.end();
}

static void esquecerDadosWifi() {
  Preferences p;
  p.begin("wifi", false);
  p.clear();
  p.end();
}

// ---------- pagina ----------

static String escapar(const String &s) {
  String r;
  r.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) {
      case '&': r += "&amp;"; break;
      case '<': r += "&lt;"; break;
      case '>': r += "&gt;"; break;
      case '"': r += "&quot;"; break;
      case '\'': r += "&#39;"; break;
      default: r += c;
    }
  }
  return r;
}

static const char CABECALHO[] PROGMEM = R"(<!doctype html><html lang="pt"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>DeskBuddy</title><style>
body{font-family:system-ui,sans-serif;background:#10131a;color:#e8ecf4;margin:0;padding:20px;max-width:440px}
h1{color:#5ae6ff;font-size:1.5em;margin:0 0 4px}p{color:#9aa4b8;margin:0 0 16px}
label{display:block;margin:14px 0 6px;font-weight:600}
input{width:100%;box-sizing:border-box;padding:12px;font-size:1em;border-radius:10px;border:1px solid #333a4a;background:#1b2030;color:#fff}
button,.b{display:block;width:100%;padding:14px;margin-top:20px;font-size:1.05em;border:0;border-radius:10px;background:#5ae6ff;color:#10131a;font-weight:700;text-align:center;text-decoration:none}
.s{background:#262c3c;color:#e8ecf4}.r{display:flex;justify-content:space-between;padding:12px;margin:6px 0;border-radius:10px;background:#1b2030;cursor:pointer}
.r span{color:#9aa4b8}summary{margin-top:16px;color:#9aa4b8;cursor:pointer}small{color:#9aa4b8}
</style></head><body>)";

static void enviarPagina(const String &corpo) {
  String html = FPSTR(CABECALHO);
  html += corpo;
  html += "</body></html>";
  servidor.send(200, "text/html; charset=utf-8", html);
}

static String barras(int rssi) {
  if (rssi > -55) return "&#9679;&#9679;&#9679;&#9679;";
  if (rssi > -67) return "&#9679;&#9679;&#9679;&#9675;";
  if (rssi > -78) return "&#9679;&#9679;&#9675;&#9675;";
  return "&#9679;&#9675;&#9675;&#9675;";
}

static void paginaInicial() {
  DadosWifi atual;
  bool temAtual = lerDadosWifi(atual);
  String c = "<h1>DeskBuddy</h1><p>Escolhe a rede WiFi para o DeskBuddy.</p>";
  if (temAtual) c += "<p>Rede atual: <b>" + escapar(atual.ssid) + "</b> (nao liga)</p>";

  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) {
    c += "<p>A procurar redes...</p><script>setTimeout(()=>location.reload(),2500)</script>";
  } else if (n > 0) {
    // sem repetidos (a mesma rede pode aparecer em varios pontos de acesso)
    String vistas = "\n";
    for (int i = 0; i < n; i++) {
      String s = WiFi.SSID(i);
      if (s.isEmpty() || vistas.indexOf("\n" + s + "\n") >= 0) continue;
      vistas += s + "\n";
      String e = escapar(s);
      bool aberta = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
      bool empresa = WiFi.encryptionType(i) == WIFI_AUTH_WPA2_ENTERPRISE;
      c += "<div class=r onclick=\"esc(this)\" data-s=\"" + e + "\" data-e=\"" + (empresa ? "1" : "0") + "\">" + e +
           (aberta ? " <small>(aberta)</small>" : "") + (empresa ? " <small>(empresarial)</small>" : "") + "<span>" +
           barras(WiFi.RSSI(i)) + "</span></div>";
    }
  } else {
    c += "<p>Nao encontrei redes.</p>";
  }
  c += "<a class='b s' href='/procurar'>Procurar outra vez</a>";

  c += R"html(<form method=post action=/guardar>
<label for=ssid>Nome da rede</label><input id=ssid name=ssid required maxlength=32 autocapitalize=off autocorrect=off>
<label for=pass>Palavra-passe</label><input id=pass name=pass type=password maxlength=63>
<label style="font-weight:400"><input type=checkbox style="width:auto" onclick="pass.type=this.checked?'text':'password'"> Mostrar</label>
<details id=eap><summary>Rede empresarial (WPA2-Enterprise)</summary>
<label for=eapu>Utilizador</label><input id=eapu name=eapu maxlength=64 autocapitalize=off autocorrect=off>
<label for=eapi>Identidade (vazio = igual ao utilizador)</label><input id=eapi name=eapi maxlength=64 autocapitalize=off autocorrect=off>
</details>
<button>Guardar e ligar</button></form>
<form method=post action=/esquecer onsubmit="return confirm('Esquecer a rede guardada aqui?')"><button class=s>Esquecer rede guardada</button></form>
<script>function esc(d){ssid.value=d.dataset.s;eap.open=d.dataset.e=='1';pass.focus()}</script>)html";
  enviarPagina(c);
}

static void paginaGuardar() {
  DadosWifi d;
  d.ssid = servidor.arg("ssid");
  d.password = servidor.arg("pass");
  d.eapUtilizador = servidor.arg("eapu");
  d.eapIdentidade = servidor.arg("eapi");
  d.ssid.trim();
  d.eapUtilizador.trim();
  d.eapIdentidade.trim();
  if (d.ssid.isEmpty() || d.ssid.length() > 32 || d.password.length() > 63 ||
      (d.eapUtilizador.isEmpty() && d.password.length() > 0 && d.password.length() < 8)) {
    enviarPagina("<h1>Ups</h1><p>O nome da rede e obrigatorio e a palavra-passe tem de ter pelo menos 8 caracteres.</p>"
                 "<a class=b href='/'>Voltar</a>");
    return;
  }
  if (d.eapUtilizador.length() && d.eapIdentidade.isEmpty()) d.eapIdentidade = d.eapUtilizador;
  guardarDadosWifi(d);
  Serial.printf("Portal: rede guardada \"%s\"%s\n", d.ssid.c_str(), d.eapUtilizador.length() ? " (empresarial)" : "");
  enviarPagina("<h1>Guardado!</h1><p>O DeskBuddy vai reiniciar e ligar-se a <b>" + escapar(d.ssid) +
               "</b>.</p><p>Se nao conseguir, volta a mostrar o QR code daqui a 30 segundos.</p>");
  reiniciarEm = millis() + 2000;
}

static void paginaEsquecer() {
  esquecerDadosWifi();
  Serial.println("Portal: rede guardada esquecida");
  enviarPagina("<h1>Esquecida</h1><p>O DeskBuddy vai reiniciar.</p>");
  reiniciarEm = millis() + 2000;
}

static void paginaProcurar() {
  WiFi.scanDelete();
  WiFi.scanNetworks(true);
  servidor.sendHeader("Location", "/");
  servidor.send(302, "text/plain", "");
}

// Qualquer outro endereco (incluindo os testes de "portal cativo" do Android e do iPhone)
// e mandado para a pagina inicial: e isso que faz o telemovel abrir a pagina sozinho.
static void paginaOutra() {
  servidor.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
  servidor.send(302, "text/plain", "");
}

// ---------- portal ----------

void abrirPortal(bool aMao) {
  if (ativo) return;
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char nome[24];
  snprintf(nome, sizeof nome, "DeskBuddy-%02X%02X", mac[4], mac[5]);
  nomeRede = nome;
  const char *letras = "abcdefghjkmnpqrstuvwxyz23456789";  // sem l, i, o, 0 e 1 para nao confundir
  senhaRede = "";
  for (int i = 0; i < 8; i++) senhaRede += letras[esp_random() % 31];

  WiFi.setAutoReconnect(false);  // as tentativas automaticas mudam de canal e atrapalham o telemovel
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(nomeRede.c_str(), senhaRede.c_str());
  delay(100);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());

  static bool rotas = false;  // so se registam uma vez, mesmo que o portal abra varias vezes
  if (!rotas) {
    rotas = true;
    servidor.on("/", HTTP_GET, paginaInicial);
    servidor.on("/guardar", HTTP_POST, paginaGuardar);
    servidor.on("/esquecer", HTTP_POST, paginaEsquecer);
    servidor.on("/procurar", HTTP_GET, paginaProcurar);
    servidor.onNotFound(paginaOutra);
  }
  servidor.begin();
  WiFi.scanNetworks(true);

  ativo = true;
  manual = aMao;
  teveCliente = false;
  abertoEm = millis();
  proximaTentativa = millis() + NOVA_TENTATIVA_MS;
  Serial.printf("Portal: rede \"%s\", palavra-passe \"%s\", pagina http://%s/\n", nomeRede.c_str(), senhaRede.c_str(),
                WiFi.softAPIP().toString().c_str());
}

void fecharPortal() {
  servidor.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  ativo = false;
  Serial.println("Portal: fechado");
}

void tratarPortal(unsigned long agoraMs, bool wifiLigado) {
  static unsigned long semWifiDesde = 0;
  static bool jaLigou = false;

  if (reiniciarEm && (long)(agoraMs - reiniciarEm) >= 0) {
    Serial.println("Portal: a reiniciar");
    delay(100);
    ESP.restart();
  }

  if (!ativo) {
    if (wifiLigado) {
      jaLigou = true;
      semWifiDesde = agoraMs;
      return;
    }
    static int temDados = -1;  // so muda depois de reiniciar
    if (temDados < 0) {
      DadosWifi d;
      temDados = lerDadosWifi(d);
    }
    unsigned long espera = jaLigou ? ESPERA_PERDA_MS : ESPERA_ARRANQUE_MS;
    if (!temDados || agoraMs - semWifiDesde > espera) abrirPortal(false);
    return;
  }

  dns.processNextRequest();
  servidor.handleClient();
  if (reiniciarEm) return;

  bool cliente = WiFi.softAPgetStationNum() > 0;
  if (cliente) teveCliente = true;
  bool podeFechar = !manual || teveCliente || agoraMs - abertoEm > MANUAL_MAX_MS;
  if (wifiLigado && !cliente && podeFechar) {
    fecharPortal();
    jaLigou = true;
    semWifiDesde = agoraMs;
    return;
  }
  // ninguem a configurar: tenta outra vez a rede guardada (o router pode ter voltado)
  if (!wifiLigado && !cliente && (long)(agoraMs - proximaTentativa) >= 0) {
    proximaTentativa = agoraMs + NOVA_TENTATIVA_MS;
    comecarLigacao();
  }
}

bool portalAtivo() { return ativo; }
String portalRede() { return nomeRede; }
String portalPassword() { return senhaRede; }
bool portalTemCliente() { return ativo && WiFi.softAPgetStationNum() > 0; }

String portalTextoQR() {
  if (portalTemCliente()) return "http://" + WiFi.softAPIP().toString() + "/";
  return "WIFI:T:WPA;S:" + nomeRede + ";P:" + senhaRede + ";;";
}
bool portalManual() { return ativo && manual; }
