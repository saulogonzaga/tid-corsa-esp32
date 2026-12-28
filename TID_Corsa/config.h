// ============================================================
//  TID Corsa - configuracao do hardware
//  Mude aqui se suas pecas ou sua ligacao forem diferentes.
// ============================================================
#pragma once

// ---- Display 20x4 ----
// 1 = display com modulo I2C soldado atras (4 fios: GND VCC SDA SCL)
// 0 = display sem modulo (16 pinos), ligado em modo 4 bits
#define LCD_I2C 1

// ---- Sensores de temperatura ----
// 1 = DS18B20 (digital, 3 fios; os dois no mesmo pino)
// 2 = NTC 10k (2 fios; um pino para cada sensor)
#define SENSOR_TIPO 1

// ---- Pinos do ESP32-S3 ----
#define PINO_SDA        8    // I2C: relogio (3,3 V) e display (pelo conversor de nivel)
#define PINO_SCL        9
#define PINO_TEMP1      4    // DS18B20 (os dois) ou NTC de dentro
#define PINO_TEMP2      1    // so para NTC: o de fora
#define PINO_BATERIA    5    // divisor 100k / 22k
#define PINO_LANTERNA   6    // divisor 100k / 22k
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

// ---- NTC (so com SENSOR_TIPO 2) ----
#define NTC_R25      10000.0f
#define NTC_BETA      3950.0f
#define NTC_R_SERIE  10000.0f   // resistor entre o pino e 3,3 V
