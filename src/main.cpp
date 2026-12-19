// DeskBuddy: um companheiro de secretaria para a LilyGO T-Display-S3.
// Liga-se ao WiFi, acerta a hora e vai fazendo coisas sozinho: pisca os olhos, olha a volta,
// muda de humor, diz frases e mostra paginas (relogio, tempo, lua, acoes, GitHub, Claude).
// Liga-se tambem por Bluetooth a app Claude desktop: acorda quando o Claude trabalha e
// deixa aprovar ou negar pedidos de autorizacao com os botoes.
//
// Botao de baixo (BOOT): proxima pagina.   Num pedido do Claude: NAO.
// Botao de cima:          festas.            Num pedido do Claude: SIM.
// Botao de cima 1,5 s:    muda de cara (classica, robo, gato, fantasma).
// Os dois botoes 3 s:     configurar o WiFi.

#include <Arduino.h>
#include <WiFi.h>
#include <TFT_eSPI.h>
#include <time.h>
#include "pinos.h"
#include "config.h"
#include "estado.h"
#include "rede.h"
#include "claude_ble.h"
#include "portal.h"
#include "frases.h"
#include <qrcode.h>
#include <Preferences.h>

// ---------- dados partilhados (declarados em estado.h) ----------
SemaphoreHandle_t trinco;
DadosTempo tempoAtual;
Acao acoes[MAX_ACOES];
int numAcoes = 0;
DadosGitHub github;
DadosClaude claude;

// copias tiradas no inicio de cada imagem
static DadosTempo tp;
static Acao ac[MAX_ACOES];
static DadosGitHub gh;
static DadosClaude cl;
static bool clAtivo = false;

TFT_eSPI tft;
TFT_eSprite ecra(&tft);

constexpr int LARG = 320;
constexpr int ALT = 170;

uint16_t FUNDO, COR_OLHOS, COR_BOCA, COR_ROSA, COR_BALAO, COR_CINZA, COR_AMARELO, COR_AZUL, COR_CORACAO, COR_VERDE,
    COR_VERMELHO, COR_LARANJA, COR_LUA_ESCURA;

// ---------- cara ----------

struct Cara {
  float olharX = 0, olharY = 0;  // -1..1
  float aberto = 1;              // 0 fechado, 1 aberto
  float feliz = 0;               // olhos em ^ ^
  float sono = 0;                // palpebra de cima a descer
  float espanto = 0;             // olhos maiores
  float sorriso = 0.35;          // -1 triste, 1 sorriso grande
  float boca = 0;                // boca aberta
  float corar = 0;               // bochechas
};
Cara atual, alvo;

void aproximar(float &a, float b, float k, float dt) { a += (b - a) * min(1.0f, k * dt); }

// ---------- estado ----------

enum class Vista { Cara, Relogio, Tempo, Lua, Acoes, GitHub, Claude };
Vista vista = Vista::Cara;
unsigned long vistaAte = 0;

unsigned long proximoOlhar = 0, proximoPiscar = 0, piscarInicio = 0;
unsigned long humorAte = 0, proximaAtividade = 0, ultimoToque = 0;
unsigned long acordadoAte = 0;
bool aDormir = false;

String fala;
unsigned long falaAte = 0, falaDesde = 0;
bool falaGrande = false;  // mais do que uma linha: a cara desce para dar espaco ao balao
float baixar = 0;         // quanto a cara esta descida (pixeis)
unsigned long proximaInspiracao = 0;
bool falaVisivel() { return fala.length() && millis() < falaAte; }

struct Coracao { float x, y, vy; int vida; };
Coracao coracoes[10];

bool wifiLigado = false, horaConfigurada = false;
int brilhoAtual = -1;

// para notar mudancas no Claude
bool clAtivoAntes = false;
int clCorrerAntes = 0;
bool pedidoAntes = false;

const char *DIAS[] = {"Domingo", "Segunda", "Terca", "Quarta", "Quinta", "Sexta", "Sabado"};
const char *MESES[] = {"Jan", "Fev", "Mar", "Abr", "Mai", "Jun", "Jul", "Ago", "Set", "Out", "Nov", "Dez"};

// ---------- utilidades ----------

bool horaValida() { return time(nullptr) > 1700000000; }

bool agora(tm &t) {
  if (!horaValida()) return false;
  time_t n = time(nullptr);
  localtime_r(&n, &t);
  return true;
}

void brilho(int b) {
  if (b == brilhoAtual) return;
  brilhoAtual = b;
  analogWrite(PIN_LCD_BL, b);
}

void dizer(const String &s, unsigned long ms = 3500) {
  fala = s;
  falaDesde = millis();
  falaAte = falaDesde + ms;
  falaGrande = ecra.textWidth(s, 4) > LARG - 36;
  Serial.printf("DeskBuddy diz: %s\n", s.c_str());
}

bool temPedido() { return clAtivo && !cl.pedidoId.isEmpty(); }

void humorBase() {
  alvo.feliz = 0;
  alvo.espanto = 0;
  alvo.boca = 0;
  alvo.corar = 0;
  if (clAtivo && cl.aCorrer > 0) {  // concentrado enquanto o Claude trabalha
    alvo.sono = 0.2f;
    alvo.sorriso = 0.15f;
    return;
  }
  bool tedio = millis() - ultimoToque > TEDIO_MS;
  alvo.sono = tedio ? 0.35f : 0;
  alvo.sorriso = tedio ? 0.0f : 0.35f;
}

void humor(float feliz, float sono, float espanto, float sorriso, float boca, float corar, unsigned long ms) {
  alvo.feliz = feliz;
  alvo.sono = sono;
  alvo.espanto = espanto;
  alvo.sorriso = sorriso;
  alvo.boca = boca;
  alvo.corar = corar;
  humorAte = millis() + ms;
}

void largarCoracoes(int n) {
  for (auto &c : coracoes) {
    if (n == 0) break;
    if (c.vida > 0) continue;
    c.x = random(40, LARG - 40);
    c.y = random(90, ALT);
    c.vy = random(30, 70) / 10.0f;
    c.vida = random(25, 45);
    n--;
  }
}

// categoria do codigo WMO: 0 sol, 1 sol e nuvens, 2 nuvens, 3 nevoeiro, 4 chuva, 5 neve, 6 trovoada
int categoriaTempo(int c) {
  if (c == 0) return 0;
  if (c <= 2) return 1;
  if (c == 3) return 2;
  if (c == 45 || c == 48) return 3;
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return 4;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return 5;
  if (c >= 95) return 6;
  return 2;
}

const char *descricaoTempo(int c) {
  switch (categoriaTempo(c)) {
    case 0: return "Ceu limpo";
    case 1: return "Algumas nuvens";
    case 2: return "Nublado";
    case 3: return "Nevoeiro";
    case 4: return c >= 80 ? "Aguaceiros" : (c <= 57 ? "Chuvisco" : "Chuva");
    case 5: return "Neve";
    default: return "Trovoada";
  }
}

// fase da lua: 0 nova, 0.25 quarto crescente, 0.5 cheia, 0.75 quarto minguante
float faseLua() {
  double dias = time(nullptr) / 86400.0 + 2440587.5 - 2451550.1;
  double f = fmod(dias / 29.530588853, 1.0);
  return f < 0 ? f + 1 : f;
}

bool paginaDisponivel(Vista v) {
  switch (v) {
    case Vista::Cara: return true;
    case Vista::Relogio: return true;
    case Vista::Tempo: return true;
    case Vista::Lua: return horaValida();
    case Vista::Acoes:
      for (int i = 0; i < numAcoes; i++)
        if (ac[i].ok) return true;
      return false;
    case Vista::GitHub: return gh.ok;
    case Vista::Claude: return clAtivo;
  }
  return false;
}

Vista proximaPagina(Vista v) {
  for (int i = 0; i < 7; i++) {
    v = (Vista)(((int)v + 1) % 7);
    if (paginaDisponivel(v)) return v;
  }
  return Vista::Cara;
}

// ---------- comportamento ----------

String fraseDoMomento() {
  tm t;
  bool temHora = agora(t);
  int r = random(100);
  if (millis() - ultimoToque > TEDIO_MS && r < 40) return "Brinca comigo!";
  if (tp.ok && r < 35) {
    int cat = categoriaTempo(tp.codigo);
    if (cat == 4 || cat == 6) return "Esta a chover!";
    if (tp.temperatura >= 28) return String("Que calor! ") + (int)round(tp.temperatura) + " graus";
    if (tp.temperatura <= 8) return String("Brrr... ") + (int)round(tp.temperatura) + " graus";
    if (cat == 0 && tp.deDia) return "Esta sol la fora!";
  }
  if (clAtivo && cl.tokensHoje > 0 && r < 45) return String(cl.tokensHoje / 1000) + "k tokens hoje!";
  if (temHora && r < 70) {
    int h = t.tm_hour;
    if (h >= 7 && h < 11) return "Bom dia!";
    if (h >= 12 && h < 14) return "Hora de almocar?";
    if (h >= 15 && h < 18) return random(2) ? "Ja bebeste agua?" : "Faz uma pausa!";
    if (h >= 19) return "Boa noite!";
  }
  const char *gerais[] = {"Ola!", "Estou aqui :)", "Bora trabalhar!", "Gosto desta mesa", "Hmm...", "La la la~"};
  return gerais[random(6)];
}

void mostrar(Vista v, unsigned long agoraMs, unsigned long ms = 8000) {
  vista = v;
  vistaAte = agoraMs + ms;
}

void escolherAtividade(unsigned long agoraMs) {
  int r = random(100);
  if (r < 12) mostrar(Vista::Relogio, agoraMs);
  else if (r < 20 && tp.ok) mostrar(Vista::Tempo, agoraMs);
  else if (r < 25 && paginaDisponivel(Vista::Lua)) mostrar(Vista::Lua, agoraMs);
  else if (r < 32 && paginaDisponivel(Vista::Acoes)) mostrar(Vista::Acoes, agoraMs);
  else if (r < 37 && gh.ok) mostrar(Vista::GitHub, agoraMs);
  else if (r < 45 && clAtivo) mostrar(Vista::Claude, agoraMs);
  else if (r < 65) {
    humor(0.6, 0, 0, 0.8, 0, 0, 3500);
    dizer(fraseDoMomento());
  } else if (r < 75) {
    humor(0, 0, 1, 0, 0.6, 0, 1500);  // espantado
  } else if (r < 85) {
    humor(1, 0, 0, 0.9, 0, 0.5, 3000);  // contente
  } else if (r < 93) {
    humor(0, 0.6, 0, 0, 1, 0, 2500);  // bocejo
    dizer("*boceja*", 2500);
  } else {
    humor(0, 0.2, 0, 0.2, 0.25, 0, 3000);  // assobiar
    dizer("fiu fiu~", 3000);
  }
}

void tratarWifi(unsigned long agoraMs) {
  bool ligado = WiFi.status() == WL_CONNECTED;
  if (ligado && !wifiLigado) {
    Serial.printf("WiFi ligado. IP da placa: %s\n", WiFi.localIP().toString().c_str());
    if (!horaConfigurada) {
      configTzTime(FUSO_HORARIO, "pool.ntp.org", "time.google.com");
      horaConfigurada = true;
    }
    humor(0.8, 0, 0.6, 0.8, 0, 0, 2500);
    dizer("Ja tenho internet!");
  } else if (!ligado && wifiLigado) {
    humor(0, 0, 0.3, -0.5, 0, 0, 3000);
    dizer("Perdi o WiFi...");
  }
  wifiLigado = ligado;
}

// reage ao que o Claude esta a fazer
void tratarEventosClaude(unsigned long agoraMs) {
  if (clAtivo && !clAtivoAntes) {
    humor(1, 0, 0.5, 0.9, 0, 0.4, 2500);
    dizer("Ola Claude!");
  } else if (!clAtivo && clAtivoAntes) {
    humor(0, 0.2, 0, -0.2, 0, 0, 2500);
    dizer("Adeus Claude...");
  }
  int correr = clAtivo ? cl.aCorrer : 0;
  if (correr > 0 && clCorrerAntes == 0) {
    acordadoAte = max(acordadoAte, agoraMs + 60000);
    humor(0, 0, 1, 0.4, 0.4, 0, 1500);
    dizer("O Claude esta a trabalhar!");
  } else if (correr == 0 && clCorrerAntes > 0) {
    humor(1, 0, 0, 1, 0, 0.3, 3000);
    dizer("O Claude acabou!");
  }
  if (correr > 0) acordadoAte = max(acordadoAte, agoraMs + 60000);

  bool pedido = temPedido();
  if (pedido && !pedidoAntes) acordadoAte = max(acordadoAte, agoraMs + 60000);
  clAtivoAntes = clAtivo;
  clCorrerAntes = correr;
  pedidoAntes = pedido;
}

void comportamento(unsigned long agoraMs) {
  tm t;
  bool noite = agora(t) && (t.tm_hour >= NOITE_INICIO || t.tm_hour < NOITE_FIM);
  bool dormir = noite && agoraMs > acordadoAte && !temPedido() && !cl.aEmparelhar && !portalAtivo();

  if (dormir) {
    if (!aDormir) {
      vista = Vista::Cara;
      aDormir = true;
    }
    brilho(BRILHO_NOITE);
    alvo = Cara();
    alvo.aberto = 0.05;
    alvo.sorriso = 0.15;
    alvo.olharY = 0.3;
    return;
  }
  if (aDormir) {
    aDormir = false;
    humor(0, 0.5, 0.8, 0, 0.5, 0, 2000);
    dizer(noite ? "Hm? Que foi?" : "Bom dia!");
  }
  alvo.aberto = 1;
  brilho(noite && !temPedido() ? BRILHO_NOITE * 3 : BRILHO_DIA);

  if (vista != Vista::Cara && agoraMs > vistaAte) vista = Vista::Cara;
  if (!paginaDisponivel(vista)) vista = Vista::Cara;

  bool focado = clAtivo && cl.aCorrer > 0;
  if (agoraMs > proximoOlhar) {
    bool centro = random(3) == 0;
    alvo.olharX = centro ? 0 : random(-100, 101) / 100.0f;
    alvo.olharY = centro ? 0 : random(-70, 71) / 100.0f;
    proximoOlhar = agoraMs + (focado ? random(300, 1200) : random(800, 3500));
  }
  if (agoraMs > proximoPiscar) {
    piscarInicio = agoraMs;
    proximoPiscar = agoraMs + (random(5) == 0 ? 280 : random(1800, 6000));
  }
  if (agoraMs > humorAte) {
    humorAte = agoraMs + 1000;
    humorBase();
  }
  // frase inspiradora de vez em quando (a primeira uns minutos depois de ligar)
  if (!proximaInspiracao) proximaInspiracao = agoraMs + random(60000, 120000);
  tm th;
  if ((long)(agoraMs - proximaInspiracao) >= 0 && vista == Vista::Cara && !falaVisivel() && !temPedido() &&
      agora(th)) {
    String f = fraseInspiradora(th);
    unsigned long dur = min(15000UL, 6000UL + f.length() * 100UL);
    humor(0.5, 0, 0, 0.8, 0, 0.3, dur);
    dizer(f, dur);
    proximaInspiracao = agoraMs + random(INSPIRACAO_MIN_MS, INSPIRACAO_MAX_MS);
    proximaAtividade = max(proximaAtividade, agoraMs + dur + 5000);
  }
  if (agoraMs > proximaAtividade) {
    if (vista == Vista::Cara) escolherAtividade(agoraMs);
    proximaAtividade = agoraMs + random(15000, 40000);
  }
}

// ---------- botoes ----------

bool carregado(int pino, bool &anterior, unsigned long &quando) {
  bool agoraBaixo = digitalRead(pino) == LOW;
  bool novo = agoraBaixo && !anterior && millis() - quando > 150;
  if (agoraBaixo != anterior) quando = millis();
  anterior = agoraBaixo;
  return novo;
}

void trocarEstilo();

void tratarBotoes(unsigned long agoraMs) {
  static bool b1 = false, b2 = false;
  static unsigned long t1 = 0, t2 = 0;
  // os dois botoes 3 segundos: abre a configuracao do WiFi
  static unsigned long ambosDesde = 0;
  if (digitalRead(PIN_BUTTON_1) == LOW && digitalRead(PIN_BUTTON_2) == LOW) {
    if (!ambosDesde) ambosDesde = agoraMs;
    else if (agoraMs - ambosDesde > 3000 && !portalAtivo()) abrirPortal();
  } else {
    ambosDesde = 0;
  }
  // botao de cima 1,5 s: muda de cara
  static unsigned long cimaDesde = 0;
  static bool trocou = false;
  if (digitalRead(PIN_BUTTON_2) == LOW && digitalRead(PIN_BUTTON_1) == HIGH) {
    if (!cimaDesde) cimaDesde = agoraMs;
    else if (!trocou && agoraMs - cimaDesde > 1500 && !temPedido() && !portalAtivo()) {
      trocou = true;
      vista = Vista::Cara;
      ultimoToque = agoraMs;
      trocarEstilo();
    }
  } else {
    cimaDesde = 0;
    trocou = false;
  }
  bool baixo = carregado(PIN_BUTTON_1, b1, t1);
  bool cima = carregado(PIN_BUTTON_2, b2, t2);
  if (!baixo && !cima) return;
  // configuracao aberta com os botoes: outro toque fecha-a
  if (portalManual() && ambosDesde == 0 && !temPedido()) {
    fecharPortal();
    ultimoToque = agoraMs;
    dizer("Pronto, WiFi como estava.", 3000);
    return;
  }

  ultimoToque = agoraMs;
  if (aDormir) acordadoAte = agoraMs + 30000;

  if (temPedido()) {
    decidirClaude(cima);
    vista = Vista::Cara;
    if (cima) {
      humor(1, 0, 0, 1, 0, 0.3, 2500);
      dizer("Aprovado!", 2500);
    } else {
      humor(0, 0, 0.3, -0.4, 0, 0, 2500);
      dizer("Negado.", 2500);
    }
    return;
  }

  if (baixo) {
    mostrar(proximaPagina(vista), agoraMs, 10000);
    proximaAtividade = agoraMs + 20000;
  }
  if (cima) {
    vista = Vista::Cara;
    humor(1, 0, 0, 1, 0, 1, 2500);
    largarCoracoes(5);
    const char *f[] = {"Hehe!", "Gosto disso!", "<3", "Mais!", "Obrigado!"};
    dizer(f[random(5)], 2500);
    proximaAtividade = agoraMs + 15000;
  }
}

// ---------- desenho: cara ----------

// Caras do DeskBuddy. Todas usam o mesmo estado (olhar, piscar, humor, boca, corar),
// so muda o desenho. Muda-se com o botao de cima carregado 1,5 s; a escolha fica guardada.
enum class Estilo { Classico, Robo, Gato, Fantasma, Total };
Estilo estilo = Estilo::Classico;
const char *NOMES_ESTILO[] = {"Sou eu outra vez!", "Agora sou um robo!", "Miau! Sou um gato!", "Buuu! Sou um fantasma!"};

uint16_t COR_ROBO, COR_GATO, COR_FANTASMA, COR_FANTASMA_OLHOS;

void guardarEstilo() {
  Preferences p;
  p.begin("buddy", false);
  p.putUChar("cara", (uint8_t)estilo);
  p.end();
}

void lerEstilo() {
  Preferences p;
  p.begin("buddy", false);
  uint8_t e = p.getUChar("cara", 0);
  p.end();
  estilo = e < (uint8_t)Estilo::Total ? (Estilo)e : Estilo::Classico;
}

void trocarEstilo() {
  estilo = (Estilo)(((int)estilo + 1) % (int)Estilo::Total);
  guardarEstilo();
  humor(1, 0, 0.6, 1, 0, 0.4, 3000);
  dizer(NOMES_ESTILO[(int)estilo], 3000);
}

// Olho generico: retangulo arredondado que pisca, se espanta, fica feliz (^) ou com sono.
// "fundo" e a cor por tras do olho (para os recortes); "pupila" desenha a pupila de gato.
void desenharOlho(int cx, int cy, float piscar, int w0, int h0, int raio, uint16_t cor, uint16_t fundo, bool brilho,
                  bool pupila = false) {
  float s = 1 + 0.18f * atual.espanto;
  int w = w0 * s;
  int h = max(6, (int)(h0 * s * atual.aberto * piscar));
  int x = cx - w / 2, y = cy - h / 2;
  ecra.fillRoundRect(x, y, w, h, min(raio, h / 2), cor);
  if (pupila && h > 20) {
    int pw = 4 + (int)(atual.espanto * 8);  // espantado: pupila redonda
    ecra.fillEllipse(cx + (int)(atual.olharX * 6), cy, pw, max(3, h / 2 - 5), FUNDO);
  }
  if (brilho && h > 24) ecra.fillCircle(x + w * 0.7f, y + h * 0.28f, max(3, w / 10), TFT_WHITE);
  if (atual.feliz > 0.02f) {
    int r = w * 0.8f;
    ecra.fillCircle(cx, y + h + r - (int)(atual.feliz * h * 0.6f), r, fundo);
  }
  if (atual.sono > 0.02f) ecra.fillRect(x - 2, y - 2, w + 4, (int)(atual.sono * h * 0.6f) + 2, fundo);
}

void desenharCoracao(int x, int y, int s, uint16_t c) {
  ecra.fillCircle(x - s / 2, y, s / 2 + 1, c);
  ecra.fillCircle(x + s / 2, y, s / 2 + 1, c);
  ecra.fillTriangle(x - s - 1, y + 1, x + s + 1, y + 1, x, y + s + s / 2, c);
}

// sorriso em arco (sorriso -1 triste .. 1 contente), feito de pontos de raio r
void desenharSorriso(int mx, int my, int meia, int r, uint16_t cor) {
  for (int i = -meia; i <= meia; i++) {
    float t = i / (float)meia;
    int y = my + atual.sorriso * 8 * (1 - t * t) - atual.sorriso * 4;
    ecra.fillCircle(mx + i, y, r, cor);
  }
}

void desenharCara(unsigned long agoraMs) {
  float piscar = 1;
  unsigned long dp = agoraMs - piscarInicio;
  if (dp < 140) piscar = fabsf(1 - dp / 70.0f);

  int dx = atual.olharX * 16, dy = atual.olharY * 12;
  if (baixar > 1) dy = max(dy, 0) + (int)baixar;  // balao grande: a cara desce e nao olha para cima
  int mx = 160 + dx / 2, my = 140 + dy / 3 + (int)(baixar * 0.4f);

  // a falar: a boca mexe-se enquanto o balao aparece
  float boca = atual.boca;
  unsigned long aFalar = agoraMs - falaDesde;
  if (falaVisivel() && aFalar < min(4000UL, 400UL + fala.length() * 55UL))
    boca = max(boca, 0.12f + 0.22f * fabsf(sinf(aFalar / 85.0f)));

  switch (estilo) {
    case Estilo::Classico: {
      desenharOlho(112 + dx, 82 + dy, piscar, 52, 70, 16, COR_OLHOS, FUNDO, true);
      desenharOlho(208 + dx, 82 + dy, piscar, 52, 70, 16, COR_OLHOS, FUNDO, true);
      if (atual.corar > 0.05f) {
        ecra.fillEllipse(84 + dx, 128 + dy, 14 * atual.corar, 6 * atual.corar, COR_ROSA);
        ecra.fillEllipse(236 + dx, 128 + dy, 14 * atual.corar, 6 * atual.corar, COR_ROSA);
      }
      if (boca > 0.08f) {
        ecra.fillEllipse(mx, my, 8 + 5 * boca, 3 + 10 * boca, COR_BOCA);
        ecra.drawEllipse(mx, my, 8 + 5 * boca, 3 + 10 * boca, COR_OLHOS);
      } else {
        desenharSorriso(mx, my, 20, 2, COR_OLHOS);
      }
      break;
    }

    case Estilo::Robo: {
      // antena com luz a piscar e parafusos de lado
      int ax = 160 + dx / 2, topo = 82 + dy - 52;
      ecra.drawWideLine(ax, topo, ax, topo - 18, 3, COR_CINZA, FUNDO);
      bool luz = (agoraMs / 700) % 2 || (clAtivo && cl.aCorrer > 0 && (agoraMs / 150) % 2);
      ecra.fillCircle(ax, topo - 22, 6, luz ? COR_VERMELHO : COR_BALAO);
      ecra.drawRoundRect(52 + dx / 2, topo, 216, 140, 18, COR_CINZA);
      for (int lado = 0; lado < 2; lado++) {
        int bx = lado ? 268 + dx / 2 : 52 + dx / 2;
        ecra.fillRect(lado ? bx : bx - 10, 82 + dy - 10, 10, 20, COR_CINZA);
      }
      desenharOlho(118 + dx, 80 + dy, piscar, 50, 56, 4, COR_ROBO, FUNDO, false);
      desenharOlho(202 + dx, 80 + dy, piscar, 50, 56, 4, COR_ROBO, FUNDO, false);
      if (atual.corar > 0.05f) {  // bochechas em "LED"
        for (int i = 0; i < 3; i++) {
          ecra.fillRect(80 + dx + i * 7, 122 + dy, 4, 4, COR_ROSA);
          ecra.fillRect(226 + dx + i * 7, 122 + dy, 4, 4, COR_ROSA);
        }
      }
      // boca de LEDs: quadradinhos em arco, ou um retangulo aberto
      if (boca > 0.08f) {
        int bw = 26 + 12 * boca, bh = 6 + 20 * boca;
        ecra.fillRect(mx - bw / 2, my - bh / 2, bw, bh, COR_BOCA);
        ecra.drawRect(mx - bw / 2, my - bh / 2, bw, bh, COR_ROBO);
      } else {
        for (int i = -24; i <= 24; i += 8) {
          float t = i / 24.0f;
          int y = my + atual.sorriso * 8 * (1 - t * t) - atual.sorriso * 4;
          ecra.fillRect(mx + i - 3, y - 3, 6, 6, COR_ROBO);
        }
      }
      break;
    }

    case Estilo::Gato: {
      // orelhas
      for (int lado = -1; lado <= 1; lado += 2) {
        int ox = 160 + lado * 72 + dx / 2, oy = 40 + dy / 2;
        ecra.fillTriangle(ox - 28, oy + 8, ox + 28, oy + 8, ox + lado * 14, oy - 32, COR_GATO);
        ecra.fillTriangle(ox - 15, oy + 6, ox + 15, oy + 6, ox + lado * 10, oy - 18, COR_ROSA);
      }
      desenharOlho(116 + dx, 84 + dy, piscar, 46, 54, 23, COR_GATO, FUNDO, true, true);
      desenharOlho(204 + dx, 84 + dy, piscar, 46, 54, 23, COR_GATO, FUNDO, true, true);
      if (atual.corar > 0.05f) {
        ecra.fillEllipse(86 + dx, 122 + dy, 12 * atual.corar, 5 * atual.corar, COR_ROSA);
        ecra.fillEllipse(234 + dx, 122 + dy, 12 * atual.corar, 5 * atual.corar, COR_ROSA);
      }
      // bigodes
      for (int lado = -1; lado <= 1; lado += 2) {
        for (int k = -1; k <= 1; k++) {
          ecra.drawLine(mx + lado * 30, my - 6 + k * 5, mx + lado * 72, my - 10 + k * 11, COR_CINZA);
        }
      }
      // nariz
      ecra.fillTriangle(mx - 6, my - 12, mx + 6, my - 12, mx, my - 6, COR_ROSA);
      if (boca > 0.08f) {
        ecra.fillEllipse(mx, my + 2, 6 + 5 * boca, 2 + 9 * boca, COR_BOCA);
        ecra.drawEllipse(mx, my + 2, 6 + 5 * boca, 2 + 9 * boca, COR_GATO);
      } else {
        // boca em "w"
        float curva = 2 + max(0.0f, atual.sorriso) * 4;
        for (int i = -14; i <= 14; i++) {
          float t = (abs(i) - 7) / 7.0f;
          int y = my - 4 + curva * (1 - t * t) - (atual.sorriso < 0 ? atual.sorriso * 6 : 0);
          ecra.fillCircle(mx + i, y, 1, COR_GATO);
        }
      }
      break;
    }

    case Estilo::Fantasma: {
      // corpo a flutuar, com a bainha ondulada
      int fy = (int)(sinf(agoraMs / 600.0f) * 4) + dy / 2;
      int cx = 160 + dx / 2, topo = 14 + fy;
      ecra.fillRoundRect(cx - 92, topo, 184, 170, 80, COR_FANTASMA);
      int onda = (agoraMs / 60) % 36;
      for (int k = -1; k < 7; k++) ecra.fillCircle(cx - 92 + k * 36 + onda, 172, 15, FUNDO);
      desenharOlho(124 + dx, 78 + dy + fy / 2, piscar, 36, 50, 18, COR_FANTASMA_OLHOS, COR_FANTASMA, true);
      desenharOlho(196 + dx, 78 + dy + fy / 2, piscar, 36, 50, 18, COR_FANTASMA_OLHOS, COR_FANTASMA, true);
      if (atual.corar > 0.05f) {
        ecra.fillEllipse(98 + dx, 116 + dy, 12 * atual.corar, 5 * atual.corar, COR_ROSA);
        ecra.fillEllipse(222 + dx, 116 + dy, 12 * atual.corar, 5 * atual.corar, COR_ROSA);
      }
      int by = my - 8 + fy / 2;
      if (boca > 0.08f) {
        ecra.fillEllipse(mx, by, 7 + 5 * boca, 4 + 10 * boca, COR_FANTASMA_OLHOS);
      } else {
        desenharSorriso(mx, by, 14, 2, COR_FANTASMA_OLHOS);
      }
      break;
    }

    default: break;
  }

  if (aDormir) {
    ecra.setTextDatum(MC_DATUM);
    ecra.setTextColor(COR_CINZA);
    for (int i = 0; i < 3; i++) {
      float f = ((agoraMs / 30 + i * 33) % 100) / 100.0f;
      ecra.drawString("z", 270 + i * 14 + f * 10, 70 - f * 60, 2 + (i > 0 ? 2 : 0));
    }
  }

  // o Claude esta a trabalhar: tres pontinhos a andar por baixo da boca
  if (clAtivo && cl.aCorrer > 0 && !aDormir) {
    int passo = (agoraMs / 250) % 4;
    for (int i = 0; i < 3; i++) ecra.fillCircle(150 + i * 10, 164, 2, i < passo ? COR_LARANJA : COR_BALAO);
  }
}

// ---------- desenho: paginas ----------

void titulo(const char *t) {
  ecra.setTextDatum(TC_DATUM);
  ecra.setTextColor(COR_CINZA);
  ecra.drawString(t, LARG / 2, 4, 2);
}

void desenharGraus(int x, int y, int r, uint16_t c) {
  ecra.drawCircle(x, y, r, c);
  ecra.drawCircle(x, y, r - 1, c);
}

void desenharRelogio() {
  tm t;
  ecra.setTextDatum(MC_DATUM);
  ecra.setTextColor(COR_OLHOS);
  if (!agora(t)) {
    ecra.drawString("--:--", LARG / 2, 70, 7);
    ecra.setTextColor(COR_CINZA);
    ecra.drawString("A acertar a hora...", LARG / 2, 140, 4);
    return;
  }
  char hhmm[6];
  snprintf(hhmm, sizeof hhmm, "%02d:%02d", t.tm_hour, t.tm_min);
  ecra.drawString(hhmm, LARG / 2, 68, 8);
  char data[32];
  snprintf(data, sizeof data, "%s, %d %s", DIAS[t.tm_wday], t.tm_mday, MESES[t.tm_mon]);
  ecra.setTextColor(TFT_WHITE);
  ecra.drawString(data, LARG / 2, 145, 4);
  ecra.fillRect(40, 160, 240 * t.tm_sec / 59, 3, COR_CINZA);
}

void desenharNuvem(int x, int y, uint16_t c) {
  ecra.fillCircle(x - 20, y + 6, 16, c);
  ecra.fillCircle(x + 2, y - 4, 22, c);
  ecra.fillCircle(x + 24, y + 6, 16, c);
  ecra.fillRect(x - 20, y + 6, 44, 17, c);
}

void desenharSolOuLua(int x, int y, int r) {
  if (tp.deDia) {
    for (int a = 0; a < 360; a += 45) {
      float rad = a * DEG_TO_RAD;
      ecra.drawWideLine(x + cosf(rad) * (r + 5), y + sinf(rad) * (r + 5), x + cosf(rad) * (r + 13),
                        y + sinf(rad) * (r + 13), 3, COR_AMARELO, FUNDO);
    }
    ecra.fillCircle(x, y, r, COR_AMARELO);
  } else {
    ecra.fillCircle(x, y, r, COR_AMARELO);
    ecra.fillCircle(x + r / 2, y - r / 3, r, FUNDO);
  }
}

void desenharIconeTempo(int x, int y) {
  switch (categoriaTempo(tp.codigo)) {
    case 0: desenharSolOuLua(x, y, 24); break;
    case 1:
      desenharSolOuLua(x + 16, y - 16, 18);
      desenharNuvem(x - 4, y + 8, TFT_WHITE);
      break;
    case 3:
      for (int i = 0; i < 4; i++) ecra.fillRoundRect(x - 36 + (i % 2) * 8, y - 22 + i * 14, 64, 5, 2, COR_CINZA);
      break;
    case 4:
      desenharNuvem(x, y - 8, COR_CINZA);
      for (int i = 0; i < 4; i++) ecra.drawWideLine(x - 22 + i * 14, y + 22, x - 28 + i * 14, y + 36, 3, COR_AZUL, FUNDO);
      break;
    case 5:
      desenharNuvem(x, y - 8, TFT_WHITE);
      for (int i = 0; i < 4; i++) ecra.fillCircle(x - 22 + i * 14, y + 28 + (i % 2) * 6, 3, TFT_WHITE);
      break;
    case 6:
      desenharNuvem(x, y - 8, COR_CINZA);
      ecra.fillTriangle(x + 2, y + 14, x - 10, y + 32, x + 2, y + 30, COR_AMARELO);
      ecra.fillTriangle(x - 2, y + 28, x + 8, y + 28, x - 6, y + 46, COR_AMARELO);
      break;
    default: desenharNuvem(x, y, COR_CINZA); break;
  }
}

void desenharTempo() {
  ecra.setTextDatum(MC_DATUM);
  if (!tp.ok) {
    ecra.setTextColor(COR_CINZA);
    ecra.drawString(wifiLigado ? "A ver o tempo..." : "Sem WiFi", LARG / 2, ALT / 2, 4);
    return;
  }
  desenharIconeTempo(80, 70);
  char temp[8];
  snprintf(temp, sizeof temp, "%d", (int)round(tp.temperatura));
  ecra.setTextColor(TFT_WHITE);
  ecra.setTextDatum(MR_DATUM);
  ecra.drawString(temp, 250, 70, 7);
  desenharGraus(262, 52, 6, TFT_WHITE);
  ecra.setTextDatum(ML_DATUM);
  ecra.drawString("C", 272, 72, 4);
  ecra.setTextDatum(MC_DATUM);
  ecra.setTextColor(COR_OLHOS);
  ecra.drawString(descricaoTempo(tp.codigo), LARG / 2, 145, 4);
}

void desenharLua() {
  float f = faseLua();
  const int cx = 75, cy = 88, r = 56;
  ecra.fillCircle(cx, cy, r, COR_LUA_ESCURA);
  float k = cosf(2 * PI * f);
  for (int y = -r; y <= r; y++) {
    float w = sqrtf((float)(r * r - y * y));
    float a, b;  // parte iluminada, da esquerda para a direita
    if (f < 0.5f) { a = k * w; b = w; }   // a crescer: luz a direita
    else { a = -w; b = -k * w; }          // a minguar: luz a esquerda
    if (b > a) ecra.drawFastHLine(cx + (int)a, cy + y, (int)(b - a) + 1, TFT_LIGHTGREY);
  }

  const char *nomes[8][2] = {{"Lua", "nova"},           {"Lua", "crescente"}, {"Quarto", "crescente"},
                             {"Crescente", "gibosa"},   {"Lua", "cheia"},     {"Minguante", "gibosa"},
                             {"Quarto", "minguante"},   {"Lua", "minguante"}};
  int i = (int)floorf(f * 8 + 0.5f) % 8;
  ecra.setTextDatum(TL_DATUM);
  ecra.setTextColor(TFT_WHITE);
  ecra.drawString(nomes[i][0], 150, 28, 4);
  ecra.drawString(nomes[i][1], 150, 56, 4);
  int luz = (int)round((1 - k) / 2 * 100);
  float diasCheia = (f < 0.5f ? 0.5f - f : 1.5f - f) * 29.53f;
  ecra.setTextColor(COR_CINZA);
  ecra.drawString(String(luz) + "% iluminada", 150, 100, 2);
  int d = (int)round(diasCheia);
  ecra.drawString(d == 0 || d >= 29 ? String("Cheia hoje!") : String("Cheia daqui a ") + d + (d == 1 ? " dia" : " dias"),
                  150, 122, 2);
}

String formatarPreco(float p) {
  char b[16];
  if (p >= 1000) snprintf(b, sizeof b, "%.0f", p);
  else if (p >= 10) snprintf(b, sizeof b, "%.2f", p);
  else snprintf(b, sizeof b, "%.4f", p);
  return b;
}

void desenharAcoes() {
  titulo("Mercados");
  int y = 26;
  for (int i = 0; i < numAcoes; i++, y += 36) {
    String nome = ac[i].simbolo;
    nome.replace("^", "");
    nome.replace("=X", "");
    ecra.setTextColor(TFT_WHITE);
    ecra.setTextDatum(ML_DATUM);
    ecra.drawString(nome, 10, y + 14, 4);
    if (!ac[i].ok) {
      ecra.setTextColor(COR_CINZA);
      ecra.setTextDatum(MR_DATUM);
      ecra.drawString("...", 310, y + 14, 4);
      continue;
    }
    ecra.setTextDatum(MR_DATUM);
    ecra.drawString(formatarPreco(ac[i].preco), 225, y + 14, 4);
    char v[12];
    snprintf(v, sizeof v, "%+.1f%%", ac[i].variacao);
    ecra.setTextColor(ac[i].variacao >= 0 ? COR_VERDE : COR_VERMELHO);
    ecra.drawString(v, 312, y + 14, 4);
  }
}

void contador(int x, int valor, const char *nome) {
  ecra.setTextDatum(MC_DATUM);
  ecra.setTextColor(TFT_WHITE);
  ecra.drawString(String(valor), x, 78, valor < 1000 ? 7 : 4);
  ecra.setTextColor(COR_CINZA);
  ecra.drawString(nome, x, 122, 2);
}

void desenharGitHub() {
  titulo("GitHub @" GITHUB_UTILIZADOR);
  contador(55, gh.seguidores, "seguidores");
  contador(160, gh.repos, "repositorios");
  contador(265, gh.estrelas, "estrelas");
}

void desenharPaginaClaude() {
  titulo("Claude");
  ecra.setTextDatum(TL_DATUM);
  ecra.setTextColor(COR_LARANJA);
  String linha = String(cl.total) + (cl.total == 1 ? " sessao" : " sessoes");
  if (cl.aCorrer) linha += String(", ") + cl.aCorrer + " a trabalhar";
  ecra.drawString(linha, 12, 28, 4);
  ecra.setTextColor(TFT_WHITE);
  if (cl.msg.length()) ecra.drawString(cl.msg.substring(0, 44), 12, 64, 2);
  ecra.setTextColor(COR_CINZA);
  if (cl.entrada.length()) ecra.drawString(cl.entrada.substring(0, 44), 12, 86, 2);
  ecra.setTextColor(TFT_WHITE);
  ecra.drawString(String(cl.tokensHoje / 1000) + "k tokens hoje", 12, 120, 4);
}

void desenharPedido(unsigned long agoraMs) {
  // moldura a piscar: o DeskBuddy esta impaciente
  uint16_t moldura = (agoraMs / 400) % 2 ? COR_LARANJA : COR_AMARELO;
  for (int i = 0; i < 3; i++) ecra.drawRoundRect(i, i, LARG - 2 * i, ALT - 2 * i, 10, moldura);

  ecra.setTextDatum(TC_DATUM);
  ecra.setTextColor(COR_LARANJA);
  ecra.drawString("O Claude pede autorizacao", LARG / 2, 8, 2);
  ecra.setTextColor(TFT_WHITE);
  ecra.drawString(cl.pedidoFerramenta.substring(0, 20), LARG / 2, 28, 4);

  ecra.setTextDatum(TL_DATUM);
  ecra.setTextColor(COR_CINZA);
  String dica = cl.pedidoDica;
  for (int l = 0; l < 3 && dica.length(); l++) {
    ecra.drawString(dica.substring(0, 46), 12, 62 + l * 18, 2);
    dica = dica.substring(min((int)dica.length(), 46));
  }

  // olhos impacientes a olhar para os botoes
  int ox = ((agoraMs / 300) % 2) ? -3 : 3;
  ecra.fillRoundRect(146 + ox, 128, 10, 16, 4, COR_OLHOS);
  ecra.fillRoundRect(164 + ox, 128, 10, 16, 4, COR_OLHOS);

  ecra.setTextDatum(BL_DATUM);
  ecra.setTextColor(COR_VERMELHO);
  ecra.drawString("Baixo: NAO", 12, 162, 4);
  ecra.setTextDatum(BR_DATUM);
  ecra.setTextColor(COR_VERDE);
  ecra.drawString("Cima: SIM", 308, 162, 4);
}

void desenharEmparelhar() {
  ecra.setTextDatum(TC_DATUM);
  ecra.setTextColor(COR_LARANJA);
  ecra.drawString("Emparelhar com o Claude", LARG / 2, 10, 4);
  char cod[8];
  snprintf(cod, sizeof cod, "%06lu", (unsigned long)cl.codigoEmparelhar);
  ecra.setTextColor(TFT_WHITE);
  ecra.setTextDatum(MC_DATUM);
  ecra.drawString(cod, LARG / 2, 88, 7);
  ecra.setTextColor(COR_CINZA);
  ecra.drawString("Escreve este codigo no PC", LARG / 2, 145, 2);
}

// Sem WiFi: QR code para o telemovel entrar na rede do DeskBuddy e depois abrir a pagina.
void desenharPortal(unsigned long agoraMs) {
  static String textoAntes;
  static QRCode qr;
  static uint8_t dadosQR[106];  // qrcode_getBufferSize(3)
  static bool qrOk = false;
  String texto = portalTextoQR();
  if (texto != textoAntes) {
    textoAntes = texto;
    qrOk = qrcode_initText(&qr, dadosQR, 3, ECC_LOW, texto.c_str()) == 0;
  }

  const int lado = 164, escala = 5;
  ecra.fillRoundRect(3, 3, lado, lado, 6, TFT_WHITE);
  if (qrOk) {
    int margem = 3 + (lado - qr.size * escala) / 2;
    for (int y = 0; y < qr.size; y++)
      for (int x = 0; x < qr.size; x++)
        if (qrcode_getModule(&qr, x, y)) ecra.fillRect(margem + x * escala, margem + y * escala, escala, escala, TFT_BLACK);
  }

  const int x = 176;
  ecra.setTextDatum(TL_DATUM);
  if (portalTemCliente()) {
    ecra.setTextColor(COR_VERDE);
    ecra.drawString("Ligado!", x, 6, 4);
    ecra.setTextColor(TFT_WHITE);
    ecra.drawString("Se a pagina nao", x, 42, 2);
    ecra.drawString("abrir sozinha, le", x, 60, 2);
    ecra.drawString("o QR ou abre:", x, 78, 2);
    ecra.setTextColor(COR_OLHOS);
    ecra.drawString("192.168.4.1", x, 104, 4);
  } else {
    ecra.setTextColor((agoraMs / 600) % 2 ? COR_LARANJA : COR_AMARELO);
    ecra.drawString(portalManual() ? "Nova rede" : "Sem WiFi", x, 6, 4);
    ecra.setTextColor(TFT_WHITE);
    ecra.drawString("Le o QR com o", x, 38, 2);
    ecra.drawString("telemovel", x, 56, 2);
    ecra.setTextColor(COR_CINZA);
    ecra.drawString("Rede", x, 84, 2);
    ecra.drawString("Senha", x, 124, 2);
    ecra.setTextColor(COR_OLHOS);
    ecra.drawString(portalRede(), x, 100, 2);
    ecra.drawString(portalPassword(), x, 140, 4);
  }
}

// Parte o texto em linhas que cabem em "largura" com a fonte dada. Devolve o numero de linhas.
int partirLinhas(const String &texto, int fonte, int largura, String linhas[], int maxLinhas) {
  int n = 0;
  String atualL;
  int i = 0;
  while (i < (int)texto.length()) {
    int fim = texto.indexOf(' ', i);
    if (fim < 0) fim = texto.length();
    String palavra = texto.substring(i, fim);
    i = fim + 1;
    String tentativa = atualL.isEmpty() ? palavra : atualL + " " + palavra;
    if (ecra.textWidth(tentativa, fonte) <= largura) {
      atualL = tentativa;
      continue;
    }
    if (atualL.isEmpty() || n >= maxLinhas - 1) {  // nao cabe: fica o que couber
      if (atualL.length() && n < maxLinhas) linhas[n++] = atualL;
      return maxLinhas + 1;
    }
    linhas[n++] = atualL;
    atualL = palavra;
  }
  if (atualL.length()) linhas[n++] = atualL;
  return n;
}

// Balao de fala por cima da cara. Frases curtas: uma linha grande. Frases compridas: balao maior
// com um bico a apontar para a boca (e a cara desce um pouco para lhe dar espaco).
void desenharFala(unsigned long agoraMs) {
  if (!falaVisivel()) return;
  String linhas[3];
  const int largMax = LARG - 36;
  int fonte = 4, n = partirLinhas(fala, 4, largMax, linhas, 2), passo = 24;
  if (n > 2) {
    fonte = 2;
    passo = 17;
    n = partirLinhas(fala, 2, largMax, linhas, 3);
    if (n > 3) n = 3;  // corta o que sobrar (as frases sao escritas para caber)
  }
  int w = 0;
  for (int i = 0; i < n; i++) w = max(w, (int)ecra.textWidth(linhas[i], fonte));
  w = min(LARG - 8, w + 28);
  int h = n * passo + (fonte == 4 ? 8 : 10);
  int x = (LARG - w) / 2, y = 3;
  // aparece a crescer
  unsigned long desde = agoraMs - falaDesde;
  if (desde < 150) {
    int dw = w * (150 - desde) / 300, dh = h * (150 - desde) / 300;
    ecra.fillRoundRect(x + dw, y + dh, w - 2 * dw, h - 2 * dh, 12, COR_BALAO);
    return;
  }
  ecra.fillRoundRect(x, y, w, h, 12, COR_BALAO);
  if (n > 1) {  // bico
    int bx = 172;
    ecra.fillTriangle(bx - 8, y + h - 1, bx + 8, y + h - 1, bx - 4, y + h + 8, COR_BALAO);
  }
  ecra.setTextDatum(TC_DATUM);
  ecra.setTextColor(TFT_WHITE);
  for (int i = 0; i < n; i++) ecra.drawString(linhas[i], LARG / 2, y + (fonte == 4 ? 5 : 5) + i * passo, fonte);
}

void desenhar(unsigned long agoraMs) {
  ecra.fillSprite(FUNDO);
  if (cl.aEmparelhar) {
    desenharEmparelhar();
  } else if (temPedido()) {
    desenharPedido(agoraMs);
  } else if (portalAtivo()) {
    desenharPortal(agoraMs);
  } else {
    switch (vista) {
      case Vista::Cara: desenharCara(agoraMs); break;
      case Vista::Relogio: desenharRelogio(); break;
      case Vista::Tempo: desenharTempo(); break;
      case Vista::Lua: desenharLua(); break;
      case Vista::Acoes: desenharAcoes(); break;
      case Vista::GitHub: desenharGitHub(); break;
      case Vista::Claude: desenharPaginaClaude(); break;
    }
    for (auto &c : coracoes) {
      if (c.vida <= 0) continue;
      c.y -= c.vy;
      c.vida--;
      desenharCoracao(c.x, c.y, 7, COR_CORACAO);
    }
    if (vista == Vista::Cara) desenharFala(agoraMs);
    // pontos no canto: WiFi (verde/vermelho) e Claude (laranja)
    ecra.fillCircle(LARG - 7, ALT - 7, 3, wifiLigado ? TFT_DARKGREEN : ((agoraMs / 500) % 2 ? TFT_RED : FUNDO));
    if (clAtivo) ecra.fillCircle(LARG - 17, ALT - 7, 3, COR_LARANJA);
  }
  ecra.pushSprite(0, 0);
}

void animar(float dt) {
  aproximar(atual.olharX, alvo.olharX, 10, dt);
  aproximar(atual.olharY, alvo.olharY, 10, dt);
  aproximar(atual.aberto, alvo.aberto, 4, dt);
  aproximar(atual.feliz, alvo.feliz, 8, dt);
  aproximar(atual.sono, alvo.sono, 4, dt);
  aproximar(atual.espanto, alvo.espanto, 10, dt);
  aproximar(atual.sorriso, alvo.sorriso, 6, dt);
  aproximar(atual.boca, alvo.boca, 8, dt);
  aproximar(atual.corar, alvo.corar, 5, dt);
  aproximar(baixar, vista == Vista::Cara && falaVisivel() && falaGrande ? 20.0f : 0.0f, 8, dt);
}

void copiarDados() {
  clAtivo = claudeAtivo();
  Trinco t;
  tp = tempoAtual;
  for (int i = 0; i < numAcoes; i++) ac[i] = acoes[i];
  gh = github;
  cl = claude;
}

// ---------- arduino ----------

void setup() {
  pinMode(PIN_POWER_ON, OUTPUT);
  digitalWrite(PIN_POWER_ON, HIGH);
  pinMode(PIN_BUTTON_1, INPUT_PULLUP);
  pinMode(PIN_BUTTON_2, INPUT_PULLUP);
  Serial.begin(115200);
  randomSeed(esp_random());
  trinco = xSemaphoreCreateMutex();

  tft.init();
  tft.setRotation(1);  // deitado: 320 x 170
  tft.fillScreen(TFT_BLACK);
  pinMode(PIN_LCD_BL, OUTPUT);
  brilho(BRILHO_DIA);

  FUNDO = TFT_BLACK;
  COR_OLHOS = tft.color565(90, 230, 255);
  COR_BOCA = tft.color565(120, 20, 40);
  COR_ROSA = tft.color565(255, 110, 150);
  COR_BALAO = tft.color565(40, 44, 60);
  COR_CINZA = tft.color565(130, 140, 160);
  COR_AMARELO = tft.color565(255, 210, 40);
  COR_AZUL = tft.color565(80, 150, 255);
  COR_CORACAO = tft.color565(255, 70, 110);
  COR_VERDE = tft.color565(60, 220, 110);
  COR_VERMELHO = tft.color565(255, 80, 80);
  COR_LARANJA = tft.color565(230, 130, 80);
  COR_LUA_ESCURA = tft.color565(35, 38, 50);
  COR_ROBO = tft.color565(90, 255, 150);
  COR_GATO = tft.color565(255, 190, 70);
  COR_FANTASMA = tft.color565(225, 230, 250);
  COR_FANTASMA_OLHOS = tft.color565(40, 36, 70);
  lerEstilo();

  ecra.setColorDepth(16);
  if (!ecra.createSprite(LARG, ALT)) Serial.println("Sem memoria para o ecra!");
  Serial.printf("PSRAM: %u bytes, heap livre: %u\n", ESP.getPsramSize(), ESP.getFreeHeap());

  ultimoToque = millis();
  proximaAtividade = millis() + 12000;
  ligarWifi();
  iniciarTarefaRede();
  iniciarClaude();
  dizer("Ola! A ligar ao WiFi...", 5000);
  humor(0.8, 0, 0, 0.8, 0, 0, 3000);
}

void loop() {
  static unsigned long ultimo = millis();
  unsigned long agoraMs = millis();
  float dt = (agoraMs - ultimo) / 1000.0f;
  ultimo = agoraMs;

  tratarClaude();
  copiarDados();
  tratarBotoes(agoraMs);
  tratarWifi(agoraMs);
  tratarPortal(agoraMs, wifiLigado);
  tratarEventosClaude(agoraMs);
  comportamento(agoraMs);
  animar(dt);
  desenhar(agoraMs);

  long espera = 33 - (long)(millis() - agoraMs);
  if (espera > 0) delay(espera);
}
