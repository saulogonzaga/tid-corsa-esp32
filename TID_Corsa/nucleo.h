// Nucleo do TID: telas, menu, alertas e contas.
// Nao usa nada do Arduino, por isso roda tambem no PC (pasta testes).
#pragma once
#include <stdint.h>

#define TID_VERSAO "1.0"

struct DataHora {
  uint16_t ano = 2000;
  uint8_t mes = 1, dia = 1, hora = 0, min = 0, seg = 0;
  bool valida = false;
};
uint8_t diasNoMes(uint16_t ano, uint8_t mes);
int32_t diasDesde2000(uint16_t ano, uint8_t mes, uint8_t dia);
bool dataPlausivel(const DataHora &d);

const uint8_t N_MANUT = 3;
struct Manutencao {
  int32_t ultimoDia;      // dias desde 2000; 0 = ainda nao iniciado
  uint32_t ultimoMetro;
  uint16_t intervaloDias; // 0 = nao controla por tempo
  uint16_t intervaloKm;   // 0 = nao controla por km
};

struct Config {           // fica salva na flash
  uint16_t versao;
  uint8_t brilhoDia, brilhoNoite;   // 0 a 100 %
  uint8_t bip, trocaSensores;
  int16_t ajusteTensao;             // milesimos: 1000 = sem ajuste
  int16_t ajusteInt, ajusteExt;     // decimos de grau
  uint16_t pulsosKm;                // 0 = sem sinal de velocidade
  uint16_t avisoVel;                // km/h, 0 = desligado
  uint16_t descansoMin;             // minutos, 0 = desligado
  Manutencao manut[N_MANUT];
};
const uint16_t CONFIG_VERSAO = 1;
Config configPadrao();
void corrigeConfig(Config &c);      // traz valores fora da faixa para dentro

struct Dados {            // muda o tempo todo; salvo a cada minuto
  uint32_t segViagem, metrosViagem, segDirigindo;
  uint32_t metrosTotal;
  int32_t inicioViagem, ultimaVez;  // minutos desde 2000; 0 = sem data
};

struct Entradas {
  uint32_t ms = 0;
  DataHora agora;
  float tInt, tExt;       // NAN = sensor ausente
  float volts;            // NAN = sem leitura
  bool lanterna = false;
  uint32_t pulsos = 0;    // contador acumulado
  bool btEsq = false, btDir = false, btOk = false;  // true = apertado
};

// Diz se a lanterna esta acesa mesmo com o fio dimerizado, que pode vir pulsando.
// Conta as leituras altas em janelas de 200 ms; uma ou duas isoladas sao ruido.
class FiltroLanterna {
 public:
  bool passo(bool alta, uint32_t ms) {
    if (alta && altas_ < 255) altas_++;
    if (ms - inicio_ >= 200) { acesa_ = altas_ >= 3; altas_ = 0; inicio_ = ms; }
    return acesa_;
  }
 private:
  uint32_t inicio_ = 0;
  uint8_t altas_ = 0;
  bool acesa_ = false;
};

enum Tela : uint8_t { T_RELOGIO, T_TEMP, T_BATERIA, T_VIAGEM, T_VEL, T_CRONO, T_MANUT, N_TELAS };
enum Alerta : uint8_t { A_SOBRECARGA, A_BATERIA, A_ALTERNADOR, A_VEL, A_GELO, A_DESCANSO, A_MANUT, N_ALERTAS };

// Desenhos dos numeros grandes: gravar no display como caracteres 0 a 7.
extern const uint8_t GLIFOS[8][8];

class Nucleo {
 public:
  Config cfg;
  Dados dados;
  char tela[4][21];                 // o que deve aparecer no display

  // Pedidos do nucleo para o hardware (quem atende volta para false)
  bool salvarConfig = false;
  bool acertarRelogio = false;
  DataHora novaHora;
  uint8_t bipes = 0;

  // Wi-Fi: o nucleo pede, o hardware liga e preenche os textos
  bool wifiPedido = false;
  char wifiRede[20] = "", wifiSenha[12] = "", wifiIp[17] = "";

  void inicia(const Config &c, const Dados &d);
  void passo(const Entradas &e);    // chamar a cada ~10 a 50 ms
  uint8_t brilho() const;           // 0 a 100 %
  const char *nomeManut(uint8_t i) const;

  float velocidade() const { return vel_; }
  bool motorLigado() const { return motor_; }
  float tempInt() const { return tInt_; }
  float tempExt() const { return tExt_; }
  float volts() const { return volts_; }
  Tela telaAtual() const { return telaSel_; }

 private:
  enum Modo : uint8_t { M_TELAS, M_MENU, M_EDITA, M_MEDE_KM, M_WIFI };
  struct Botao { bool cru = false, firme = false, longo = false; uint32_t mudou = 0, desde = 0, rep = 0; };
  struct MinMax { float min, max; void zera(); void junta(float v); };

  Entradas e_;
  Modo modo_ = M_TELAS;
  Tela telaSel_ = T_RELOGIO;
  Botao bt_[3];
  uint32_t inicioMs_ = 0, ultimoMs_ = 0;
  bool primeiro_ = true, apagado_ = false, ignoraSoltar_ = false, viuData_ = false;

  float tInt_, tExt_, volts_;
  MinMax mInt_, mExt_, mVolts_;
  bool motor_ = false;
  uint32_t msViagem_ = 0;

  uint32_t pulsosAnt_ = 0, velMs_ = 0;
  float vel_ = 0, velMetade_ = 0, velMax_ = 0, restoMetros_ = 0;
  bool arma100_ = false, conta100_ = false;
  uint32_t ini100_ = 0; float t100_ = 0;

  bool crono_ = false; uint32_t cronoIni_ = 0, cronoAcum_ = 0;
  uint8_t manutSel_ = 0;
  uint8_t item_ = 0; int32_t valor_ = 0; uint32_t mexeuMs_ = 0;
  uint32_t kmIni_ = 0;

  uint32_t condDesde_[N_ALERTAS];
  bool condAtiva_[N_ALERTAS], avisado_[N_ALERTAS];
  uint32_t avisadoMs_[N_ALERTAS];
  int8_t alertaNaTela_ = -1; uint32_t alertaMs_ = 0;

  void apertou(uint8_t b, bool longo);
  void trataBotoes(uint32_t ms);
  void trataVelocidade(uint32_t ms);
  void trataAlertas(uint32_t ms);
  void condicao(Alerta a, bool liga, bool desliga, uint32_t esperaMs, uint32_t repeteMs);
  void trataDatas();
  void mudaTela(int8_t passo);
  void zeraTela();
  bool vencida(uint8_t i, int32_t *dias, int32_t *km) const;
  int32_t minutosAgora() const;
  uint32_t cronoMs() const;

  int32_t leItem(uint8_t i) const;
  void limites(uint8_t i, int32_t *mn, int32_t *mx, int32_t *ps) const;
  void gravaItem(uint8_t i, int32_t v);
  void textoItem(uint8_t i, int32_t v, char *s, int n) const;

  void poe(uint8_t lin, uint8_t col, const char *fmt, ...);
  void direita(uint8_t lin, const char *fmt, ...);
  void grande(uint8_t col, uint8_t digito);
  void grandeHora(uint8_t a, uint8_t b, bool pontos);
  void desenha();
  void desenhaTela();
  void desenhaMenu();
  void desenhaAlerta();
};
