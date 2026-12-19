# DeskBuddy

Companheiro de secretaria para a LilyGO T-Display-S3 (ESP32-S3, ecra 170x320).

Liga-se ao WiFi, acerta a hora por NTP e vai fazendo coisas sozinho: pisca os olhos, olha a volta,
muda de humor, diz frases, dorme a noite e mostra paginas:
relogio, tempo (Open-Meteo), fase da lua, acoes (Yahoo Finance), GitHub e Claude.

Tambem fala por Bluetooth com a app Claude desktop, com o protocolo do
[claude-desktop-buddy](https://github.com/anthropics/claude-desktop-buddy/blob/main/REFERENCE.md):
acorda quando o Claude trabalha e deixa aprovar ou negar pedidos de autorizacao com os botoes.

## Botoes

- Baixo (BOOT): proxima pagina. Num pedido do Claude: NAO.
- Cima: festas. Num pedido do Claude: SIM.

## Configurar

- WiFi: `src/secrets.h` (ver `src/secrets.example.h`). Suporta WPA2-Enterprise.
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
