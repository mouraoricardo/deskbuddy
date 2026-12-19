#pragma once
// Frases inspiradoras que o DeskBuddy diz ao longo do dia, escolhidas pela hora e pelo dia da semana.
#include <Arduino.h>
#include <time.h>

String fraseInspiradora(const tm &t);
