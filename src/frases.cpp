#include "frases.h"

// Sem acentos: as fontes do ecra so tem ASCII.
// Ate ~40 caracteres cabem em letra grande; ate ~110 em letra pequena (3 linhas).

static const char *MANHA[] = {
    "Bom dia! Hoje e uma pagina em branco.",
    "Comeca pelo mais dificil. O resto parece facil depois.",
    "Um passo de cada vez. Mas da o primeiro!",
    "Cafe na mao, ideias na cabeca. Bora!",
    "Planeia o dia em 3 coisas. So 3.",
    "Pequenos progressos todos os dias fazem coisas grandes.",
    "Acordaste. Ja estas a ganhar ao dia!",
    "Hoje vais aprender algo novo. Eu aposto.",
    "Feito e melhor do que perfeito.",
};

static const char *ALMOCO[] = {
    "Hora de almocar! O cerebro tambem come.",
    "Larga o ecra. Eu fico a guardar tudo.",
    "Uma pausa agora e energia para a tarde.",
    "Come devagar. O codigo nao foge.",
    "Ja viste o ceu hoje? Vai la fora um bocadinho.",
};

static const char *TARDE[] = {
    "Quebra de energia? Levanta-te e estica-te!",
    "Um problema dificil e so um problema por partir.",
    "Bebe agua. Eu sei que te esqueceste.",
    "Estas a fazer melhor do que pensas.",
    "Se estas preso, explica o problema a mim. Eu ouco!",
    "Foco numa coisa. As outras esperam.",
    "Os erros de hoje sao a experiencia de amanha.",
    "Respira fundo. Agora continua.",
    "Devagar se vai ao longe.",
};

static const char *FIM_DE_TARDE[] = {
    "Quase a acabar! Que correu bem hoje?",
    "Escreve o que fica para amanha e desliga a cabeca.",
    "Bom trabalho hoje. A serio.",
    "O dia rendeu! Agora descansa, que mereces.",
    "Amanha ha mais. Hoje ja chega.",
};

static const char *NOITE[] = {
    "As melhores ideias aparecem depois de dormir.",
    "Desliga o ecra e descansa os olhos.",
    "Um bom livro tambem e produtivo.",
    "Amanha e um novo dia. Dorme bem!",
    "Ja e tarde... o mundo espera ate amanha.",
};

static const char *SEGUNDA[] = {
    "Segunda-feira! Semana nova, oportunidades novas.",
    "Segunda: define uma meta para a semana.",
};

static const char *SEXTA[] = {
    "Sexta-feira! Fecha a semana com uma vitoria.",
    "Sexta! O que aprendeste esta semana?",
};

static const char *FIM_DE_SEMANA[] = {
    "Fim de semana! Faz algo so porque gostas.",
    "Hoje o melhor projeto e descansar.",
    "Sai, apanha ar. O computador fica comigo.",
    "Fim de semana tambem e para brincar!",
};

#define N(lista) (int)(sizeof(lista) / sizeof(lista[0]))

static String escolher(const char *const lista[], int n) {
  static String ultima;
  String f;
  for (int i = 0; i < 4; i++) {  // tenta nao repetir a ultima
    f = lista[random(n)];
    if (f != ultima) break;
  }
  ultima = f;
  return f;
}

String fraseInspiradora(const tm &t) {
  int h = t.tm_hour, dia = t.tm_wday;  // 0 domingo
  bool fimDeSemana = dia == 0 || dia == 6;
  if (fimDeSemana && h >= 9 && h < 20 && random(2)) return escolher(FIM_DE_SEMANA, N(FIM_DE_SEMANA));
  if (dia == 1 && h >= 7 && h < 12 && random(3) == 0) return escolher(SEGUNDA, N(SEGUNDA));
  if (dia == 5 && h >= 14 && h < 20 && random(3) == 0) return escolher(SEXTA, N(SEXTA));
  if (h >= 6 && h < 12) return escolher(MANHA, N(MANHA));
  if (h >= 12 && h < 14) return escolher(ALMOCO, N(ALMOCO));
  if (h >= 14 && h < 18) return escolher(TARDE, N(TARDE));
  if (h >= 18 && h < 21) return escolher(FIM_DE_TARDE, N(FIM_DE_TARDE));
  return escolher(NOITE, N(NOITE));
}
