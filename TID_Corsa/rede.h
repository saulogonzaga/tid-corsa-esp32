// Wi-Fi do proprio TID: so liga quando pedido no menu e desliga sozinho.
#pragma once
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include "nucleo.h"
#include "pagina.h"
#include "relogio.h"

namespace Rede {
const uint32_t TEMPO_MAX = 10 * 60000UL;   // 10 min sem uso
static WebServer servidor(80);
static Nucleo *tid;
static bool ligada = false, rotasProntas = false;
static uint32_t ultimoUso = 0, reiniciaEm = 0;

static void mandaDados() {
  ultimoUso = millis();
  const Config &c = tid->cfg;
  DataHora d = Relogio::le();
  auto num = [](float v) { return isnan(v) ? String("--") : String(v, 1); };
  char hora[20];
  if (d.valida) snprintf(hora, sizeof hora, "%02d/%02d %02d:%02d:%02d", d.dia, d.mes, d.hora, d.min, d.seg);
  else strcpy(hora, "sem hora");
  String j = "{\"hora\":\"" + String(hora) + "\",\"volts\":\"" + num(tid->volts()) + "\",\"dentro\":\"" +
             num(tid->tempInt()) + "\",\"fora\":\"" + num(tid->tempExt()) + "\"";
  auto campo = [&j](const String &n, long v) { j += ",\"" + n + "\":" + String(v); };
  campo("brilhoDia", c.brilhoDia); campo("brilhoNoite", c.brilhoNoite);
  campo("bip", c.bip); campo("trocaSensores", c.trocaSensores);
  campo("ajusteInt", c.ajusteInt); campo("ajusteExt", c.ajusteExt);
  campo("ajusteTensao", c.ajusteTensao); campo("pulsosKm", c.pulsosKm);
  campo("avisoVel", c.avisoVel); campo("descansoMin", c.descansoMin);
  for (int i = 0; i < N_MANUT; i++) {
    campo("dias" + String(i), c.manut[i].intervaloDias);
    campo("km" + String(i), c.manut[i].intervaloKm);
  }
  servidor.send(200, "application/json", j + "}");
}

template <class T> static void pega(const String &n, T &v, long mn, long mx) {
  if (servidor.hasArg(n) && servidor.arg(n).length()) v = (T)constrain(servidor.arg(n).toInt(), mn, mx);
}
static void recebeAjustes() {
  ultimoUso = millis();
  Config &c = tid->cfg;
  pega("brilhoDia", c.brilhoDia, 10, 100); pega("brilhoNoite", c.brilhoNoite, 5, 100);
  pega("bip", c.bip, 0, 1); pega("trocaSensores", c.trocaSensores, 0, 1);
  pega("ajusteInt", c.ajusteInt, -100, 100); pega("ajusteExt", c.ajusteExt, -100, 100);
  pega("ajusteTensao", c.ajusteTensao, 800, 1200); pega("pulsosKm", c.pulsosKm, 0, 60000);
  pega("avisoVel", c.avisoVel, 0, 180); pega("descansoMin", c.descansoMin, 0, 480);
  for (int i = 0; i < N_MANUT; i++) {
    pega("dias" + String(i), c.manut[i].intervaloDias, 0, 3650);
    pega("km" + String(i), c.manut[i].intervaloKm, 0, 65000);
  }
  tid->salvarConfig = true;
  servidor.send(200, "text/plain; charset=utf-8", "Ajustes salvos");
}

static void recebeHora() {
  ultimoUso = millis();
  DataHora d;
  d.ano = servidor.arg("ano").toInt(); d.mes = servidor.arg("mes").toInt(); d.dia = servidor.arg("dia").toInt();
  d.hora = servidor.arg("hora").toInt(); d.min = servidor.arg("min").toInt(); d.seg = servidor.arg("seg").toInt();
  bool ok = Relogio::acerta(d);
  servidor.send(ok ? 200 : 500, "text/plain; charset=utf-8", ok ? "Relógio acertado" : "O módulo de relógio não respondeu");
}

static void recebePrograma() {             // chamado a cada pedaco do arquivo
  HTTPUpload &u = servidor.upload();
  ultimoUso = millis();
  feedLoopWDT();
  if (u.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
  else if (u.status == UPLOAD_FILE_WRITE) Update.write(u.buf, u.currentSize);
  else if (u.status == UPLOAD_FILE_END) Update.end(true);
  else Update.abort();
}

static void rotas() {
  servidor.on("/", HTTP_GET, [] { ultimoUso = millis(); servidor.send(200, "text/html", PAGINA); });
  servidor.on("/dados", HTTP_GET, mandaDados);
  servidor.on("/ajustes", HTTP_POST, recebeAjustes);
  servidor.on("/hora", HTTP_POST, recebeHora);
  servidor.on("/programa", HTTP_POST, [] {
    bool ok = Update.isFinished() && !Update.hasError();
    servidor.send(ok ? 200 : 500, "text/plain; charset=utf-8", ok ? "Pronto, reiniciando" : "Arquivo recusado, nada mudou");
    if (ok) reiniciaEm = millis() + 1000;
  }, recebePrograma);
  servidor.onNotFound([] { servidor.sendHeader("Location", "/"); servidor.send(302, "text/plain", ""); });
  rotasProntas = true;
}

// Chamar sempre no loop. "senha" e a senha fixa deste aparelho (8 digitos).
static void passo(Nucleo &n, const char *senha) {
  tid = &n;
  if (n.wifiPedido && !ligada) {
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP("TID-Corsa", senha)) { n.wifiPedido = false; WiFi.mode(WIFI_OFF); return; }
    if (!rotasProntas) rotas();
    servidor.begin();
    strlcpy(n.wifiRede, "TID-Corsa", sizeof n.wifiRede);
    strlcpy(n.wifiSenha, senha, sizeof n.wifiSenha);
    strlcpy(n.wifiIp, WiFi.softAPIP().toString().c_str(), sizeof n.wifiIp);
    ligada = true;
    ultimoUso = millis();
  }
  if (!ligada) return;
  servidor.handleClient();
  if (reiniciaEm && (int32_t)(millis() - reiniciaEm) > 0) ESP.restart();
  if (millis() - ultimoUso > TEMPO_MAX) n.wifiPedido = false;
  if (!n.wifiPedido) {
    servidor.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    n.wifiRede[0] = 0;
    ligada = false;
  }
}
}  // namespace Rede
