# DeskBuddy

Companheiro de secretaria para a LilyGO T-Display-S3 (ESP32-S3, ecra 170x320).

Liga-se ao WiFi, acerta a hora por NTP e vai fazendo coisas sozinho: pisca os olhos, olha a volta,
muda de humor, dorme a noite e mostra paginas:
relogio, tempo (Open-Meteo), fase da lua, acoes (Yahoo Finance), GitHub e Claude.
Ao longo do dia diz frases inspiradoras em baloes, de acordo com a hora e o dia da semana
(`src/frases.cpp`). Tem quatro caras: classica, robo, gato e fantasma.

Tambem fala por Bluetooth com a app Claude desktop, com o protocolo do
[claude-desktop-buddy](https://github.com/anthropics/claude-desktop-buddy/blob/main/REFERENCE.md):
acorda quando o Claude trabalha e deixa aprovar ou negar pedidos de autorizacao com os botoes.

## Botoes

- Baixo (BOOT): proxima pagina. Num pedido do Claude: NAO.
- Cima: festas. Num pedido do Claude: SIM.
- Cima durante 1,5 s: muda de cara (classica, robo, gato, fantasma). A escolha fica guardada.
- Os dois durante 3 s: abre a configuracao do WiFi (outro toque fecha-a).

## Configurar

- WiFi pelo telemovel: se o DeskBuddy nao conseguir ligar em 30 s (ou 3 min depois de perder a rede),
  mostra um QR code. Le-o com a camara do telemovel para entrar na rede `DeskBuddy-XXXX`; a pagina de
  configuracao abre sozinha (ou abre `192.168.4.1`). Escolhe a rede, escreve a palavra-passe e carrega em
  Guardar: fica na flash e a placa reinicia. Para abrir a configuracao a qualquer altura, carrega nos
  dois botoes durante 3 segundos. Suporta WPA2-Enterprise (utilizador e palavra-passe, PEAP).
- WiFi no codigo (opcional): `src/secrets.h` (ver `src/secrets.example.h`). So e usado enquanto nao
  houver uma rede guardada pela pagina; "Esquecer rede guardada" volta a ele.
- Local do tempo, fuso, noite, brilho, acoes, utilizador do GitHub e Bluetooth: `src/config.h`.

## Ligar a app Claude

1. Na app Claude: Help > Troubleshooting > Enable Developer Mode.
2. Developer > Open Hardware Buddy... > Connect, e escolhe "Claude DeskBuddy XXXX".
3. Escreve no PC o codigo de 6 digitos que aparece no ecra.

Se o Windows nao conseguir emparelhar, poe `CLAUDE_SEGURO 0` em `src/config.h`.

## Compilar e carregar

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -t upload --upload-port COM5
```

Ver o que a placa escreve:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" device monitor -p COM5
```
