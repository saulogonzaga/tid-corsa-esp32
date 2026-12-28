// ============================================================
//  TID Corsa - configuracao do hardware
//  Mude aqui se suas pecas ou sua ligacao forem diferentes.
// ============================================================
#pragma once

// ---- Conector original do TID (Corsa C, 12 vias) ----
// Confirme cada fio com o multimetro antes de ligar: as cores podem variar.
//  1  preto           12 V pos-chave      -> fusivel de 1 A e regulador; divisor do PINO_BATERIA
//  4  cinza/preto     iluminacao (dimmer) -> divisor do PINO_LANTERNA (ou cinza/amarelo)
//  6  marrom          massa               -> GND comum
//  9  azul/branco     sinal de distancia  -> opcional: transistor do PINO_VELOCIDADE
//  3  vermelho        12 V permanente     -> NAO usar: gastaria a bateria com o carro parado
//  5 e 7              sensor externo original (2 fios) -> isolar; nao serve para o DS18B20
//  2, 8, 10, 11, 12   radio, diagnostico e dados       -> isolar
// Os pinos 5 e 9 podem ter a mesma cor (azul/branco): guie-se pela posicao.

// ---- Display 20x4 ----
// 1 = display com modulo I2C soldado atras (4 fios: GND VCC SDA SCL)
// 0 = display sem modulo (16 pinos), ligado em modo 4 bits
#define LCD_I2C 1

// ---- Sensores de temperatura ----
// 1 = DS18B20 (digital, 3 fios; os dois no mesmo pino)
// 2 = NTC 10k (2 fios; um pino para cada sensor)
#define SENSOR_TIPO 1

// ---- Pinos do ESP32-S3 ----
#define PINO_SDA        8    // I2C: DS3231 direto, em 3,3 V; display e DS1307 (5 V) pelo conversor de nivel
#define PINO_SCL        9
#define PINO_TEMP1      4    // DS18B20 (os dois) ou NTC de dentro
#define PINO_TEMP2      1    // so para NTC: o de fora
#define PINO_BATERIA    5    // divisor 100k / 22k
#define PINO_LANTERNA   6    // divisor 100k / 22k; fio dimerizado, ver LANTERNA_VOLTS
#define PINO_BUZZER     7    // buzzer ativo, com transistor
#define PINO_BT_ESQ     15   // botoes ligam o pino ao GND
#define PINO_BT_DIR     16
#define PINO_BT_OK      17
#define PINO_VELOCIDADE 18   // opcional: sinal de velocidade, com transistor
#define PINO_BRILHO     10   // opcional: brilho do display, com transistor

// So usados com LCD_I2C 0 (pino RW do display vai ao GND)
#define PINO_LCD_RS 11
#define PINO_LCD_E  12
#define PINO_LCD_D4 13
#define PINO_LCD_D5 14
#define PINO_LCD_D6 21
#define PINO_LCD_D7 47

// ---- Divisores de tensao (12 V -> 3,3 V) ----
#define DIV_R_CIMA   100.0f
#define DIV_R_BAIXO   22.0f

// ---- Lanterna ----
// Acima desta tensao o fio conta como aceso. E baixa porque o dimmer do painel reduz a tensao.
#define LANTERNA_VOLTS  3.0f

// ---- NTC (so com SENSOR_TIPO 2) ----
#define NTC_R25      10000.0f
#define NTC_BETA      3950.0f
#define NTC_R_SERIE  10000.0f   // resistor entre o pino e 3,3 V
