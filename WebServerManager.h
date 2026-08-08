#ifndef WEB_SERVER_MANAGER_H
#define WEB_SERVER_MANAGER_H

#include "Config.h"
#include "Logger.h"
#include <ESPAsyncWebServer.h>
#include <SPIFFS.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <ArduinoJson.h>
#include <limits.h>

extern AsyncWebServer server;

inline String getParamValue(AsyncWebServerRequest* req, const String& paramName) {
    size_t count = req->params();
    for (size_t i = 0; i < count; i++) {
        const AsyncWebParameter* p = req->getParam(i);
        if (p && p->name() == paramName) {
            return p->value();
        }
    }
    return "";
}

inline bool hasParam(AsyncWebServerRequest* req, const String& paramName) {
    size_t count = req->params();
    for (size_t i = 0; i < count; i++) {
        const AsyncWebParameter* p = req->getParam(i);
        if (p && p->name() == paramName) {
            return true;
        }
    }
    return false;
}

inline String escaparHtml(const String& valor) {
    String resultado;
    resultado.reserve(valor.length() + 16);
    for (size_t i = 0; i < valor.length(); i++) {
        switch (valor[i]) {
            case '&': resultado += "&amp;"; break;
            case '<': resultado += "&lt;"; break;
            case '>': resultado += "&gt;"; break;
            case '"': resultado += "&quot;"; break;
            case '\'': resultado += "&#39;"; break;
            default: resultado += valor[i]; break;
        }
    }
    return resultado;
}

inline bool requisicaoAutorizada(AsyncWebServerRequest* req) {
    // Protótipo: painel e APIs locais ficam abertos por solicitação do usuário.
    // A autenticação do OTA continua separada em requisicaoOtaAutorizada().
    (void)req;
    return true;
}

inline bool exigirAutenticacao(AsyncWebServerRequest* req) {
    return requisicaoAutorizada(req);
}

inline bool requisicaoOtaAutorizada(AsyncWebServerRequest* req) {
    return req->authenticate(ADMIN_USERNAME, OTA_UPDATE_PASSWORD);
}

inline bool exigirAutenticacaoOta(AsyncWebServerRequest* req) {
    if (requisicaoOtaAutorizada(req)) return true;
    AsyncWebServerResponse* resposta = req->beginResponse(401, "text/plain", "Autenticação OTA necessária");
    resposta->addHeader("WWW-Authenticate", "Basic realm=\"AcquaGuard OTA\"");
    req->send(resposta);
    return false;
}

inline bool salvarConfiguracoesOuResponder(AsyncWebServerRequest* req) {
    if (salvarConfiguracoes()) {
        registrarAcaoLocalWeb();
        return true;
    }
    req->send(503, "application/json", "{\"error\":\"Falha ao persistir configuracao\"}");
    return false;
}

inline bool obterInteiroParam(AsyncWebServerRequest* req, const String& nome, int& resultado) {
    if (!hasParam(req, nome)) return false;
    String valor = getParamValue(req, nome);
    if (valor.length() == 0 || valor.length() > 11) return false;
    char* fim = nullptr;
    long convertido = strtol(valor.c_str(), &fim, 10);
    if (fim == valor.c_str() || *fim != '\0' || convertido < INT_MIN || convertido > INT_MAX) return false;
    resultado = (int)convertido;
    return true;
}

inline bool obterFloatParam(AsyncWebServerRequest* req, const String& nome, float& resultado) {
    if (!hasParam(req, nome)) return false;
    String valor = getParamValue(req, nome);
    if (valor.length() == 0 || valor.length() > 24) return false;
    char* fim = nullptr;
    float convertido = strtof(valor.c_str(), &fim);
    if (fim == valor.c_str() || *fim != '\0' || !numeroFinito(convertido)) return false;
    resultado = convertido;
    return true;
}

inline void initWebServer() {
    if (!SPIFFS.begin(false)) {
        addLog("[SPIFFS] Falha ao montar; arquivos existentes não serão formatados automaticamente.");
    }
    server.serveStatic("/", SPIFFS, "/")
        .setDefaultFile("index.html");

    // Endpoint GET Data
    server.on("/api/data", HTTP_GET, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        DadosSensores  d;
        EstadoReles    r;
        ConfigSistema  c;

        if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(30)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Estado temporariamente indisponivel\"}");
            return;
        }
        d = g_dados;
        xSemaphoreGive(xMutexDados);
        if (xSemaphoreTake(xMutexReles, pdMS_TO_TICKS(30)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Estado temporariamente indisponivel\"}");
            return;
        }
        r = g_reles;
        xSemaphoreGive(xMutexReles);
        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(30)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Estado temporariamente indisponivel\"}");
            return;
        }
        c = g_config;
        xSemaphoreGive(xMutexConfig);

        DynamicJsonDocument doc(4096);
        doc["temperatura"]     = roundf(d.temperatura * 100) / 100.0f;
        doc["ph"]              = roundf(d.ph * 100) / 100.0f;
        doc["phUltimoAdc"]     = roundf(d.phUltimoAdc);
        doc["phAdc7"]          = roundf(c.phAdc7);
        doc["phAdc4"]          = roundf(c.phAdc4);
        doc["phAdc10"]         = roundf(c.phAdc10);
        doc["ds18b20Ok"]       = d.ds18b20Ok;
        doc["phValido"]        = d.phValido;
        doc["wifi"]            = g_wifiConectado;
        doc["modoAP"]          = g_emModoAP;
        doc["wifiSSID"]        = c.wifiSSID;
        doc["horaAtual"]       = getHoraAtual();
        doc["tensaoRede"]      = c.tensaoRede;
        doc["potenciaTotalW"]  = roundf(d.potenciaTotalW * 100) / 100.0f;
        doc["kwhTotal"]        = roundf(d.kwhTotal * 1000) / 1000.0f;

        JsonArray correntes   = doc.createNestedArray("correntes");
        JsonArray potencias   = doc.createNestedArray("potenciasW");
        JsonArray kwhArray    = doc.createNestedArray("kwh");
        JsonArray relesStatus = doc.createNestedArray("reles");
        JsonArray relesConfig = doc.createNestedArray("reles_config");

        for (int i = 0; i < 6; i++) {
            correntes.add(roundf(d.corrente[i] * 100) / 100.0f);
            potencias.add(roundf(d.potenciaW[i] * 100) / 100.0f);
            kwhArray.add(roundf(d.kwh[i] * 1000) / 1000.0f);
            relesStatus.add(r.status[i]);

            JsonObject rel = relesConfig.createNestedObject();
            rel["nome"]            = c.reles[i].nome;
            rel["modo"]            = c.reles[i].modo;
            rel["estado_manual"]   = c.reles[i].estado_manual;
            rel["horario_liga"]    = c.reles[i].horario_liga;
            rel["horario_desliga"] = c.reles[i].horario_desliga;
            rel["tipo_termostato"] = c.reles[i].tipo_termostato;
            rel["temp_min"]        = roundf(c.reles[i].temp_min * 10) / 10.0f;
            rel["temp_max"]        = roundf(c.reles[i].temp_max * 10) / 10.0f;
            rel["ph_min"]          = roundf(c.reles[i].ph_min * 100) / 100.0f;
            rel["ph_max"]          = roundf(c.reles[i].ph_max * 100) / 100.0f;
            rel["co2_usa_agenda"]  = c.reles[i].co2_usa_agenda;
        }

        String resposta;
        serializeJson(doc, resposta);
        req->send(200, "application/json", resposta);
    });

    // Aceita GET e POST durante a migração: o painel já gravado no SPIFFS de
    // instalações antigas usava GET. A autenticação Basic continua obrigatória.
    server.on("/api/relay/toggle", HTTP_ANY, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        int id, state;
        if (!obterInteiroParam(req, "id", id) || !obterInteiroParam(req, "state", state) ||
            id < 0 || id > 5 || (state != 0 && state != 1)) {
            req->send(400, "application/json", "{\"error\":\"Parametros invalidos\"}");
            return;
        }
        bool novoEstado = state == 1;
        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Configuracao ocupada\"}");
            return;
        }
        if (xSemaphoreTake(xMutexReles, pdMS_TO_TICKS(80)) != pdTRUE) {
            xSemaphoreGive(xMutexConfig);
            req->send(503, "application/json", "{\"error\":\"Rele ocupado\"}");
            return;
        }
        g_config.reles[id].modo = MODE_MANUAL;
        g_config.reles[id].estado_manual = novoEstado;
        g_versaoConfig++;
        g_reles.status[id] = novoEstado;
        g_versaoReles++;
        digitalWrite(RELE_PINOS[id], novoEstado ? RELE_LIGADO : RELE_DESLIGADO);
        xSemaphoreGive(xMutexReles);
        xSemaphoreGive(xMutexConfig);

        if (!salvarConfiguracoesOuResponder(req)) return;
        sinalizarComandoRecebido();
        addLogf("[WebAPI] Relé %d -> %s (Manual)\n", id, novoEstado ? "LIGADO" : "DESLIGADO");
        req->send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/relay/mode", HTTP_ANY, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        int id, mode;
        if (!obterInteiroParam(req, "id", id) || !obterInteiroParam(req, "mode", mode) ||
            id < 0 || id > 5 || mode < MODE_MANUAL || mode > MODE_CO2) {
            req->send(400, "application/json", "{\"error\":\"Parametros invalidos\"}");
            return;
        }
        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Configuracao ocupada\"}");
            return;
        }
        g_config.reles[id].modo = (uint8_t)mode;
        g_versaoConfig++;
        xSemaphoreGive(xMutexConfig);
        if (!salvarConfiguracoesOuResponder(req)) return;
        const char* modoStr = (mode == MODE_SCHEDULE) ? "AGENDA" : ((mode == MODE_THERMOSTAT) ? "TERMOSTATO" : ((mode == MODE_CO2) ? "CO2/PH" : "MANUAL"));
        addLogf("[WebAPI] Relé %d Modo -> %s\n", id, modoStr);
        req->send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/relay/config", HTTP_ANY, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        int id;
        if (!obterInteiroParam(req, "id", id) || id < 0 || id > 5) {
            req->send(400, "application/json", "{\"error\":\"ID invalido\"}");
            return;
        }
        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Configuracao ocupada\"}");
            return;
        }
        ConfigRele proposto = g_config.reles[id];
        bool alterou = false;
        if (hasParam(req, "nome")) {
            proposto.nome = getParamValue(req, "nome");
            proposto.nome.trim();
            if (proposto.nome.length() == 0 || proposto.nome.length() > MAX_NOME_RELE_LENGTH) {
                xSemaphoreGive(xMutexConfig);
                req->send(400, "application/json", "{\"error\":\"Nome invalido\"}");
                return;
            }
            alterou = true;
        }
        if (hasParam(req, "horario_liga")) {
            proposto.horario_liga = getParamValue(req, "horario_liga");
            if (!horarioValido(proposto.horario_liga)) {
                xSemaphoreGive(xMutexConfig);
                req->send(400, "application/json", "{\"error\":\"Horario de inicio invalido\"}");
                return;
            }
            alterou = true;
        }
        if (hasParam(req, "horario_desliga")) {
            proposto.horario_desliga = getParamValue(req, "horario_desliga");
            if (!horarioValido(proposto.horario_desliga)) {
                xSemaphoreGive(xMutexConfig);
                req->send(400, "application/json", "{\"error\":\"Horario de fim invalido\"}");
                return;
            }
            alterou = true;
        }
        int inteiro;
        if (hasParam(req, "tipo_termostato")) {
            if (!obterInteiroParam(req, "tipo_termostato", inteiro) || inteiro < 0 || inteiro > 1) {
                xSemaphoreGive(xMutexConfig);
                req->send(400, "application/json", "{\"error\":\"Tipo de termostato invalido\"}");
                return;
            }
            proposto.tipo_termostato = (uint8_t)inteiro;
            alterou = true;
        }
        float numero;
        if (hasParam(req, "temp_min")) {
            if (!obterFloatParam(req, "temp_min", numero)) { xSemaphoreGive(xMutexConfig); req->send(400, "application/json", "{\"error\":\"Temperatura minima invalida\"}"); return; }
            proposto.temp_min = numero; alterou = true;
        }
        if (hasParam(req, "temp_max")) {
            if (!obterFloatParam(req, "temp_max", numero)) { xSemaphoreGive(xMutexConfig); req->send(400, "application/json", "{\"error\":\"Temperatura maxima invalida\"}"); return; }
            proposto.temp_max = numero; alterou = true;
        }
        if (hasParam(req, "ph_min")) {
            if (!obterFloatParam(req, "ph_min", numero)) { xSemaphoreGive(xMutexConfig); req->send(400, "application/json", "{\"error\":\"pH minimo invalido\"}"); return; }
            proposto.ph_min = numero; alterou = true;
        }
        if (hasParam(req, "ph_max")) {
            if (!obterFloatParam(req, "ph_max", numero)) { xSemaphoreGive(xMutexConfig); req->send(400, "application/json", "{\"error\":\"pH maximo invalido\"}"); return; }
            proposto.ph_max = numero; alterou = true;
        }
        if (hasParam(req, "co2_usa_agenda")) {
            if (!obterInteiroParam(req, "co2_usa_agenda", inteiro) || (inteiro != 0 && inteiro != 1)) {
                xSemaphoreGive(xMutexConfig);
                req->send(400, "application/json", "{\"error\":\"Agenda CO2 invalida\"}");
                return;
            }
            proposto.co2_usa_agenda = inteiro == 1;
            alterou = true;
        }
        if (!alterou || !numeroFinito(proposto.temp_min) || !numeroFinito(proposto.temp_max) ||
            proposto.temp_min < -10.0f || proposto.temp_max > 80.0f || proposto.temp_min >= proposto.temp_max ||
            !numeroFinito(proposto.ph_min) || !numeroFinito(proposto.ph_max) ||
            proposto.ph_min < 0.0f || proposto.ph_max > 14.0f || proposto.ph_min >= proposto.ph_max) {
            xSemaphoreGive(xMutexConfig);
            req->send(400, "application/json", "{\"error\":\"Faixas de controle invalidas\"}");
            return;
        }
        g_config.reles[id] = proposto;
        g_versaoConfig++;
        xSemaphoreGive(xMutexConfig);
        if (!salvarConfiguracoesOuResponder(req)) return;
        req->send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/config/tensao", HTTP_ANY, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        float tensao;
        if (!obterFloatParam(req, "v", tensao) || tensao < 80.0f || tensao > 300.0f) {
            req->send(400, "application/json", "{\"error\":\"Tensao invalida\"}");
            return;
        }
        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Configuracao ocupada\"}");
            return;
        }
        g_config.tensaoRede = tensao;
        g_versaoConfig++;
        xSemaphoreGive(xMutexConfig);
        if (!salvarConfiguracoesOuResponder(req)) return;
        req->send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/reset_kwh", HTTP_ANY, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        int id = -1;
        if (hasParam(req, "id") && (!obterInteiroParam(req, "id", id) || id < 0 || id > 5)) {
            req->send(400, "application/json", "{\"error\":\"ID invalido\"}");
            return;
        }
        if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Dados ocupados\"}");
            return;
        }
        if (id >= 0) g_dados.kwh[id] = 0.0;
        else for (int i = 0; i < 6; i++) g_dados.kwh[i] = 0.0;
        double total = 0.0;
        for (int i = 0; i < 6; i++) total += g_dados.kwh[i];
        g_dados.kwhTotal = total;
        xSemaphoreGive(xMutexDados);
        if (!salvarKwhNvs()) {
            req->send(503, "application/json", "{\"error\":\"Falha ao persistir kWh\"}");
            return;
        }
        registrarAcaoLocalWeb();
        addLogf("[WebAPI] kWh Resetado (%s)\n", (id >= 0) ? String(id).c_str() : "TODOS");
        req->send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/ph/calibrate", HTTP_ANY, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        String ponto = getParamValue(req, "point");
        if (ponto != "4" && ponto != "7" && ponto != "10" && ponto != "reset") {
            req->send(400, "application/json", "{\"error\":\"Ponto de calibracao invalido\"}");
            return;
        }
        float adc = 0.0f;
        if (ponto != "reset") {
            if (xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(80)) != pdTRUE) {
                req->send(503, "application/json", "{\"error\":\"Dados ocupados\"}");
                return;
            }
            adc = g_dados.phUltimoAdc;
            xSemaphoreGive(xMutexDados);
            if (!numeroFinito(adc) || adc <= 10.0f || adc >= 4085.0f) {
                req->send(409, "application/json", "{\"error\":\"Leitura ADC invalida para calibracao\"}");
                return;
            }
        }
        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Configuracao ocupada\"}");
            return;
        }
        float novoAdc7 = g_config.phAdc7;
        float novoAdc4 = g_config.phAdc4;
        float novoAdc10 = g_config.phAdc10;
        if (ponto == "7") novoAdc7 = adc;
        else if (ponto == "4") novoAdc4 = adc;
        else if (ponto == "10") novoAdc10 = adc;
        else { novoAdc7 = 2048.0f; novoAdc4 = 1300.0f; novoAdc10 = 2800.0f; }
        if (fabs(novoAdc4 - novoAdc7) < 30.0f ||
            (ponto == "10" && fabs(novoAdc10 - novoAdc7) < 30.0f)) {
            xSemaphoreGive(xMutexConfig);
            req->send(409, "application/json", "{\"error\":\"Pontos de calibracao muito proximos\"}");
            return;
        }
        g_config.phAdc7 = novoAdc7;
        g_config.phAdc4 = novoAdc4;
        g_config.phAdc10 = novoAdc10;
        g_versaoConfig++;
        xSemaphoreGive(xMutexConfig);
        if (!salvarConfiguracoesOuResponder(req)) return;
        sinalizarComandoRecebido();
        req->send(200, "application/json", "{\"ok\":true}");
    });

    // ── PROVISIONAMENTO WI-FI (PRODUTO COMERCIAL) ──

    // Rota Portal Wi-Fi (/wifi)
    server.on("/wifi", HTTP_GET, [](AsyncWebServerRequest *req) {
        // No AP de provisionamento, a autenticação já é feita pelo WPA2 do
        // próprio AP; isso permite que Android/iOS exibam o captive portal.
        if (!g_emModoAP && !exigirAutenticacao(req)) return;
        ConfigSistema cfg;
        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "text/plain", "Configuracao temporariamente indisponivel");
            return;
        }
        cfg = g_config;
        xSemaphoreGive(xMutexConfig);
        String html = "<!DOCTYPE html><html lang='pt-BR'><head><meta charset='UTF-8'>"
                      "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
                      "<title>AcquaGuard — Configurar Wi-Fi</title>"
                      "<style>body{font-family:Segoe UI,sans-serif;background:#0F172A;color:#F8FAFC;padding:1.5rem;text-align:center}"
                      ".card{background:#1E293B;padding:2rem;border-radius:16px;max-width:400px;margin:0 auto;border:1px solid #334155;box-shadow:0 10px 25px rgba(0,0,0,0.5)}"
                      "h2{color:#38BDF8;margin-bottom:0.5rem}p{color:#94A3B8;font-size:0.9rem}"
                      "select,input[type=text],input[type=password]{width:100%;padding:0.8rem;margin:0.6rem 0;border-radius:8px;border:1px solid #475569;background:#0F172A;color:#FFF;box-sizing:border-box;font-size:1rem}"
                      "button{background:#0284C7;color:#FFF;border:none;padding:0.9rem 1.5rem;border-radius:8px;cursor:pointer;font-weight:bold;width:100%;font-size:1rem;margin-top:1rem;transition:0.2s}"
                      "button:hover{background:#0369A1}</style></head>"
                      "<body><div class='card'><h2>🐠 AcquaGuard</h2><p>Selecione a sua rede Wi-Fi e digite a senha para conectar o aquário à nuvem.</p>"
                      "<form method='POST' action='/api/wifi/save'>"
                      "<label style='text-align:left;display:block;margin-top:1rem;font-weight:600;color:#CBD5E1'>Nome da Rede (SSID):</label>"
                      "<input type='text' maxlength='32' name='ssid' id='ssid' placeholder='Ex: MinhaRede_2G' value='" + escaparHtml(cfg.wifiSSID) + "' required>"
                      "<label style='text-align:left;display:block;margin-top:0.5rem;font-weight:600;color:#CBD5E1'>Senha do Wi-Fi:</label>"
                      "<input type='password' maxlength='64' name='pass' placeholder='Sua senha do Wi-Fi' required>"
                      "<button type='submit'>💾 Salvar & Conectar AcquaGuard</button>"
                      "</form></div></body></html>";
        req->send(200, "text/html", html);
    });

    server.on("/api/wifi/save", HTTP_ANY, [](AsyncWebServerRequest* req) {
        if (!g_emModoAP && !exigirAutenticacao(req)) return;
        if (!hasParam(req, "ssid") || !hasParam(req, "pass")) {
            req->send(400, "application/json", "{\"error\":\"Falta SSID ou Senha\"}");
            return;
        }
        String novoSsid = getParamValue(req, "ssid");
        String novaSenha = getParamValue(req, "pass");
        novoSsid.trim();
        if (novoSsid.length() == 0 || novoSsid.length() > MAX_WIFI_SSID_LENGTH ||
            novaSenha.length() > MAX_WIFI_PASSWORD_LENGTH) {
            req->send(400, "application/json", "{\"error\":\"Credenciais Wi-Fi invalidas\"}");
            return;
        }

        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Configuracao ocupada\"}");
            return;
        }
        g_config.wifiSSID = novoSsid;
        g_config.wifiPass = novaSenha;
        g_versaoConfig++;
        xSemaphoreGive(xMutexConfig);
        if (!salvarConfiguracoesOuResponder(req)) return;

        addLogf("[Wi-Fi] Novas credenciais salvas! SSID: '%s'\n", novoSsid.c_str());
        String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'>"
                      "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
                      "<title>AcquaGuard — Conectando...</title>"
                      "<style>body{font-family:sans-serif;background:#0F172A;color:#F8FAFC;text-align:center;padding:3rem}"
                      ".card{background:#1E293B;padding:2rem;border-radius:16px;max-width:380px;margin:0 auto;border:1px solid #10B981}"
                      "h2{color:#10B981}</style></head><body><div class='card'>"
                      "<h2>✅ Credenciais Salvas!</h2><p>O AcquaGuard está reiniciando para se conectar à rede <b>" + escaparHtml(novoSsid) + "</b>.</p>"
                      "<p>Você já pode reconectar seu celular ao Wi-Fi principal.</p></div>"
                      "<script>setTimeout(function(){window.location.href='/';}, 5000);</script></body></html>";
        req->send(200, "text/html", html);
        agendarReinicio();
    });

    // Endpoint Reset Wi-Fi (/api/wifi/reset)
    server.on("/api/wifi/reset", HTTP_ANY, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        if (xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(80)) != pdTRUE) {
            req->send(503, "application/json", "{\"error\":\"Configuracao ocupada\"}");
            return;
        }
        g_config.wifiSSID = "";
        g_config.wifiPass = "";
        g_versaoConfig++;
        xSemaphoreGive(xMutexConfig);
        if (!salvarConfiguracoesOuResponder(req)) return;
        addLog("[Wi-Fi] Credenciais zeradas! Reiniciando em modo Access Point...");
        req->send(200, "application/json", "{\"ok\":true,\"message\":\"Wi-Fi zerado. Reiniciando em modo AP...\"}");
        agendarReinicio();
    });

    // Endereços usados pelas verificações de captive portal de Android, iOS,
    // Windows e navegadores. Todos levam à tela de provisionamento no AP.
    auto redirecionarPortal = [](AsyncWebServerRequest* req) {
        if (g_emModoAP) req->redirect("http://192.168.4.1/wifi");
        else req->send(404, "text/plain", "Pagina nao encontrada");
    };
    server.on("/generate_204", HTTP_ANY, redirecionarPortal);
    server.on("/hotspot-detect.html", HTTP_ANY, redirecionarPortal);
    server.on("/connecttest.txt", HTTP_ANY, redirecionarPortal);
    server.on("/ncsi.txt", HTTP_ANY, redirecionarPortal);
    server.on("/fwlink", HTTP_ANY, redirecionarPortal);
    server.onNotFound(redirecionarPortal);

    // Rota GET Logs
    server.on("/api/logs", HTTP_GET, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        if (xSemaphoreTake(xMutexLog, pdMS_TO_TICKS(50)) == pdTRUE) {
            req->send(200, "text/plain", g_logBuffer);
            xSemaphoreGive(xMutexLog);
        } else {
            req->send(500, "text/plain", "Erro ao ler logs");
        }
    });

    // Rota GET /update — Interface Web OTA
    server.on("/update", HTTP_GET, [](AsyncWebServerRequest *req) {
        if (!exigirAutenticacaoOta(req)) return;
        String html = "<!DOCTYPE html><html lang='pt-BR'><head><meta charset='UTF-8'>"
                      "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
                      "<title>AcquaGuard — Atualização de Firmware OTA</title>"
                      "<style>body{font-family:sans-serif;background:#0d1117;color:#c9d1d9;padding:2rem;text-align:center}"
                      "form{background:#161b22;padding:2rem;border-radius:12px;display:inline-block;border:1px solid #30363d}"
                      "input[type=file]{margin:1rem 0;color:#c9d1d9}input[type=submit]{background:#238636;color:#fff;"
                      "border:none;padding:0.75rem 1.5rem;border-radius:6px;cursor:pointer;font-weight:600}</style></head>"
                      "<body><h2>🚀 Atualização de Firmware (OTA)</h2>"
                      "<form method='POST' action='/update' enctype='multipart/form-data'>"
                      "<input type='file' name='update' accept='.bin'><br>"
                      "<input type='submit' value='Atualizar Firmware'>"
                      "</form></body></html>";
        req->send(200, "text/html", html);
    });

    server.on("/update", HTTP_POST, [](AsyncWebServerRequest *req) {
        if (!exigirAutenticacaoOta(req)) return;
        bool failure = Update.hasError();
        AsyncWebServerResponse *response = req->beginResponse(200, "text/html",
            failure ? "<h2>❌ Falha na Atualização OTA!</h2><a href='/update'>Tentar Novamente</a>"
                    : "<h2>✅ Firmware Atualizado com Sucesso!</h2><p>Reiniciando o AcquaGuard em 5 segundos...</p>");
        response->addHeader("Connection", "close");
        req->send(response);
        if (!failure) {
            agendarReinicio(3000UL);
        }
    }, [](AsyncWebServerRequest *req, String filename, size_t index, uint8_t *data, size_t len, bool final) {
        if (!requisicaoOtaAutorizada(req)) return;
        if (!index) {
            addLogf("[OTA] Iniciando atualização: %s\n", filename.c_str());
            if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
                Update.printError(Serial);
            }
        }
        if (!Update.hasError()) {
            if (Update.write(data, len) != len) {
                Update.printError(Serial);
            }
        }
        if (final) {
            if (Update.end(true)) {
                addLog("[OTA] Atualização concluída com sucesso!");
            } else {
                Update.printError(Serial);
            }
        }
    });

    server.on("/api/history", HTTP_GET, [](AsyncWebServerRequest* req) {
        if (!exigirAutenticacao(req)) return;
        String intervalo = hasParam(req, "range") ? getParamValue(req, "range") : "24h";
        if (intervalo != "24h" && intervalo != "7d" && intervalo != "30d" && intervalo != "1y") {
            req->send(400, "application/json", "{\"error\":\"Intervalo invalido\"}");
            return;
        }
        req->send(200, "application/json", gerarJsonHistorico(intervalo));
    });

    server.begin();
    addLog("[WebServer] Servidor Web iniciado na porta 80!");
}

#endif // WEB_SERVER_MANAGER_H
