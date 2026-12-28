// TID Corsa - computador de bordo com ESP32-S3 e display 20x4
// Placa: "ESP32S3 Dev Module". Bibliotecas: hd44780, OneWire, DallasTemperature.
// Pinos e opcoes: config.h     Telas e regras: nucleo.cpp
#include <Preferences.h>
#include <Wire.h>
#include <hd44780.h>
#include "config.h"
#include "nucleo.h"
#include "rede.h"
#include "relogio.h"

#if LCD_I2C
#include <hd44780ioClass/hd44780_I2Cexp.h>
hd44780_I2Cexp lcd;                         // acha sozinho o endereco e a ligacao do modulo
#else
#include <hd44780ioClass/hd44780_pinIO.h>
hd44780_pinIO lcd(PINO_LCD_RS, PINO_LCD_E, PINO_LCD_D4, PINO_LCD_D5, PINO_LCD_D6, PINO_LCD_D7);
#endif

Nucleo tid;
Preferences flash;
char senhaWifi[12];
Entradas ent;

// ---------------------------------------------------------------- velocidade
volatile uint32_t pulsos = 0;
void IRAM_ATTR aoPulso() {
  static uint32_t ultimo = 0;
  uint32_t t = micros();
  if (t - ultimo > 300) { pulsos = pulsos + 1; ultimo = t; }   // ignora ruido muito rapido
}

// ---------------------------------------------------------------- temperatura
float tempA = NAN, tempB = NAN;
#if SENSOR_TIPO == 1
#include <DallasTemperature.h>
#include <OneWire.h>
OneWire fio(PINO_TEMP1);
DallasTemperature ds(&fio);
uint8_t endereco[2][8];                     // qual sensor e qual, para nao trocarem de lugar

void iniciaTemp() {
  ds.begin();
  ds.setWaitForConversion(false);
  uint8_t achados[2][8];
  uint8_t n = 0;
  for (uint8_t i = 0; i < ds.getDeviceCount() && n < 2; i++)
    if (ds.getAddress(achados[n], i)) n++;
  bool temSalvo = flash.getBytes("sensores", endereco, sizeof endereco) == sizeof endereco;
  auto conhecido = [&](uint8_t *a) { return !memcmp(a, endereco[0], 8) || !memcmp(a, endereco[1], 8); };
  if (n == 2 && !(temSalvo && conhecido(achados[0]) && conhecido(achados[1]))) {
    memcpy(endereco, achados, sizeof endereco);
    flash.putBytes("sensores", endereco, sizeof endereco);
  } else if (!temSalvo) {
    memset(endereco, 0, sizeof endereco);
    if (n == 1) memcpy(endereco[0], achados[0], 8);
  }
  ds.requestTemperatures();
}
float leDs(uint8_t i, float antes) {
  static uint8_t erros[2];
  float t = endereco[i][0] ? ds.getTempC(endereco[i]) : DEVICE_DISCONNECTED_C;
  // 85,0 exato e o valor de quem acabou de ligar e ainda nao mediu
  if (t > -55 && t < 125 && t != 85.0f) { erros[i] = 0; return t; }
  return ++erros[i] >= 3 ? (erros[i] = 3, NAN) : antes;
}
void leTemp() {                              // a cada 2 s; a conversao leva 0,75 s
  tempA = leDs(0, tempA);
  tempB = leDs(1, tempB);
  ds.requestTemperatures();
}
#else
float leNtc(uint8_t pino, float antes) {
  float mv = 0;
  for (uint8_t i = 0; i < 16; i++) mv += analogReadMilliVolts(pino);
  mv /= 16;
  if (mv < 100 || mv > 3050) return NAN;     // em curto ou desligado
  float r = NTC_R_SERIE * mv / (3300.0f - mv);
  float t = 1.0f / (1.0f / 298.15f + logf(r / NTC_R25) / NTC_BETA) - 273.15f;
  return isnan(antes) ? t : antes + (t - antes) * 0.3f;
}
void iniciaTemp() {}
void leTemp() { tempA = leNtc(PINO_TEMP1, tempA); tempB = leNtc(PINO_TEMP2, tempB); }
#endif

// ---------------------------------------------------------------- 12 V
float leVolts(uint8_t pino) {
  uint32_t mv = 0;
  for (uint8_t i = 0; i < 8; i++) mv += analogReadMilliVolts(pino);
  return mv / 8 / 1000.0f * (DIV_R_CIMA + DIV_R_BAIXO) / DIV_R_BAIXO;
}

// ---------------------------------------------------------------- display
char noDisplay[4][20];
bool lcdOk = false;
void iniciaLcd() {
  lcdOk = lcd.begin(20, 4) == 0;
  for (uint8_t i = 0; i < 8; i++) lcd.createChar(i, (uint8_t *)GLIFOS[i]);
  memset(noDisplay, 0, sizeof noDisplay);    // forca escrever tudo
}
void atualizaLcd() {                         // manda so o que mudou
  for (uint8_t l = 0; l < 4; l++) {
    int8_t cursor = -1;
    for (uint8_t c = 0; c < 20; c++) {
      if (tid.tela[l][c] == noDisplay[l][c]) continue;
      if (cursor != c) lcd.setCursor(c, l);
      lcd.write((uint8_t)tid.tela[l][c]);
      noDisplay[l][c] = tid.tela[l][c];
      cursor = c + 1;
    }
  }
}
void aplicaBrilho(uint8_t pct) {
  static int16_t atual = -1;
  if (pct == atual) return;
  atual = pct;
  analogWrite(PINO_BRILHO, pct * 255 / 100);
#if LCD_I2C
  if (pct) lcd.backlight(); else lcd.noBacklight();
#endif
}

// ---------------------------------------------------------------- buzzer
void tocaBipes() {
  static uint8_t faltam = 0;
  static uint32_t t = 0;
  static bool som = false;
  if (tid.bipes) { if (tid.cfg.bip) faltam = tid.bipes; tid.bipes = 0; }
  if (som && millis() - t > 80) { digitalWrite(PINO_BUZZER, LOW); som = false; t = millis(); }
  else if (!som && faltam && millis() - t > 120) { digitalWrite(PINO_BUZZER, HIGH); som = true; t = millis(); faltam--; }
}

// ---------------------------------------------------------------- memoria
void salvaDados() {
  static Dados ultimo;
  if (!memcmp(&ultimo, &tid.dados, sizeof ultimo)) return;
  flash.putBytes("dados", &tid.dados, sizeof(Dados));
  ultimo = tid.dados;
}

void setup() {
  Serial.begin(115200);
  pinMode(PINO_BUZZER, OUTPUT);
  digitalWrite(PINO_BUZZER, LOW);
  pinMode(PINO_BT_ESQ, INPUT_PULLUP);
  pinMode(PINO_BT_DIR, INPUT_PULLUP);
  pinMode(PINO_BT_OK, INPUT_PULLUP);
  pinMode(PINO_VELOCIDADE, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PINO_VELOCIDADE), aoPulso, FALLING);

  flash.begin("tid", false);
  Config c;
  if (flash.getBytes("config", &c, sizeof c) != sizeof c || c.versao != CONFIG_VERSAO) c = configPadrao();
  Dados d;
  if (flash.getBytes("dados", &d, sizeof d) != sizeof d) memset(&d, 0, sizeof d);
  uint32_t s = flash.getUInt("senha", 0);
  if (!s) { s = 10000000 + esp_random() % 90000000; flash.putUInt("senha", s); }
  snprintf(senhaWifi, sizeof senhaWifi, "%lu", (unsigned long)s);

  Wire.begin(PINO_SDA, PINO_SCL);
  Wire.setTimeOut(50);
  iniciaLcd();
  Serial.printf("TID v" TID_VERSAO "  display:%s  relogio:%s\n", lcdOk ? "ok" : "NAO ACHADO",
                Relogio::le().valida ? "ok" : "sem hora ou ausente");
  iniciaTemp();
  tid.inicia(c, d);
  enableLoopWDT();                           // reinicia se o programa travar
}

void loop() {
  static uint32_t tRelogio = 0, tTemp = 0, tVolts = 0, tLcd = 0, tSalva = 0, tLcdBusca = 0;
  static bool caiu = true;                   // true ate aparecerem os 12 V
  static float volts = 0;
  uint32_t ms = millis();

  ent.ms = ms;
  ent.btEsq = !digitalRead(PINO_BT_ESQ);
  ent.btDir = !digitalRead(PINO_BT_DIR);
  ent.btOk = !digitalRead(PINO_BT_OK);
  ent.pulsos = pulsos;
  if (ms - tVolts >= 10) {
    tVolts = ms;
    volts = leVolts(PINO_BATERIA);
    ent.volts = volts < 3 ? NAN : volts;     // so USB, na bancada: sem leitura e sem alarme
  }
  static FiltroLanterna lanterna;            // le a cada volta, para nao perder os pulsos do dimmer
  ent.lanterna = lanterna.passo(leVolts(PINO_LANTERNA) > LANTERNA_VOLTS, ms);
  if (ms - tRelogio >= 200 || !tRelogio) {
    static uint8_t falhas = 0;
    tRelogio = ms;
    DataHora d = Relogio::le();
    if (d.valida) { ent.agora = d; falhas = 0; }
    else if (++falhas >= 10) { ent.agora = d; falhas = 10; }   // tolera 2 s de falha
  }
  if (ms - tTemp >= 2000) { tTemp = ms; leTemp(); }
  ent.tInt = tempA;
  ent.tExt = tempB;

  // Chave desligada: a tensao some antes de o capacitor esvaziar. Salva na hora.
  if (!caiu && volts < 7) {
    caiu = true;
    analogWrite(PINO_BRILHO, 0);
    salvaDados();
  } else if (caiu && volts > 9) {            // ligou agora, ou era so a partida do motor
    caiu = false;
    iniciaLcd();                             // o display pode ter se perdido na queda
    analogWrite(PINO_BRILHO, tid.brilho() * 255 / 100);
  }

  tid.passo(ent);
  Rede::passo(tid, senhaWifi);

  if (tid.acertarRelogio) { tid.acertarRelogio = false; Relogio::acerta(tid.novaHora); ent.agora = Relogio::le(); }
  if (tid.salvarConfig) { tid.salvarConfig = false; flash.putBytes("config", &tid.cfg, sizeof(Config)); salvaDados(); }
  if (ms - tSalva >= 60000) { tSalva = ms; salvaDados(); }

  aplicaBrilho(tid.brilho());
  tocaBipes();
  if (ms - tLcd >= 100) {
    tLcd = ms;
    if (lcdOk) atualizaLcd();
    else if (ms - tLcdBusca >= 3000) { tLcdBusca = ms; iniciaLcd(); }
  }
  delay(2);
}
