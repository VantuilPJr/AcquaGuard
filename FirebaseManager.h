#ifndef FIREBASE_MANAGER_H
#define FIREBASE_MANAGER_H

#include "Config.h"
#include "Logger.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

// FIREBASE_BASE_URL e FIREBASE_AUTH_TOKEN são definidos exclusivamente em
// secrets.h, arquivo ignorado pelo Git.
#ifndef FIREBASE_BASE_URL
#error "Defina FIREBASE_BASE_URL em secrets.h."
#endif
#ifndef FIREBASE_AUTH_TOKEN
#define FIREBASE_AUTH_TOKEN ""
#endif
#ifndef FIREBASE_COMPATIBILIDADE_SEM_TOKEN
#define FIREBASE_COMPATIBILIDADE_SEM_TOKEN 1
#endif

#define INTERVALO_COMANDOS 2000UL
#define INTERVALO_SYNC     5000UL

// GTS Root R1, publicado pelo Google Trust Services e válido até 2036.
static const char FIREBASE_ROOT_CA[] PROGMEM = R"EOF(
-----BEGIN CERTIFICATE-----
MIIFVzCCAz+gAwIBAgINAgPlk28xsBNJiGuiFzANBgkqhkiG9w0BAQwFADBHMQsw
CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU
MBIGA1UEAxMLR1RTIFJvb3QgUjEwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAw
MDAwWjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZp
Y2VzIExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjEwggIiMA0GCSqGSIb3DQEBAQUA
A4ICDwAwggIKAoICAQC2EQKLHuOhd5s73L+UPreVp0A8of2C+X0yBoJx9vaMf/vo
27xqLpeXo4xL+Sv2sfnOhB2x+cWX3u+58qPpvBKJXqeqUqv4IyfLpLGcY9vXmX7w
Cl7raKb0xlpHDU0QM+NOsROjyBhsS+z8CZDfnWQpJSMHobTSPS5g4M/SCYe7zUjw
TcLCeoiKu7rPWRnWr4+wB7CeMfGCwcDfLqZtbBkOtdh+JhpFAz2weaSUKK0Pfybl
qAj+lug8aJRT7oM6iCsVlgmy4HqMLnXWnOunVmSPlk9orj2XwoSPwLxAwAtcvfaH
szVsrBhQf4TgTM2S0yDpM7xSma8ytSmzJSq0SPly4cpk9+aCEI3oncKKiPo4Zor8
Y/kB+Xj9e1x3+naH+uzfsQ55lVe0vSbv1gHR6xYKu44LtcXFilWr06zqkUspzBmk
MiVOKvFlRNACzqrOSbTqn3yDsEB750Orp2yjj32JgfpMpf/VjsPOS+C12LOORc92
wO1AK/1TD7Cn1TsNsYqiA94xrcx36m97PtbfkSIS5r762DL8EGMUUXLeXdYWk70p
aDPvOmbsB4om3xPXV2V4J95eSRQAogB/mqghtqmxlbCluQ0WEdrHbEg8QOB+DVrN
VjzRlwW5y0vtOUucxD/SVRNuJLDWcfr0wbrM7Rv1/oFB2ACYPTrIrnqYNxgFlQID
AQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4E
FgQU5K8rJnEaK0gnhS9SZizv8IkTcT4wDQYJKoZIhvcNAQEMBQADggIBAJ+qQibb
C5u+/x6Wki4+omVKapi6Ist9wTrYggoGxval3sBOh2Z5ofmmWJyq+bXmYOfg6LEe
QkEzCzc9zolwFcq1JKjPa7XSQCGYzyI0zzvFIoTgxQ6KfF2I5DUkzps+GlQebtuy
h6f88/qBVRRiClmpIgUxPoLW7ttXNLwzldMXG+gnoot7TiYaelpkttGsN/H9oPM4
7HLwEXWdyzRSjeZ2axfG34arJ45JK3VmgRAhpuo+9K4l/3wV3s6MJT/KYnAK9y8J
ZgfIPxz88NtFMN9iiMG1D53Dn0reWVlHxYciNuaCp+0KueIHoI17eko8cdLiA6Ef
MgfdG+RCzgwARWGAtQsgWSl4vflVy2PFPEz0tv/bal8xa5meLMFrUKTX5hgUvYU/
Z6tGn6D/Qqc6f1zLXbBwHSs09dR2CQzreExZBfMzQsNhFRAbd03OIozUhfJFfbdT
6u9AWpQKXCBfTkBdYiJ23//OYb2MI3jSNwLgjt7RETeJ9r/tSQdirpLsQBqvFAnZ
0E6yove+7u7Y/9waLd64NnHi/Hm3lCXRSHNboTXns5lndcEZOitHTtNCjv0xyBZm
2tIMPNuzjsmhDYAPexZ3FL//2wmUspO8IFgV6dtxQ/PeEMMA3KgqlbbC1j+Qa3bb
bP6MvPJwNQzcmRk13NfIRmPVNnGuV/u3gm3c
-----END CERTIFICATE-----
)EOF";

static unsigned long g_tUltimoCmdCheck = 0;
static unsigned long g_tUltimoSync = 0;
static bool s_firebaseBusy = false;
static bool s_firebaseAvisadoSemToken = false;

inline bool comandoFirebaseAnteriorAoPainel(const JsonDocument& comando) {
    if (g_ultimaAcaoWebEpoch == 0 || !comando.containsKey("timestamp")) return false;
    uint64_t timestampMs = comando["timestamp"].as<uint64_t>();
    if (timestampMs < 1600000000000ULL) return false;
    uint32_t timestampSegundos = (uint32_t)(timestampMs / 1000ULL);
    // Empate também favorece o painel: evita que uma escrita do app que já
    // estava em trânsito vença a alteração manual feita no mesmo segundo.
    return timestampSegundos <= g_ultimaAcaoWebEpoch;
}

inline bool comandoFirebaseDevePiscarLed(const JsonDocument& comando) {
    if (comando.containsKey("ph_calibrate_point")) return true;
    if (!comando.containsKey("rele_id") || !comando.containsKey("estado_manual")) return false;

    // Configurações automáticas também carregam estado_manual como fallback,
    // mas não representam uma ação física de ligar/desligar.
    return !comando.containsKey("modo") || comando["modo"].as<int>() == MODE_MANUAL;
}

inline bool firebaseConfigurado() {
    if (strlen(FIREBASE_AUTH_TOKEN) >= 20) return true;
#if FIREBASE_COMPATIBILIDADE_SEM_TOKEN
    if (!s_firebaseAvisadoSemToken) {
        addLog("[Firebase] Modo de compatibilidade ativo (sem token); integração com app restaurada.");
        s_firebaseAvisadoSemToken = true;
    }
    return true;
#else
    if (!s_firebaseAvisadoSemToken) {
        addLog("[Firebase] Desativado: configure FIREBASE_AUTH_TOKEN.");
        s_firebaseAvisadoSemToken = true;
    }
    return false;
#endif
}

inline String firebaseUrl(const char* caminho) {
    String url = String(FIREBASE_BASE_URL) + caminho;
    if (strlen(FIREBASE_AUTH_TOKEN) > 0) url += "?auth=" + String(FIREBASE_AUTH_TOKEN);
    return url;
}

inline void configurarClienteFirebase(WiFiClientSecure& client) {
    client.setCACert(FIREBASE_ROOT_CA);
    client.setTimeout(1500);
}

inline bool firebasePronto() {
    String hora;
    return g_wifiConectado && !g_emModoAP && WiFi.status() == WL_CONNECTED &&
           firebaseConfigurado() && obterHoraAtual(hora);
}

inline void initFirebase() {
    if (firebaseConfigurado()) addLog("[Firebase] Sincronização com TLS validado iniciada.");
}

inline bool confirmarComandoFirebase(const String& url, const String& etag) {
    if (etag.length() == 0) return false;
    WiFiClientSecure client;
    configurarClienteFirebase(client);
    HTTPClient http;
    http.setTimeout(1500);
    if (!http.begin(client, url)) return false;
    http.addHeader("if-match", etag);
    http.addHeader("Content-Type", "application/json");
    int codigo = http.PUT("null");
    http.end();
    return codigo == 200;
}

inline bool enviarSnapshotFirebase() {
    DadosSensores d;
    EstadoReles r;
    ConfigSistema c;
    if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(30)) != pdTRUE) return false;
    d = g_dados;
    xSemaphoreGive(xMutexDados);
    if (xSemaphoreTake(xMutexReles, pdMS_TO_TICKS(30)) != pdTRUE) return false;
    r = g_reles;
    xSemaphoreGive(xMutexReles);
    if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(30)) != pdTRUE) return false;
    c = g_config;
    xSemaphoreGive(xMutexConfig);

    // PATCH preserva /comandos e as configurações gravadas pelo aplicativo.
    DynamicJsonDocument doc(3072);
    doc["temperatura"] = roundf(d.temperatura * 100) / 100.0f;
    doc["ph"] = roundf(d.ph * 100) / 100.0f;
    doc["phUltimoAdc"] = roundf(d.phUltimoAdc);
    doc["phAdc7"] = roundf(c.phAdc7);
    doc["phAdc4"] = roundf(c.phAdc4);
    doc["phAdc10"] = roundf(c.phAdc10);
    doc["phValido"] = d.phValido;
    doc["ds18b20Ok"] = d.ds18b20Ok;
    doc["potenciaTotalW"] = roundf(d.potenciaTotalW * 100) / 100.0f;
    doc["kwhTotal"] = roundf(d.kwhTotal * 1000) / 1000.0f;
    doc["tensaoRede"] = c.tensaoRede;
    doc["horaAtual"] = getHoraAtual();
    JsonArray reles = doc.createNestedArray("reles");
    for (int i = 0; i < 6; i++) {
        JsonObject rele = reles.createNestedObject();
        rele["id"] = i;
        rele["status"] = r.status[i];
        rele["modo"] = c.reles[i].modo;
        rele["correnteA"] = roundf(d.corrente[i] * 100) / 100.0f;
        rele["potenciaW"] = roundf(d.potenciaW[i] * 100) / 100.0f;
        rele["kwh"] = roundf(d.kwh[i] * 1000) / 1000.0f;
    }
    String payload;
    serializeJson(doc, payload);

    WiFiClientSecure client;
    configurarClienteFirebase(client);
    HTTPClient http;
    http.setTimeout(1500);
    if (!http.begin(client, firebaseUrl("/acquaguard.json"))) return false;
    http.addHeader("Content-Type", "application/json");
    // PATCH preserva /comandos e evita apagar atualizações concorrentes.
    int codigo = http.PATCH(payload);
    http.end();
    return codigo >= 200 && codigo < 300;
}

inline bool aplicarComandoFirebase(JsonDocument& comando) {
    bool mudou = false;
    if (comando.containsKey("tensao")) {
        float tensao = comando["tensao"].as<float>();
        if (numeroFinito(tensao) && tensao >= 80.0f && tensao <= 300.0f &&
            xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(50)) == pdTRUE) {
            g_config.tensaoRede = tensao;
            g_versaoConfig++;
            xSemaphoreGive(xMutexConfig);
            mudou = true;
        }
    }

    if (comando.containsKey("ph_calibrate_point")) {
        String ponto = comando["ph_calibrate_point"].as<String>();
        float adc = 0.0f;
        bool adcOk = ponto == "reset";
        if (!adcOk && xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(50)) == pdTRUE) {
            adc = g_dados.phUltimoAdc;
            xSemaphoreGive(xMutexDados);
            adcOk = numeroFinito(adc) && adc > 10.0f && adc < 4085.0f;
        }
        if (adcOk && xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(50)) == pdTRUE) {
            float p4 = ponto == "4" ? adc : g_config.phAdc4;
            float p7 = ponto == "7" ? adc : g_config.phAdc7;
            float p10 = ponto == "10" ? adc : g_config.phAdc10;
            if (ponto == "reset") { p4 = 1300.0f; p7 = 2048.0f; p10 = 2800.0f; }
            if ((ponto == "4" || ponto == "7" || ponto == "10" || ponto == "reset") &&
                fabs(p4 - p7) >= 30.0f && (ponto != "10" || fabs(p10 - p7) >= 30.0f)) {
                g_config.phAdc4 = p4;
                g_config.phAdc7 = p7;
                g_config.phAdc10 = p10;
                g_versaoConfig++;
                mudou = true;
            }
            xSemaphoreGive(xMutexConfig);
        }
    }

    if (comando.containsKey("reset_kwh")) {
        int id = comando["reset_kwh"].as<int>();
        if (id >= -1 && id < 6 && xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(80)) == pdTRUE) {
            if (id >= 0) g_dados.kwh[id] = 0.0;
            else for (int i = 0; i < 6; i++) g_dados.kwh[i] = 0.0;
            double total = 0.0;
            for (int i = 0; i < 6; i++) total += g_dados.kwh[i];
            g_dados.kwhTotal = total;
            xSemaphoreGive(xMutexDados);
            if (salvarKwhNvs()) mudou = true;
            else addLog("[Firebase] Falha ao persistir reset de kWh.");
        }
    }

    if (!comando.containsKey("rele_id")) return mudou;
    int id = comando["rele_id"].as<int>();
    if (id < 0 || id > 5 || xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) return mudou;

    ConfigRele proposto = g_config.reles[id];
    bool valido = true;
    bool acionarManual = false;
    bool estadoManual = false;
    if (comando.containsKey("nome")) {
        proposto.nome = comando["nome"].as<String>(); proposto.nome.trim();
        valido = proposto.nome.length() > 0 && proposto.nome.length() <= MAX_NOME_RELE_LENGTH;
    }
    if (valido && comando.containsKey("modo")) {
        int modo = comando["modo"].as<int>();
        valido = modo >= MODE_MANUAL && modo <= MODE_CO2;
        if (valido) proposto.modo = (uint8_t)modo;
    }
    if (valido && comando.containsKey("estado_manual")) {
        estadoManual = comando["estado_manual"].as<bool>();
        proposto.estado_manual = estadoManual;
        proposto.modo = MODE_MANUAL;
        acionarManual = true;
    }
    if (valido && comando.containsKey("horario_liga")) { proposto.horario_liga = comando["horario_liga"].as<String>(); valido = horarioValido(proposto.horario_liga); }
    if (valido && comando.containsKey("horario_desliga")) { proposto.horario_desliga = comando["horario_desliga"].as<String>(); valido = horarioValido(proposto.horario_desliga); }
    if (valido && comando.containsKey("tipo_termostato")) { int tipo = comando["tipo_termostato"].as<int>(); valido = tipo >= 0 && tipo <= 1; if (valido) proposto.tipo_termostato = (uint8_t)tipo; }
    if (valido && comando.containsKey("temp_min")) proposto.temp_min = comando["temp_min"].as<float>();
    if (valido && comando.containsKey("temp_max")) proposto.temp_max = comando["temp_max"].as<float>();
    if (valido && comando.containsKey("ph_min")) proposto.ph_min = comando["ph_min"].as<float>();
    if (valido && comando.containsKey("ph_max")) proposto.ph_max = comando["ph_max"].as<float>();
    if (valido && comando.containsKey("co2_usa_agenda")) proposto.co2_usa_agenda = comando["co2_usa_agenda"].as<bool>();
    valido = valido && numeroFinito(proposto.temp_min) && numeroFinito(proposto.temp_max) &&
             proposto.temp_min >= -10.0f && proposto.temp_max <= 80.0f && proposto.temp_min < proposto.temp_max &&
             numeroFinito(proposto.ph_min) && numeroFinito(proposto.ph_max) &&
             proposto.ph_min >= 0.0f && proposto.ph_max <= 14.0f && proposto.ph_min < proposto.ph_max;
    if (!valido) { xSemaphoreGive(xMutexConfig); addLog("[Firebase] Comando de relé inválido rejeitado."); return mudou; }

    if (acionarManual && xSemaphoreTake(xMutexReles, pdMS_TO_TICKS(80)) != pdTRUE) {
        xSemaphoreGive(xMutexConfig);
        return mudou;
    }
    g_config.reles[id] = proposto;
    g_versaoConfig++;
    if (acionarManual) {
        g_reles.status[id] = estadoManual;
        g_versaoReles++;
        digitalWrite(RELE_PINOS[id], estadoManual ? RELE_LIGADO : RELE_DESLIGADO);
        xSemaphoreGive(xMutexReles);
    }
    xSemaphoreGive(xMutexConfig);
    return true;
}

inline void processarFirebase() {
    if (!firebasePronto() || s_firebaseBusy) return;
    unsigned long agora = millis();

    if (agora - g_tUltimoCmdCheck >= INTERVALO_COMANDOS) {
        g_tUltimoCmdCheck = agora;
        s_firebaseBusy = true;
        WiFiClientSecure client;
        configurarClienteFirebase(client);
        HTTPClient http;
        http.setTimeout(1500);
        const char* cabecalhos[] = { "ETag" };
        String url = firebaseUrl("/acquaguard/comandos.json");
        if (http.begin(client, url)) {
            // O Firebase só devolve o ETag quando este cabeçalho é solicitado.
            // Sem ele o comando não era confirmado/removido e voltava a ser
            // aplicado a cada INTERVALO_COMANDOS.
            http.addHeader("X-Firebase-ETag", "true");
            http.collectHeaders(cabecalhos, 1);
            int codigo = http.GET();
            String etag = http.header("ETag");
            String resposta = codigo == 200 ? http.getString() : "";
            http.end();
            if (codigo == 200 && resposta != "null" && resposta.length() > 2) {
                DynamicJsonDocument comando(2048);
                DeserializationError erro = deserializeJson(comando, resposta);
                if (!erro) {
                    bool possuiTimestamp = comando.containsKey("timestamp");
                    if (comandoFirebaseAnteriorAoPainel(comando)) {
                        addLog("[Firebase] Comando anterior ao painel descartado.");
                        confirmarComandoFirebase(url, etag);
                    } else if (!possuiTimestamp && agora - g_tUltimaAlteracaoLocal < 5000UL) {
                        // Compatibilidade temporária com versões antigas do
                        // app que ainda não enviam timestamp.
                        addLog("[Firebase] Comando legado descartado após alteração local.");
                        confirmarComandoFirebase(url, etag);
                    } else {
                        bool mudou = aplicarComandoFirebase(comando);
                        if (mudou) {
                            if (comandoFirebaseDevePiscarLed(comando)) sinalizarComandoRecebido();
                            if (!salvarConfiguracoes()) addLog("[Firebase] Falha ao persistir comando; será reavaliado.");
                            else confirmarComandoFirebase(url, etag);
                        } else {
                            confirmarComandoFirebase(url, etag);
                        }
                    }
                } else {
                    addLog("[Firebase] Comando JSON inválido ignorado.");
                    confirmarComandoFirebase(url, etag);
                }
            }
        }
        s_firebaseBusy = false;
        return;
    }

    if (agora - g_tUltimoSync >= INTERVALO_SYNC) {
        g_tUltimoSync = agora;
        s_firebaseBusy = true;
        if (!enviarSnapshotFirebase()) addLog("[Firebase] Falha ao enviar telemetria.");
        s_firebaseBusy = false;
    }
}

#endif // FIREBASE_MANAGER_H
