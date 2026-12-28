// Relogio de tempo real por I2C: serve para DS3231 e DS1307 (mesmo endereco e registros).
#pragma once
#include <Wire.h>
#include "nucleo.h"

namespace Relogio {
const uint8_t END = 0x68;
inline uint8_t deBcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
inline uint8_t paraBcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

inline DataHora le() {
  DataHora d;
  Wire.beginTransmission(END);
  Wire.write((uint8_t)0);
  if (Wire.endTransmission() != 0 || Wire.requestFrom(END, (uint8_t)7) != 7) return d;
  uint8_t r[7];
  for (uint8_t &b : r) b = Wire.read();
  if (r[0] & 0x80) return d;            // DS1307 parado: nunca foi acertado
  d.seg = deBcd(r[0] & 0x7F);
  d.min = deBcd(r[1] & 0x7F);
  d.hora = deBcd(r[2] & 0x3F);
  d.dia = deBcd(r[4] & 0x3F);
  d.mes = deBcd(r[5] & 0x1F);
  d.ano = 2000 + deBcd(r[6]);
  d.valida = dataPlausivel(d);          // sem bateria o DS3231 volta para o ano 2000
  return d;
}

inline bool acerta(const DataHora &d) {
  if (!dataPlausivel(d)) return false;
  Wire.beginTransmission(END);
  Wire.write((uint8_t)0);
  Wire.write(paraBcd(d.seg));
  Wire.write(paraBcd(d.min));
  Wire.write(paraBcd(d.hora));          // formato 24 h
  Wire.write((uint8_t)(diasDesde2000(d.ano, d.mes, d.dia) % 7 + 1));
  Wire.write(paraBcd(d.dia));
  Wire.write(paraBcd(d.mes));
  Wire.write(paraBcd(d.ano % 100));
  return Wire.endTransmission() == 0;
}
}  // namespace Relogio
