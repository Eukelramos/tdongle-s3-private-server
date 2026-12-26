/*
  ============================================================
  T-Dongle-S3 - Servidor de Arquivos via WiFi (VERSAO ROBUSTA)
  ============================================================
  - Ao receber energia por USB, inicia automaticamente (sem precisar do PC)
  - Cria uma rede Wi-Fi local de exemplo (altere as credenciais antes de usar)
  - Conecte o telemovel ou computador a essa rede; nao precisa de internet
  - Permite enviar, listar, baixar e apagar ficheiros no cartao SD
  - Acesse via navegador em http://192.168.4.1
  - Cada etapa (tela, SD, WiFi) e isolada: falha em uma nao trava as outras
  - Imprime o motivo do ultimo reset no Serial Monitor (essencial para
    diagnosticar loops de reinicio)
  ============================================================
  Bibliotecas necessarias:
    - Adafruit GFX Library
    - Adafruit ST7735 and ST7789 Library
    - ESPAsyncWebServer (mathieucarbou)
    - AsyncTCP (mathieucarbou)
  ============================================================
*/

#include <WiFi.h>
#include <SD_MMC.h>
#include <ESPAsyncWebServer.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include "esp_system.h"

// ===== CONFIGURACOES DA REDE WiFi (ACCESS POINT) =====
const char* ssid = "ESP32-Demo";
const char* password = "12345678"; // Apenas teste: troque antes de usar.

// ===== PINOS DA TELA =====
#define TFT_CS   4
#define TFT_DC   2
#define TFT_RST  1
#define TFT_BL   38
#define TFT_MOSI 3
#define TFT_SCLK 5

// ===== PINOS DO CARTAO SD =====
#define SD_MMC_CLK  12
#define SD_MMC_CMD  16
#define SD_MMC_D0   14

// ===== OBJETOS GLOBAIS =====
SPIClass tftSPI = SPIClass(FSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(&tftSPI, TFT_CS, TFT_DC, TFT_RST);
AsyncWebServer server(80);

bool sdOK = false;
bool telaOK = false;
bool wifiOK = false;

// ===== DIAGNOSTICO: MOTIVO DO ULTIMO RESET =====
void imprimirMotivoReset() {
  esp_reset_reason_t motivo = esp_reset_reason();
  Serial.print("Motivo do ultimo reset: ");
  switch (motivo) {
    case ESP_RST_POWERON:   Serial.println("Ligou na tomada (power-on normal)"); break;
    case ESP_RST_EXT:       Serial.println("Reset externo/botao"); break;
    case ESP_RST_SW:        Serial.println("Reset por software"); break;
    case ESP_RST_PANIC:     Serial.println("*** CRASH / PANIC NO CODIGO ***"); break;
    case ESP_RST_INT_WDT:   Serial.println("*** WATCHDOG INTERNO (travou) ***"); break;
    case ESP_RST_TASK_WDT:  Serial.println("*** WATCHDOG DE TAREFA (travou) ***"); break;
    case ESP_RST_WDT:       Serial.println("*** OUTRO WATCHDOG ***"); break;
    case ESP_RST_BROWNOUT:  Serial.println("*** QUEDA DE ENERGIA (BROWNOUT) ***"); break;
    default:
      Serial.print("Outro motivo (codigo ");
      Serial.print((int)motivo);
      Serial.println(")");
      break;
  }
}

// ===== TELA =====
void atualizarTela(String linha1, String linha2, String linha3 = "") {
  if (!telaOK) return;
  tft.fillScreen(ST77XX_BLACK);
  tft.setCursor(0, 0);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  tft.println(linha1);
  tft.println(linha2);
  if (linha3.length() > 0) {
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_GREEN);
    tft.println(linha3);
  }
}

// Unidades decimais: 1 GB = 1 000 000 000 bytes.
String formatarEspaco(uint64_t bytes) {
  if (bytes >= 1000000000000ULL) return String((double)bytes / 1000000000000.0, 1) + " TB";
  if (bytes >= 1000000000ULL) return String((double)bytes / 1000000000.0, 1) + " GB";
  if (bytes >= 1000000ULL) return String((double)bytes / 1000000.0, 1) + " MB";
  if (bytes >= 1000ULL) return String((double)bytes / 1000.0, 1) + " kB";
  return String((unsigned long)bytes) + " B";
}

// Atualiza apenas a area de armazenamento, evitando piscar a tela inteira.
// totalBytes informa a capacidade utilizavel do sistema de ficheiros.
void atualizarArmazenamentoTela(bool forcar) {
  if (!telaOK || !wifiOK) return;
  static String ultimaLinhaTotal;
  static String ultimaLinhaLivre;
  String linhaTotal = "Cartao SD indisponivel";
  String linhaLivre = "";
  bool leituraOK = false;
  if (sdOK) {
    uint64_t total = SD_MMC.totalBytes();
    uint64_t usado = SD_MMC.usedBytes();
    leituraOK = total > 0 && usado <= total;
    if (leituraOK) {
      linhaTotal = "Total: " + formatarEspaco(total);
      linhaLivre = "Livre: " + formatarEspaco(total - usado);
    } else {
      linhaTotal = "Falha ao consultar SD";
    }
  }
  if (!forcar && linhaTotal == ultimaLinhaTotal && linhaLivre == ultimaLinhaLivre) return;
  ultimaLinhaTotal = linhaTotal;
  ultimaLinhaLivre = linhaLivre;
  const uint16_t fundo = 0x0841;
  const int largura = tft.width();
  tft.fillRect(2, 48, largura - 4, 20, fundo);
  tft.setTextSize(1);
  tft.setTextColor(leituraOK ? ST77XX_WHITE : ST77XX_YELLOW, fundo);
  tft.setCursor((largura - (int)linhaTotal.length() * 6) / 2, 49);
  tft.print(linhaTotal);
  tft.setTextColor(ST77XX_GREEN, fundo);
  tft.setCursor((largura - (int)linhaLivre.length() * 6) / 2, 59);
  tft.print(linhaLivre);
}

// ===== TELA PRINCIPAL: 160 x 80 PIXEIS =====
void mostrarServidorPrivado(const String &endereco) {
  if (!telaOK) return;

  const uint16_t fundo = 0x0841;    // quase preto
  const uint16_t borda = 0x21A8;    // azul discreto
  const uint16_t destaque = 0x07FF; // ciano
  const int largura = tft.width();
  const int altura = tft.height();

  tft.fillScreen(fundo);
  tft.setTextWrap(false);
  tft.drawRoundRect(0, 0, largura, altura, 6, borda);
  tft.setTextSize(1);
  tft.fillCircle(8, 7, 2, ST77XX_GREEN);
  tft.setTextColor(ST77XX_GREEN, fundo);
  tft.setCursor(14, 4);
  tft.print("Wi-Fi ON");
  tft.setTextColor(sdOK ? ST77XX_GREEN : ST77XX_YELLOW, fundo);
  tft.setCursor(largura - 38, 4);
  tft.print(sdOK ? "SD OK" : "SD --");

  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE, fundo);
  tft.setCursor((largura - 8 * 12) / 2, 14);
  tft.print("SERVIDOR");
  tft.setTextColor(destaque, fundo);
  tft.setCursor((largura - 7 * 12) / 2, 31);
  tft.print("PRIVADO");

  atualizarArmazenamentoTela(true);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE, fundo);
  tft.setCursor((largura - (int)endereco.length() * 6) / 2, 70);
  tft.print(endereco);
}

// ===== PAGINA HTML: LISTAGEM E TRANSFERENCIA DE FICHEIROS =====
void listFilesChunked(AsyncResponseStream *response) {
  response->print("<html><head><meta charset='utf-8'><title>Servidor Privado</title>");
  response->print("<style>body{font-family:sans-serif;margin:20px;background:#f5f5f5;}");
  response->print("li{margin:8px 0;background:#fff;padding:8px;border-radius:6px;list-style:none;}");
  response->print("a{text-decoration:none;color:#0645AD;margin-left:10px;}</style></head><body>");
  response->print("<h2>Servidor Privado</h2>");
  response->print("<form method='POST' action='/upload' enctype='multipart/form-data'>");
  // O navegador envia cada arquivo como uma parte do mesmo formulario.
  // handleUpload recebe index == 0 e final separadamente para cada arquivo.
  response->print("<input type='file' name='data' multiple required> <input type='submit' value='Enviar arquivos'>");
  response->print("<p>Selecione um ou varios arquivos e toque em Enviar arquivos. Aguarde o retorno a esta pagina.</p></form><hr><ul>");

  if (sdOK) {
    File root = SD_MMC.open("/");
    File file = root.openNextFile();
    while (file) {
      if (!file.isDirectory()) {
        String name = String(file.name());
        response->print("<li><b>" + name + "</b> (" + String(file.size() / 1024) + " KB)");
        response->print("<a href='/download?file=" + name + "'>baixar</a>");
        response->print("<a href='/delete?file=" + name + "' onclick=\"return confirm('Apagar " + name + "?')\">apagar</a></li>");
      }
      file = root.openNextFile();
    }
    root.close();
  } else {
    response->print("<li>Cartao SD indisponivel no momento.</li>");
  }
  response->print("</ul></body></html>");
}

// ===== UPLOAD =====
void handleUpload(AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final) {
  static File uploadFile;
  if (!sdOK) return;
  if (!index) {
    if (!filename.startsWith("/")) filename = "/" + filename;
    Serial.printf("Recebendo upload: %s\n", filename.c_str());
    uploadFile = SD_MMC.open(filename, FILE_WRITE);
  }
  if (uploadFile) uploadFile.write(data, len);
  if (final && uploadFile) {
    uploadFile.close();
    Serial.println("Upload concluido.");
  }
}

// ===== DESCANSO VISUAL: dois cliques no botao BOOT, depois de ligado =====
#define BOTAO_DESCANSO 0
bool descansoVisual = false;
static GFXcanvas16 quadroDescanso(160, 80);
static uint32_t inicioDescanso = 0;
static uint32_t ultimoQuadro = 0;
static const char* const cachorro[] = {
  "               OOO     ",
  "              OEEEO    ",
  "             OECCEEO   ",
  "             OCCCCCO   ",
  "             OCCXCCOO  ",
  "             OCCCCCCCO ",
  "   OO       OCCCCCCXCO ",
  "  OEOOOOOOOOCCCCCCCCOO ",
  " OEOOCCCCCCCCCOOOOOO   ",
  " OOOCCCCCCCCCCCO       ",
  "    OCCLCCCCCCCO       ",
  "    OCLLLCCCCCCO       ",
  "    OLLLLCCCCCCO       ",
  "     OOOOOOOOCO        ",
  "      OCO  OCO         ",
  "      OCO  OCO         ",
  "      OOO  OOO         "
};
static void desenharCachorro(int x, int y, bool espelho, bool claro, int fase) {
  const int w=23,h=17,s=2;
  const uint16_t contorno=0x2184,corpo=claro?0xF5A0:0xA3A6;
  const uint16_t orelha=claro?0xB383:0x6324,barriga=claro?0xFF39:0xD5F1;
  for(int j=0;j<h;++j) for(int i=0;i<w;++i) {
    char c=cachorro[j][i]; if(c==' ') continue;
    uint16_t cor=contorno;
    if(c=='C')cor=corpo; else if(c=='E')cor=orelha;
    else if(c=='L')cor=barriga; else if(c=='X')cor=0x0000;
    int px=espelho?(w-1-i):i;
    if(j>=14 && (fase&1)) px+=(i<10?1:-1);
    quadroDescanso.fillRect(x+px*s,y+j*s,s,s,cor);
  }
}
static void desenharDescanso(uint32_t agora) {
  if(!telaOK || !quadroDescanso.getBuffer()) return;
  const int fase=((agora-inicioDescanso)/130)%24;
  const int p=fase<12?fase:23-fase;
  const int salto[8]={0,2,5,8,7,5,2,0};
  quadroDescanso.fillScreen(0x10A3);
  quadroDescanso.fillCircle(132,12,8,0xF6DB);
  quadroDescanso.fillCircle(136,9,7,0x10A3);
  quadroDescanso.drawPixel(15,9,0xD6DB);
  quadroDescanso.drawPixel(46,15,0xD6DB);
  quadroDescanso.drawPixel(82,8,0xD6DB);
  quadroDescanso.fillRect(0,59,160,21,0x22C8);
  quadroDescanso.drawFastHLine(0,59,160,0x3B4B);
  for(int x=5;x<160;x+=13) {
    quadroDescanso.drawPixel(x,67+(x%7),0x6C4D);
    quadroDescanso.drawPixel(x+2,65+(x%7),0x6C4D);
  }
  desenharCachorro(8+p*2,26-salto[fase%8],false,true,fase);
  desenharCachorro(106-p*2,26-salto[(fase+4)%8],true,false,fase+1);
  int bx=55+(fase<12?fase:23-fase)*4;
  int arco=12-abs(6-(fase%12))*2;
  int by=53-arco;
  quadroDescanso.fillCircle(bx,by,4,0xF986);
  quadroDescanso.drawPixel(bx-1,by-1,0xFFFF);
  tft.drawRGBBitmap(0,0,quadroDescanso.getBuffer(),160,80);
}
static void alternarDescanso(uint32_t agora) {
  if(!telaOK || !wifiOK || !quadroDescanso.getBuffer()) return;
  descansoVisual=!descansoVisual;
  if(descansoVisual) {
    inicioDescanso=agora; ultimoQuadro=agora; desenharDescanso(agora);
  } else mostrarServidorPrivado(WiFi.softAPIP().toString());
}
static void verificarBotaoDescanso(uint32_t agora) {
  static bool brutoAnterior=HIGH, estavel=HIGH;
  static uint32_t mudouEm=0, pressionadoEm=0, primeiroClique=0;
  static bool esperando=false;
  bool bruto=digitalRead(BOTAO_DESCANSO);
  if(bruto!=brutoAnterior){brutoAnterior=bruto; mudouEm=agora;}
  if(esperando && (uint32_t)(agora-primeiroClique)>450) esperando=false;
  if(bruto!=estavel && (uint32_t)(agora-mudouEm)>=30) {
    estavel=bruto;
    if(estavel==LOW) pressionadoEm=agora;
    else if((uint32_t)(agora-pressionadoEm)<=550) {
      if(esperando && (uint32_t)(agora-primeiroClique)<=450) {
        esperando=false; alternarDescanso(agora);
      } else {
        esperando=true; primeiroClique=agora;
      }
    } else esperando=false;
  }
}
void setup() {
  pinMode(BOTAO_DESCANSO, INPUT_PULLUP);
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.println("========================================");
  Serial.println("=== SERVIDOR DEFINITIVO - INICIANDO  ===");
  Serial.println("========================================");
  imprimirMotivoReset();

  setCpuFrequencyMhz(160); // reduz consumo de energia

  // ---------- 1. TELA ----------
  Serial.println("[1/3] Inicializando tela...");
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, LOW); // LOW liga o backlight nesta placa (confirmado)
  delay(50);
  tftSPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  delay(50);
  tft.initR(INITR_MINI160x80);
  tft.setRotation(3);
  tft.invertDisplay(true);
  tft.setTextWrap(false);
  telaOK = true;
  atualizarTela("Iniciando", "...");
  Serial.println("[1/3] Tela OK.");

  // ---------- 2. CARTAO SD (ate 3 tentativas) ----------
  Serial.println("[2/3] Montando cartao SD...");
  SD_MMC.setPins(SD_MMC_CLK, SD_MMC_CMD, SD_MMC_D0);
  for (int tentativa = 1; tentativa <= 3 && !sdOK; tentativa++) {
    Serial.printf("  Tentativa %d de montar o SD...\n", tentativa);
    sdOK = SD_MMC.begin("/sdcard", true);
    if (!sdOK) delay(500);
  }
  if (!sdOK) {
    Serial.println("[2/3] FALHA: cartao SD nao encontrado apos 3 tentativas.");
    atualizarTela("Erro SD", "Cartao nao", "encontrado");
  } else {
    Serial.println("[2/3] SD OK.");
  }

  // ---------- 3. WIFI (Access Point) ----------
  Serial.println("[3/3] Criando rede WiFi...");
  WiFi.mode(WIFI_AP);
  wifiOK = WiFi.softAP(ssid, password);
  delay(500);

  if (!wifiOK) {
    Serial.println("[3/3] FALHA ao criar rede WiFi.");
    atualizarTela("Erro WiFi", "Falha ao", "criar rede");
  } else {
    IPAddress IP = WiFi.softAPIP();
    Serial.print("[3/3] Rede '");
    Serial.print(ssid);
    Serial.print("' criada. Senha: ");
    Serial.println(password);
    Serial.print("Acesse em: http://");
    Serial.println(IP);

    // ---------- ROTAS DO SERVIDOR (so registradas se o WiFi subiu) ----------
    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
      AsyncResponseStream *response = request->beginResponseStream("text/html");
      listFilesChunked(response);
      request->send(response);
    });

    server.on("/download", HTTP_GET, [](AsyncWebServerRequest *request) {
      if (!sdOK) { request->send(503, "text/plain", "SD indisponivel"); return; }
      if (request->hasParam("file")) {
        String filename = request->getParam("file")->value();
        if (!filename.startsWith("/")) filename = "/" + filename;
        request->send(SD_MMC, filename, "application/octet-stream", true);
      } else {
        request->send(400, "text/plain", "Arquivo nao especificado");
      }
    });

    server.on("/delete", HTTP_GET, [](AsyncWebServerRequest *request) {
      if (sdOK && request->hasParam("file")) {
        String filename = request->getParam("file")->value();
        if (!filename.startsWith("/")) filename = "/" + filename;
        SD_MMC.remove(filename);
      }
      request->redirect("/");
    });

    server.on("/upload", HTTP_POST,
      [](AsyncWebServerRequest *request) { request->redirect("/"); },
      handleUpload
    );

    server.begin();
    mostrarServidorPrivado(IP.toString());
    Serial.println("Servidor HTTP pronto!");
  }

  Serial.println("=== SETUP CONCLUIDO ===");
}

void loop() {
  static uint32_t ultimaConsultaSD = 0;
  const uint32_t agora = millis();
  verificarBotaoDescanso(agora);
  if (descansoVisual && (uint32_t)(agora - ultimoQuadro) >= 90UL) {
    ultimoQuadro = agora;
    desenharDescanso(agora);
  }
  if (!descansoVisual && wifiOK && telaOK && (uint32_t)(agora - ultimaConsultaSD) >= 5000UL) {
    ultimaConsultaSD = agora;
    atualizarArmazenamentoTela(false);
  }
  delay(20);
}
