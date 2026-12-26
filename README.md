# T-Dongle S3 | Servidor de arquivos portátil

Servidor de arquivos local para o LILYGO T-Dongle S3 (ESP32-S3), com cartão microSD, acesso pelo navegador e tela integrada de 160 × 80 pixels.

## Funcionalidades

- Rede Wi-Fi própria (Access Point), dispensando internet e servidor externo.
- Upload de múltiplos arquivos, listagem, download e exclusão pelo navegador.
- Tela de estado com capacidade total e espaço livre do cartão.
- Modo de descanso visual: dois cliques rápidos no botão BOOT alternam entre o painel e dois cachorros de pixel art brincando com uma bola. Mais dois cliques retornam ao painel.
- Animação em memória sem suspender o servidor HTTP; atualização dos indicadores a cada cinco segundos no painel.

## Prévia no navegador

Abra `simulador.html` diretamente no navegador. Clique duas vezes no botão virtual BOOT para alternar os modos. O simulador apresenta valores fictícios e não é um emulador completo do ESP32 nem acessa o microSD.


### Painel do servidor

![Prévia do painel de informações](docs/simulador-painel.png)

### Descanso visual

![Prévia do modo de descanso com dois cachorros](docs/simulador-descanso.png)

## Arquitetura

```text
Celular / computador
       | Wi-Fi local / HTTP
ESP32-S3 (Access Point + AsyncWebServer)
       |-- SD_MMC: leitura e gravação no microSD
       |-- SPI: tela ST7735 (160 x 80)
       |-- GPIO 0: detecção de dois cliques
```

O botão utiliza debounce de 30 ms e uma janela de 450 ms para reconhecer dois cliques. A animação é atualizada a cada 90 ms, sem bloquear o laço com a duração completa da reprodução. A tela usa um buffer RGB565 de aproximadamente 25,6 kB. O servidor continua disponível durante a animação.

| Componente | GPIO |
|---|---|
| Tela CS / DC / RST | 4 / 2 / 1 |
| Backlight / MOSI / SCLK | 38 / 3 / 5 |
| SD CLK / CMD / D0 | 12 / 16 / 14 |
| Botão BOOT | 0 |

## Organização

- `servidor_dois_cachorros/`: sketch Arduino.
- `simulador.html`: prévia interativa sem dependências nem conexão externa.
- `docs/`: capturas reais do simulador com dados demonstrativos.

## Hardware e dependências

- LILYGO T-Dongle S3, ESP32-S3, tela ST7735 de 160 × 80, cartão microSD.
- Arduino IDE com pacote ESP32 (testado com 3.3.12).
- Adafruit GFX Library, Adafruit ST7735 and ST7789 Library, ESPAsyncWebServer e AsyncTCP.

Configuração utilizada na compilação: ESP32S3 Dev Module, flash 16 MB, partição app3M_fat9M_16MB, USB CDC On Boot habilitado, USB-Serial/JTAG, PSRAM desabilitada.

## Executar

1. Abra `servidor_dois_cachorros/servidor_dois_cachorros.ino` no Arduino IDE.
2. Ajuste o nome da rede e a senha nas constantes `ssid` e `password`. O exemplo usa **ESP32-Demo** / **12345678** somente para demonstração; escolha uma senha forte antes de usar dados reais.
3. Compile e grave na placa selecionada. Não formate o cartão para instalar o sketch.
4. Conecte-se à rede criada e abra `http://192.168.4.1` (ou o endereço mostrado na tela).
5. Use dois cliques rápidos no BOOT após a inicialização para alternar o descanso visual.

## Limites de segurança

O modo descanso oculta os dados da tela, mas não bloqueia o servidor. O projeto é destinado a uma rede local de confiança: quem conecta à rede pode acessar e apagar arquivos. O HTTP não possui criptografia nem autenticação individual. Não exponha o servidor à internet, não utilize a senha de exemplo com arquivos privados e mantenha cópias de segurança.

Nenhum arquivo pessoal, credencial real ou imagem de firmware do dispositivo acompanha este repositório.

Referência de hardware: [documentação LILYGO T-Dongle S3](https://github.com/Xinyuan-LilyGO/documentation/blob/master/en/products/t-dongle-series/t-dongle-s3/index.md).