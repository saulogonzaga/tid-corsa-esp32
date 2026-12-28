#include "nucleo.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define GRAU  "\xDF"
#define SETA_E "\x7F"
#define SETA_D "\x7E"
static const char CHEIO = (char)0xFF;
static const char PONTO = (char)0xA5;

// ---------------------------------------------------------------- datas
uint8_t diasNoMes(uint16_t ano, uint8_t mes) {
  static const uint8_t d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (mes < 1 || mes > 12) return 31;
  return (mes == 2 && ano % 4 == 0) ? 29 : d[mes - 1];   // vale de 2000 a 2099
}
int32_t diasDesde2000(uint16_t ano, uint8_t mes, uint8_t dia) {
  int32_t a = ano - 2000, t = a * 365 + (a + 3) / 4;
  for (uint8_t m = 1; m < mes; m++) t += diasNoMes(ano, m);
  return t + dia - 1;
}
bool dataPlausivel(const DataHora &d) {
  return d.ano >= 2025 && d.ano <= 2099 && d.mes >= 1 && d.mes <= 12 && d.dia >= 1 &&
         d.dia <= diasNoMes(d.ano, d.mes) && d.hora < 24 && d.min < 60 && d.seg < 60;
}

// ---------------------------------------------------------------- config
Config configPadrao() {
  Config c;
  memset(&c, 0, sizeof c);
  c.versao = CONFIG_VERSAO;
  c.brilhoDia = 100;
  c.brilhoNoite = 25;
  c.bip = 1;
  c.ajusteTensao = 1000;
  c.avisoVel = 110;
  c.descansoMin = 120;
  // Intervalos de exemplo: confira no manual do carro e mude pelo Wi-Fi.
  c.manut[0].intervaloDias = 180;  c.manut[0].intervaloKm = 5000;    // oleo
  c.manut[1].intervaloDias = 1460; c.manut[1].intervaloKm = 50000;   // correia
  c.manut[2].intervaloDias = 15;                                     // pneus
  return c;
}
template <class T> static void prende(T &v, int32_t mn, int32_t mx) {
  if ((int32_t)v < mn) v = (T)mn;
  if ((int32_t)v > mx) v = (T)mx;
}
void corrigeConfig(Config &c) {
  c.versao = CONFIG_VERSAO;
  prende(c.brilhoDia, 10, 100);
  prende(c.brilhoNoite, 5, 100);
  c.bip = c.bip ? 1 : 0;
  c.trocaSensores = c.trocaSensores ? 1 : 0;
  prende(c.ajusteTensao, 800, 1200);
  prende(c.ajusteInt, -100, 100);
  prende(c.ajusteExt, -100, 100);
  prende(c.pulsosKm, 0, 60000);
  prende(c.avisoVel, 0, 180);
  prende(c.descansoMin, 0, 480);
  for (Manutencao &m : c.manut) {
    prende(m.ultimoDia, 0, 36524);
    prende(m.intervaloDias, 0, 3650);
    prende(m.intervaloKm, 0, 65000);
  }
}

// ---------------------------------------------------------------- inicio
void Nucleo::MinMax::zera() { min = max = NAN; }
void Nucleo::MinMax::junta(float v) {
  if (isnan(v)) return;
  if (isnan(min) || v < min) min = v;
  if (isnan(max) || v > max) max = v;
}

void Nucleo::inicia(const Config &c, const Dados &d) {
  cfg = c;
  corrigeConfig(cfg);
  dados = d;
  mInt_.zera(); mExt_.zera(); mVolts_.zera();
  tInt_ = tExt_ = volts_ = NAN;
  for (uint8_t i = 0; i < N_ALERTAS; i++) {
    condDesde_[i] = avisadoMs_[i] = 0;
    condAtiva_[i] = avisado_[i] = false;
  }
  for (auto &l : tela) { memset(l, ' ', 20); l[20] = 0; }
}

const char *Nucleo::nomeManut(uint8_t i) const {
  static const char *n[N_MANUT] = {"Oleo do motor", "Correia dentada", "Calibrar pneus"};
  return i < N_MANUT ? n[i] : "";
}
int32_t Nucleo::minutosAgora() const {
  const DataHora &a = e_.agora;
  return a.valida ? diasDesde2000(a.ano, a.mes, a.dia) * 1440 + a.hora * 60 + a.min : 0;
}
uint32_t Nucleo::cronoMs() const { return cronoAcum_ + (crono_ ? e_.ms - cronoIni_ : 0); }

uint8_t Nucleo::brilho() const {
  if (alertaNaTela_ >= 0) return cfg.brilhoDia > 0 && !e_.lanterna ? cfg.brilhoDia : cfg.brilhoNoite;
  if (apagado_) return 0;
  return e_.lanterna ? cfg.brilhoNoite : cfg.brilhoDia;
}

// ---------------------------------------------------------------- passo
void Nucleo::passo(const Entradas &e) {
  if (primeiro_) {
    primeiro_ = false;
    inicioMs_ = ultimoMs_ = velMs_ = e.ms;
    pulsosAnt_ = e.pulsos;
  }
  uint32_t dt = e.ms - ultimoMs_;
  ultimoMs_ = e.ms;
  e_ = e;

  float a = cfg.trocaSensores ? e.tExt : e.tInt, b = cfg.trocaSensores ? e.tInt : e.tExt;
  tInt_ = a + cfg.ajusteInt / 10.0f;
  tExt_ = b + cfg.ajusteExt / 10.0f;
  mInt_.junta(tInt_);
  mExt_.junta(tExt_);

  float v = e.volts * cfg.ajusteTensao / 1000.0f;
  if (isnan(v) || isnan(volts_)) volts_ = v;
  else volts_ += (v - volts_) * (dt >= 500 ? 1.0f : dt / 500.0f);
  // Espera 3 s para o filtro assentar antes de guardar minimo e maximo
  if (e.ms - inicioMs_ > 3000) mVolts_.junta(volts_);

  trataVelocidade(e.ms);

  // Alternador carregando = motor ligado
  if (volts_ > 13.2f || vel_ > 3) motor_ = true;
  else if (!(volts_ >= 12.9f)) motor_ = false;

  trataDatas();
  if (motor_) {
    msViagem_ += dt;
    while (msViagem_ >= 1000) {
      msViagem_ -= 1000;
      dados.segViagem++;
      dados.segDirigindo++;
    }
  }

  trataBotoes(e.ms);
  if (modo_ == M_WIFI && !wifiPedido) modo_ = M_TELAS;     // desligou por tempo
  if ((modo_ == M_MENU || modo_ == M_EDITA) && e.ms - mexeuMs_ > 30000) modo_ = M_TELAS;
  trataAlertas(e.ms);
  desenha();
}

// Na primeira data valida apos ligar, ve quanto tempo o carro ficou parado.
void Nucleo::trataDatas() {
  int32_t m = minutosAgora();
  if (!m) return;
  if (!viuData_) {
    viuData_ = true;
    int32_t parado = m - dados.ultimaVez;
    if (dados.ultimaVez == 0 || parado < 0 || parado >= 120) {   // 2 h: viagem nova
      dados.segViagem = dados.metrosViagem = 0;
      dados.inicioViagem = m;
    }
    if (dados.ultimaVez == 0 || parado < 0 || parado >= 15) dados.segDirigindo = 0;
  }
  dados.ultimaVez = m;
}

void Nucleo::trataVelocidade(uint32_t ms) {
  uint32_t dt = ms - velMs_;
  if (dt < 500) return;
  uint32_t n = e_.pulsos - pulsosAnt_;
  pulsosAnt_ = e_.pulsos;
  velMs_ = ms;
  if (!cfg.pulsosKm) { vel_ = velMetade_ = 0; return; }

  float metros = n * 1000.0f / cfg.pulsosKm;
  float v = metros * 3600.0f / dt;          // m/ms -> km/h
  if (v > 250) return;                      // ruido eletrico
  float antes = velMetade_;
  vel_ = (v + antes) / 2;                   // media das duas ultimas janelas
  velMetade_ = v;
  if (vel_ > velMax_) velMax_ = vel_;
  restoMetros_ += metros;
  uint32_t inteiro = (uint32_t)restoMetros_;
  restoMetros_ -= inteiro;
  dados.metrosViagem += inteiro;
  dados.metrosTotal += inteiro;

  // Tempo de 0 a 100
  if (vel_ < 0.5f) { arma100_ = true; conta100_ = false; }
  else if (arma100_) { arma100_ = false; conta100_ = true; ini100_ = ms - dt; }   // precisao: ~0,5 s
  if (conta100_ && v >= 100) {              // v vale no meio da janela: interpola ate 100
    conta100_ = false;
    float volta = v > antes ? (v - 100) / (v - antes) * dt : 0;
    t100_ = (ms - dt / 2 - volta - ini100_) / 1000.0f;
  }
}

// ---------------------------------------------------------------- botoes
void Nucleo::trataBotoes(uint32_t ms) {
  const bool cru[3] = {e_.btEsq, e_.btDir, e_.btOk};
  for (uint8_t i = 0; i < 3; i++) {
    Botao &b = bt_[i];
    if (cru[i] != b.cru) { b.cru = cru[i]; b.mudou = ms; }
    if (b.cru != b.firme && ms - b.mudou >= 25) {
      b.firme = b.cru;
      if (b.firme) {
        b.longo = false;
        b.desde = b.rep = ms;
        if (alertaNaTela_ >= 0) { alertaNaTela_ = -1; b.longo = true; }   // so fecha o aviso
        else if (apagado_) { apagado_ = false; b.longo = true; }          // so acende
        else if (modo_ == M_EDITA && i < 2) apertou(i, false);
      } else if (!b.longo && !(modo_ == M_EDITA && i < 2)) {
        apertou(i, false);
      }
    }
    if (b.firme && !b.longo) {
      if (modo_ == M_EDITA && i < 2) {                       // segurar repete
        uint32_t espera = ms - b.desde > 2500 ? 40 : 120;
        if (ms - b.desde > 500 && ms - b.rep >= espera) { b.rep = ms; apertou(i, false); }
      } else if (ms - b.desde >= 800) {
        b.longo = true;
        apertou(i, true);
      }
    }
  }
}

void Nucleo::mudaTela(int8_t p) {
  do telaSel_ = (Tela)((telaSel_ + N_TELAS + p) % N_TELAS);
  while (telaSel_ == T_VEL && !cfg.pulsosKm);
}

void Nucleo::zeraTela() {
  switch (telaSel_) {
    case T_TEMP: mInt_.zera(); mExt_.zera(); break;
    case T_BATERIA: mVolts_.zera(); break;
    case T_VIAGEM:
      dados.segViagem = dados.metrosViagem = 0;
      dados.inicioViagem = minutosAgora();
      break;
    case T_VEL: velMax_ = 0; t100_ = 0; break;
    case T_CRONO: cronoAcum_ = 0; cronoIni_ = e_.ms; break;
    case T_MANUT:
      if (!e_.agora.valida) return;
      cfg.manut[manutSel_].ultimoDia = diasDesde2000(e_.agora.ano, e_.agora.mes, e_.agora.dia);
      cfg.manut[manutSel_].ultimoMetro = dados.metrosTotal;
      salvarConfig = true;
      break;
    default: return;
  }
  bipes = 1;
}

enum Item : uint8_t {
  I_HORA, I_MIN, I_DIA, I_MES, I_ANO, I_BRDIA, I_BRNOITE, I_BIP, I_VEL, I_DESCANSO,
  I_TROCA, I_AJINT, I_AJEXT, I_AJVOLT, I_PULSOS, I_MEDIR, I_WIFI, I_SAIR, N_ITENS
};
static const char *NOME_ITEM[N_ITENS] = {
  "Hora", "Minuto", "Dia", "Mes", "Ano", "Brilho dia", "Brilho noite", "Bip",
  "Aviso veloc", "Descanso", "Inverte sens", "Ajuste dentro", "Ajuste fora",
  "Ajuste volts", "Pulsos/km", "Medir 1 km", "Wi-Fi", "Sair"};

void Nucleo::apertou(uint8_t b, bool longo) {
  mexeuMs_ = e_.ms;
  int8_t p = b == 0 ? -1 : 1;
  switch (modo_) {
    case M_TELAS:
      if (b < 2) {
        if (!longo) mudaTela(p);
        else if (b == 0) zeraTela();
        else apagado_ = true;
      } else if (longo) {
        modo_ = M_MENU;
        item_ = 0;
      } else if (telaSel_ == T_CRONO) {
        if (crono_) cronoAcum_ += e_.ms - cronoIni_;
        else cronoIni_ = e_.ms;
        crono_ = !crono_;
      } else if (telaSel_ == T_MANUT) {
        manutSel_ = (manutSel_ + 1) % N_MANUT;
      } else {
        telaSel_ = T_RELOGIO;
      }
      break;

    case M_MENU:
      if (b < 2) { if (!longo) item_ = (item_ + N_ITENS + p) % N_ITENS; }
      else if (longo || item_ == I_SAIR) modo_ = M_TELAS;
      else if (item_ == I_WIFI) { wifiPedido = true; modo_ = M_WIFI; }
      else if (item_ == I_MEDIR) { kmIni_ = e_.pulsos; modo_ = M_MEDE_KM; }
      else { valor_ = leItem(item_); modo_ = M_EDITA; }
      break;

    case M_EDITA:
      if (b < 2) {
        int32_t mn, mx, ps;
        limites(item_, &mn, &mx, &ps);
        valor_ += p * ps;
        if (valor_ > mx) valor_ = item_ <= I_ANO ? mn : mx;   // relogio da a volta
        if (valor_ < mn) valor_ = item_ <= I_ANO ? mx : mn;
      } else {
        if (!longo) gravaItem(item_, valor_);                 // segurar OK = cancela
        modo_ = M_MENU;
      }
      break;

    case M_MEDE_KM:
      if (b == 2 && !longo) {
        uint32_t n = e_.pulsos - kmIni_;
        if (n >= 100 && n <= 60000) { cfg.pulsosKm = n; salvarConfig = true; bipes = 2; }
        else bipes = 3;
      }
      modo_ = M_MENU;
      break;

    case M_WIFI:
      if (b == 2) { wifiPedido = false; modo_ = M_TELAS; }
      break;
  }
}

// ---------------------------------------------------------------- menu
int32_t Nucleo::leItem(uint8_t i) const {
  switch (i) {
    case I_HORA: return e_.agora.hora;
    case I_MIN: return e_.agora.min;
    case I_DIA: return e_.agora.dia;
    case I_MES: return e_.agora.mes;
    case I_ANO: return e_.agora.ano < 2025 ? 2027 : e_.agora.ano;
    case I_BRDIA: return cfg.brilhoDia;
    case I_BRNOITE: return cfg.brilhoNoite;
    case I_BIP: return cfg.bip;
    case I_VEL: return cfg.avisoVel;
    case I_DESCANSO: return cfg.descansoMin;
    case I_TROCA: return cfg.trocaSensores;
    case I_AJINT: return cfg.ajusteInt;
    case I_AJEXT: return cfg.ajusteExt;
    case I_AJVOLT: return cfg.ajusteTensao;
    case I_PULSOS: return cfg.pulsosKm;
  }
  return 0;
}
void Nucleo::limites(uint8_t i, int32_t *mn, int32_t *mx, int32_t *ps) const {
  *ps = 1; *mn = 0; *mx = 1;
  switch (i) {
    case I_HORA: *mx = 23; break;
    case I_MIN: *mx = 59; break;
    case I_DIA: *mn = 1; *mx = diasNoMes(e_.agora.ano, e_.agora.mes); break;
    case I_MES: *mn = 1; *mx = 12; break;
    case I_ANO: *mn = 2025; *mx = 2099; break;
    case I_BRDIA: *mn = 10; *mx = 100; *ps = 5; break;
    case I_BRNOITE: *mn = 5; *mx = 100; *ps = 5; break;
    case I_VEL: *mx = 180; *ps = 5; break;
    case I_DESCANSO: *mx = 480; *ps = 30; break;
    case I_AJINT: case I_AJEXT: *mn = -100; *mx = 100; *ps = 5; break;
    case I_AJVOLT: *mn = 800; *mx = 1200; break;
    case I_PULSOS: *mx = 60000; *ps = 10; break;
  }
}
void Nucleo::gravaItem(uint8_t i, int32_t v) {
  if (i <= I_ANO) {
    DataHora d = e_.agora;
    if (!d.valida) { d = DataHora(); d.ano = 2027; }
    switch (i) {
      case I_HORA: d.hora = v; break;
      case I_MIN: d.min = v; d.seg = 0; break;
      case I_DIA: d.dia = v; break;
      case I_MES: d.mes = v; break;
      case I_ANO: d.ano = v; break;
    }
    if (d.dia > diasNoMes(d.ano, d.mes)) d.dia = diasNoMes(d.ano, d.mes);
    d.valida = true;
    novaHora = d;
    acertarRelogio = true;
    return;
  }
  switch (i) {
    case I_BRDIA: cfg.brilhoDia = v; break;
    case I_BRNOITE: cfg.brilhoNoite = v; break;
    case I_BIP: cfg.bip = v; break;
    case I_VEL: cfg.avisoVel = v; break;
    case I_DESCANSO: cfg.descansoMin = v; break;
    case I_TROCA: cfg.trocaSensores = v; mInt_.zera(); mExt_.zera(); break;
    case I_AJINT: cfg.ajusteInt = v; mInt_.zera(); break;
    case I_AJEXT: cfg.ajusteExt = v; mExt_.zera(); break;
    case I_AJVOLT: cfg.ajusteTensao = v; mVolts_.zera(); break;
    case I_PULSOS: cfg.pulsosKm = v; break;
  }
  salvarConfig = true;
}
void Nucleo::textoItem(uint8_t i, int32_t v, char *s, int n) const {
  switch (i) {
    case I_BRDIA: case I_BRNOITE: snprintf(s, n, "%d%%", (int)v); break;
    case I_BIP: case I_TROCA: snprintf(s, n, "%s", v ? "sim" : "nao"); break;
    case I_VEL: case I_PULSOS:
      if (v) snprintf(s, n, "%d", (int)v); else snprintf(s, n, "nao");
      break;
    case I_DESCANSO:
      if (v) snprintf(s, n, "%dh%02d", (int)v / 60, (int)v % 60); else snprintf(s, n, "nao");
      break;
    case I_AJINT: case I_AJEXT: snprintf(s, n, "%+.1f", v / 10.0f); break;
    case I_AJVOLT:   // mostra a tensao que resulta do ajuste, para comparar com o multimetro
      if (isnan(e_.volts)) snprintf(s, n, "--");
      else snprintf(s, n, "%.2f", e_.volts * v / 1000.0f);
      break;
    case I_MEDIR: case I_WIFI: case I_SAIR: s[0] = 0; break;
    default: snprintf(s, n, i <= I_MES ? "%02d" : "%d", (int)v);
  }
}

// ---------------------------------------------------------------- alertas
bool Nucleo::vencida(uint8_t i, int32_t *dias, int32_t *km) const {
  const Manutencao &m = cfg.manut[i];
  *dias = *km = INT32_MAX;
  if (!m.ultimoDia) return false;
  if (m.intervaloDias && e_.agora.valida)
    *dias = m.ultimoDia + m.intervaloDias - diasDesde2000(e_.agora.ano, e_.agora.mes, e_.agora.dia);
  if (m.intervaloKm && cfg.pulsosKm)
    *km = m.intervaloKm - (int32_t)((dados.metrosTotal - m.ultimoMetro) / 1000);
  return *dias <= 0 || *km <= 0;
}

// liga: condicao presente; desliga: condicao claramente ausente (histerese)
void Nucleo::condicao(Alerta a, bool liga, bool desliga, uint32_t esperaMs, uint32_t repeteMs) {
  if (desliga) { condDesde_[a] = 0; condAtiva_[a] = avisado_[a] = false; return; }
  if (!liga && !condAtiva_[a]) { condDesde_[a] = 0; return; }
  if (!condDesde_[a]) condDesde_[a] = e_.ms ? e_.ms : 1;
  if (e_.ms - condDesde_[a] >= esperaMs) condAtiva_[a] = true;
  if (condAtiva_[a] && avisado_[a] && repeteMs && e_.ms - avisadoMs_[a] >= repeteMs) avisado_[a] = false;
}

void Nucleo::trataAlertas(uint32_t ms) {
  const float v = volts_;
  const uint32_t MIN = 60000;
  condicao(A_SOBRECARGA, v > 15.0f, !(v > 14.8f), 10000, 5 * MIN);
  condicao(A_BATERIA, v < 11.8f, !(v < 12.2f), 20000, 10 * MIN);
  condicao(A_ALTERNADOR, vel_ > 10 && v < 12.8f, vel_ < 1 || !(v < 13.1f), 60000, 5 * MIN);
  condicao(A_VEL, cfg.avisoVel && vel_ > cfg.avisoVel, !cfg.avisoVel || vel_ < cfg.avisoVel - 3, 2000, MIN);
  condicao(A_GELO, tExt_ <= 3.0f, !(tExt_ < 5.0f), 5000, 0);
  bool cansou = cfg.descansoMin && dados.segDirigindo >= cfg.descansoMin * 60UL;
  condicao(A_DESCANSO, cansou, !cansou, 0, 15 * MIN);
  int32_t d, k;
  bool venceu = false;
  for (uint8_t i = 0; i < N_MANUT; i++) venceu |= vencida(i, &d, &k);
  condicao(A_MANUT, venceu, !venceu, 6000, 0);              // uma vez por partida

  if (alertaNaTela_ >= 0) {
    if (ms - alertaMs_ > 8000 || !condAtiva_[alertaNaTela_]) alertaNaTela_ = -1;
    return;
  }
  if (modo_ != M_TELAS || ms - inicioMs_ < 3000) return;    // nao atrapalha o menu
  for (uint8_t i = 0; i < N_ALERTAS; i++) {
    if (!condAtiva_[i] || avisado_[i]) continue;
    avisado_[i] = true;
    avisadoMs_[i] = alertaMs_ = ms;
    alertaNaTela_ = i;
    bipes = 3;
    if (i == A_MANUT) {
      telaSel_ = T_MANUT;                                   // ja abre no item vencido
      for (uint8_t j = 0; j < N_MANUT; j++) if (vencida(j, &d, &k)) { manutSel_ = j; break; }
    }
    break;
  }
}

// ---------------------------------------------------------------- desenho
// Partes dos numeros grandes (2 linhas x 3 colunas por digito)
const uint8_t GLIFOS[8][8] = {
  {0x07, 0x0F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F},   // 0 canto alto esquerdo
  {0x1F, 0x1F, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00},   // 1 barra alta
  {0x1C, 0x1E, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F},   // 2 canto alto direito
  {0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x0F, 0x07},   // 3 canto baixo esquerdo
  {0x00, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x1F, 0x1F},   // 4 barra baixa
  {0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1E, 0x1C},   // 5 canto baixo direito
  {0x1F, 0x1F, 0x1F, 0x00, 0x00, 0x00, 0x1F, 0x1F},   // 6 barras alta e do meio
  {0x1F, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x1F, 0x1F}};  // 7 barras do meio e baixa

// Codigos 8 a 15 sao espelho de 0 a 7 no display; assim o texto nunca tem byte zero.
static const char DIGITO[10][7] = {
  "\x08\x09\x0A\x0B\x0C\x0D", "\x09\x0A \x0C\xFF\x0C", "\x0E\x0E\x0A\x0B\x0F\x0F",
  "\x0E\x0E\x0A\x0F\x0F\x0D", "\x0B\x0C\xFF  \xFF", "\xFF\x0E\x0E\x0F\x0F\x0D",
  "\x08\x0E\x0E\x0B\x0F\x0D", "\x09\x09\x0A  \xFF", "\x08\x0E\x0A\x0B\x0F\x0D",
  "\x08\x0E\x0A\x0F\x0F\x0D"};

void Nucleo::poe(uint8_t lin, uint8_t col, const char *fmt, ...) {
  char b[40];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  for (uint8_t i = 0; b[i] && col < 20; i++, col++) tela[lin][col] = b[i];
}
void Nucleo::direita(uint8_t lin, const char *fmt, ...) {
  char b[40];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  int n = strlen(b);
  poe(lin, n >= 20 ? 0 : 20 - n, "%s", b);
}
void Nucleo::grande(uint8_t col, uint8_t d) {
  for (uint8_t i = 0; i < 6; i++) tela[1 + i / 3][col + i % 3] = DIGITO[d % 10][i];
}
void Nucleo::grandeHora(uint8_t a, uint8_t b, bool pontos) {
  grande(1, a / 10); grande(5, a % 10);
  grande(11, b / 10); grande(15, b % 10);
  if (pontos) tela[1][9] = tela[2][9] = PONTO;
}

static const char *num(char *s, int n, const char *fmt, float v) {
  if (isnan(v)) snprintf(s, n, "--");
  else snprintf(s, n, fmt, v);
  return s;
}
static const char *inteiro(char *s, int n, float v) {   // evita "-0"
  if (isnan(v)) snprintf(s, n, "--");
  else snprintf(s, n, "%d", (int)lroundf(v));
  return s;
}

void Nucleo::desenha() {
  for (auto &l : tela) { memset(l, ' ', 20); l[20] = 0; }
  if (e_.ms - inicioMs_ < 2000) {
    poe(1, 5, "CORSA 2010");
    poe(2, 5, "TID v" TID_VERSAO);
    return;
  }
  if (alertaNaTela_ >= 0) { desenhaAlerta(); return; }
  switch (modo_) {
    case M_TELAS: desenhaTela(); break;
    case M_MENU: case M_EDITA: desenhaMenu(); break;
    case M_MEDE_KM:
      poe(0, 0, "MEDIR 1 KM");
      poe(1, 0, "Pulsos: %lu", (unsigned long)(e_.pulsos - kmIni_));
      poe(2, 0, "Rode 1 km exato e");
      poe(3, 0, "aperte OK. " SETA_E " cancela");
      break;
    case M_WIFI:
      poe(0, 0, "Wi-Fi: %s", wifiRede[0] ? wifiRede : "ligando...");
      if (wifiRede[0]) {
        poe(1, 0, "Senha: %s", wifiSenha);
        poe(2, 0, "http://%s", wifiIp);
        poe(3, 0, "OK desliga");
      }
      break;
  }
}

void Nucleo::desenhaTela() {
  static const char *SEM[] = {"Sab", "Dom", "Seg", "Ter", "Qua", "Qui", "Sex"};  // 01/01/2000 = sabado
  const DataHora &a = e_.agora;
  char x[12], y[12];
  switch (telaSel_) {
    case T_RELOGIO: {
      if (a.valida) {
        poe(0, 0, "%s %02d/%02d/%02d", SEM[diasDesde2000(a.ano, a.mes, a.dia) % 7], a.dia, a.mes, a.ano % 100);
        grandeHora(a.hora, a.min, a.seg % 2 == 0);
      } else {
        poe(1, 2, "Acerte o relogio");
        poe(2, 2, "Segure OK: menu");
      }
      for (bool c : condAtiva_) if (c) tela[0][13] = '!';
      if (!isnan(volts_)) direita(0, "%.1fV", volts_);
      poe(3, 0, "Dentro %s" GRAU, inteiro(x, sizeof x, tInt_));
      direita(3, "Fora %s" GRAU, inteiro(y, sizeof y, tExt_));
      break;
    }
    case T_TEMP: {
      poe(0, 0, "TEMPERATURA");
      poe(1, 0, "       Agora Min Max");
      const float at[2] = {tInt_, tExt_};
      const MinMax *mm[2] = {&mInt_, &mExt_};
      for (uint8_t i = 0; i < 2; i++) {
        poe(2 + i, 0, "%s", i ? "Fora" : "Dentro");
        poe(2 + i, 7, "%5s", num(x, sizeof x, "%.1f", at[i]));
        poe(2 + i, 13, "%3s", inteiro(x, sizeof x, mm[i]->min));
        poe(2 + i, 17, "%3s", inteiro(x, sizeof x, mm[i]->max));
      }
      break;
    }
    case T_BATERIA: {
      poe(0, 0, "BATERIA");
      direita(0, "%s V", num(x, sizeof x, "%.1f", volts_));
      float n = isnan(volts_) ? 0 : (volts_ - 10) / 6 * 20;       // barra de 10 a 16 V
      for (uint8_t i = 0; i < 20; i++) tela[1][i] = i < n ? CHEIO : '-';
      const char *s = isnan(volts_) ? "Sem leitura" : volts_ > 15.0f ? "Carga excessiva!"
                    : volts_ > 13.1f ? "Carregando normal" : volts_ > 12.4f ? "Sem carga, boa"
                    : volts_ > 11.8f ? "Sem carga, baixa" : "Descarregada!";
      poe(2, 0, "%s", s);
      poe(3, 0, "Min %s", num(x, sizeof x, "%.1f", mVolts_.min));
      direita(3, "Max %s", num(x, sizeof x, "%.1f", mVolts_.max));
      break;
    }
    case T_VIAGEM: {
      uint32_t s = dados.segViagem;
      poe(0, 0, "VIAGEM");
      if (dados.inicioViagem) {
        int32_t m = dados.inicioViagem % 1440;
        direita(0, "desde %02d:%02d", (int)(m / 60), (int)(m % 60));
      }
      poe(1, 0, "Motor ligado");
      direita(1, "%lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60));
      if (cfg.pulsosKm) {
        poe(2, 0, "Distancia");
        direita(2, "%.1f km", dados.metrosViagem / 1000.0f);
        poe(3, 0, "Media");
        direita(3, "%d km/h", s ? (int)(dados.metrosViagem * 3.6f / s + 0.5f) : 0);
      } else {
        poe(2, 0, "Sem parar");
        direita(2, "%lu:%02lu", (unsigned long)(dados.segDirigindo / 3600), (unsigned long)(dados.segDirigindo / 60 % 60));
        poe(3, 0, "Segure " SETA_E " para zerar");
      }
      break;
    }
    case T_VEL: {
      poe(0, 0, "VELOCIDADE");
      int v = (int)(vel_ + 0.5f);
      if (v > 99) grande(1, v / 100);
      if (v > 9) grande(5, v / 10 % 10);
      grande(9, v % 10);
      poe(2, 14, "km/h");
      poe(3, 0, "Max %d", (int)(velMax_ + 0.5f));
      if (t100_ > 0) direita(3, "0-100 %.1fs", t100_);
      break;
    }
    case T_CRONO: {
      uint32_t t = cronoMs(), s = t / 1000;
      poe(0, 0, "CRONOMETRO");
      if (s >= 3600) direita(0, "+%lu h", (unsigned long)(s / 3600));
      grandeHora(s / 60 % 60, s % 60, true);
      poe(2, 18, ".%d", (int)(t / 100 % 10));
      poe(3, 0, "OK %s", crono_ ? "para" : "inicia");
      direita(3, SETA_E " zera");
      break;
    }
    case T_MANUT: {
      int32_t d, k;
      const Manutencao &m = cfg.manut[manutSel_];
      vencida(manutSel_, &d, &k);
      poe(0, 0, "MANUTENCAO");
      direita(0, "%d/%d", manutSel_ + 1, N_MANUT);
      poe(1, 0, "%s", nomeManut(manutSel_));
      if (!m.ultimoDia) {
        poe(2, 0, "Nao iniciado");
      } else {
        if (d != INT32_MAX) poe(2, 0, d > 0 ? "Faltam %ld dias" : "VENCIDO ha %ld dias", (long)(d > 0 ? d : -d));
        else poe(2, 0, "Sem prazo em dias");
        if (k != INT32_MAX) {
          poe(3, 0, k > 0 ? "Faltam %ld km" : "VENCIDO ha %ld km", (long)(k > 0 ? k : -k));
          break;
        }
      }
      poe(3, 0, "Segure " SETA_E " feito hoje");
      break;
    }
    default: break;
  }
}

void Nucleo::desenhaMenu() {
  uint8_t topo = item_ < 1 ? 0 : item_ > N_ITENS - 3 ? N_ITENS - 4 : item_ - 1;
  for (uint8_t l = 0; l < 4; l++) {
    uint8_t i = topo + l;
    bool edita = i == item_ && modo_ == M_EDITA;
    char v[12];
    textoItem(i, edita ? valor_ : leItem(i), v, sizeof v);
    if (i == item_) tela[l][0] = SETA_D[0];
    poe(l, 1, "%s", NOME_ITEM[i]);
    if (edita) direita(l, "[%s]", v);
    else direita(l, "%s", v);
  }
}

void Nucleo::desenhaAlerta() {
  static const char *T[N_ALERTAS][2] = {
    {"Carga excessiva", "Veja o alternador"}, {"Bateria fraca", "Ligue o motor"},
    {"Alternador?", "Bateria nao carrega"}, {"Velocidade alta", ""},
    {"Risco de gelo", ""}, {"Hora de descansar", ""}, {"Manutencao vencida", ""}};
  uint8_t i = alertaNaTela_;
  char x[12];
  if ((e_.ms - alertaMs_) / 400 % 2 == 0) poe(0, 0, "!!!!!! ATENCAO !!!!!");
  poe(1, 0, "%s", T[i][0]);
  poe(2, 0, "%s", T[i][1]);
  if (i == A_VEL) poe(2, 0, "%d km/h, limite %d", (int)(vel_ + 0.5f), cfg.avisoVel);
  if (i == A_GELO) poe(2, 0, "Fora: %s" GRAU, num(x, sizeof x, "%.1f", tExt_));
  if (i == A_DESCANSO) poe(2, 0, "%lu min sem parar", (unsigned long)(dados.segDirigindo / 60));
  if (i == A_MANUT) poe(2, 0, "%s", nomeManut(manutSel_));
  if (i <= A_ALTERNADOR) direita(3, "%.1fV", volts_);
  poe(3, 0, "OK fecha");
}
