#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <math.h>
#include <time.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Crie secrets.h a partir de secrets.example.h antes de compilar."
#endif

#ifndef ACQUAGUARD_SECRETS_CONFIGURED
#error "secrets.h inválido: defina ACQUAGUARD_SECRETS_CONFIGURED."
#endif

// ═══════════════════════════════════════════════════════════════════
//  1. LIMITES E CONFIGURAÇÕES NÃO SECRETAS
// ═══════════════════════════════════════════════════════════════════
#define ADMIN_PASSWORD_LENGTH   16
#define MAX_WIFI_SSID_LENGTH    32
#define MAX_WIFI_PASSWORD_LENGTH 64
#define MAX_NOME_RELE_LENGTH    32

#define NTP_SERVER          "a.st1.ntp.br"
#define GMT_OFFSET_SEC      -10800
#define DAYLIGHT_OFFSET_SEC 0

// ═══════════════════════════════════════════════════════════════════
//  2. MAPEAMENTO DE PINOS DA PLACA ESP32
// ═══════════════════════════════════════════════════════════════════
#define LED_AZUL        14
#define LED_VERMELHO    22
#define LED_VERDE       23
#define LED_AMARELO     2

#define PINO_DS18B20    4
#define PINO_ANALOG_PH  33  // Temporariamente no GPIO 33 (ADC1 - imune ao WiFi)

#define PINO_ACS_CH1    36
#define PINO_ACS_CH2    39
#define PINO_ACS_CH3    34
#define PINO_ACS_CH4    35
#define PINO_ACS_CH5    32
// GPIO 25 pertence ao ADC2 e não pode medir com Wi-Fi ativo. O sexto canal
// fica explicitamente indisponível até ser ligado a um pino ADC1 válido.
#define PINO_ACS_CH6    255

const uint8_t ACS_PINOS[6] = {
    PINO_ACS_CH1, PINO_ACS_CH2, PINO_ACS_CH3,
    PINO_ACS_CH4, PINO_ACS_CH5, PINO_ACS_CH6
};

#define RELE_LIGADO     LOW
#define RELE_DESLIGADO  HIGH

const uint8_t RELE_PINOS[6] = {16, 17, 5, 18, 19, 21};

// ═══════════════════════════════════════════════════════════════════
//  3. TIMINGS E INTERVALOS
// ═══════════════════════════════════════════════════════════════════
#define INTERVALO_TEMP             15000UL  // Leitura Temperatura: 15s
#define INTERVALO_PH               3000UL   // Leitura pH: 3s
#define INTERVALO_CORRENTE         2000UL   // Leitura Corrente/Potência: 2s
#define INTERVALO_HEARTBEAT        1000UL   // Pisca LED Verde: 1s
#define INTERVALO_SALVA_KWH        60000UL  // Salva kWh na NVS a cada 1 min
#define INTERVALO_WIFI_CHECK       5000UL   // Checa reconexão Wi-Fi a cada 5s
#define DS18B20_CONVERSAO_MS       750UL    // Tempo de conversão DS18B20 12-bit
#define DURACAO_PULSO_LED_COMANDO  180UL    // Flash vermelho ao aceitar comando

// ═══════════════════════════════════════════════════════════════════
//  4. MODOS E ESTRUTURAS DE DADOS
// ═══════════════════════════════════════════════════════════════════
#define MODE_MANUAL        0
#define MODE_SCHEDULE      1
#define MODE_THERMOSTAT    2
#define MODE_CO2           3

struct DadosSensores {
    float  temperatura    = 0.0f;
    float  ph             = 7.0f;
    float  phUltimoAdc    = 2048.0f;
    float  corrente[6]    = {0};
    float  potenciaW[6]   = {0};
    double kwh[6]         = {0};
    float  potenciaTotalW = 0.0f;
    double kwhTotal       = 0.0;
    // Nenhuma leitura é confiável antes do primeiro ciclo completo de sensor.
    bool   ds18b20Ok      = false;
    bool   phValido       = false;
};

struct ConfigRele {
    String  nome              = "Tomada";
    uint8_t modo              = MODE_MANUAL;
    bool    estado_manual     = false;
    String  horario_liga      = "08:00";
    String  horario_desliga   = "17:00";
    
    // Configurações do Termostato (Temperatura)
    uint8_t tipo_termostato   = 0;     // 0 = Aquecedor, 1 = Resfriador / Ventoinha
    float   temp_min          = 24.5f; // Temp Mínima
    float   temp_max          = 26.0f; // Temp Máxima

    // Configurações do Controlador de CO2 / pH
    float   ph_min            = 6.4f;  // pH Mínimo de Segurança
    float   ph_max            = 6.8f;  // pH Máximo para Injeção
    bool    co2_usa_agenda    = true;  // Respeita horário de injeção agendado
};

struct ConfigSistema {
    String     wifiSSID    = WIFI_SSID_DEFAULT;
    String     wifiPass    = WIFI_PASSWORD_DEFAULT;
    // Senha fixa do AP de provisionamento e da Web UI.
    String     senhaAdmin  = ADMIN_DEFAULT_PASSWORD;
    float      tensaoRede  = 127.0f;  // 110V, 127V ou 220V
    float      phAdc7      = 2048.0f; // ADC calibrado para pH 7.00
    float      phAdc4      = 1300.0f; // ADC calibrado para pH 4.00
    float      phAdc10     = 2800.0f; // ADC calibrado para pH 10.00
    ConfigRele reles[6];
};

struct EstadoReles {
    bool status[6] = {false, false, false, false, false, false};
};

// ═══════════════════════════════════════════════════════════════════
//  5. VARIÁVEIS GLOBAIS, MUTEXES E PERSISTÊNCIA NVS
// ═══════════════════════════════════════════════════════════════════
extern DadosSensores   g_dados;
extern ConfigSistema   g_config;
extern EstadoReles     g_reles;

extern SemaphoreHandle_t xMutexDados;
extern SemaphoreHandle_t xMutexConfig;
extern SemaphoreHandle_t xMutexReles;
extern SemaphoreHandle_t xMutexLog;
extern SemaphoreHandle_t xMutexPrefs;
extern SemaphoreHandle_t xMutexFs;

extern volatile uint32_t g_versaoConfig;
extern volatile uint32_t g_versaoReles;

extern volatile bool g_wifiConectado;
extern volatile bool g_emModoAP;
extern volatile unsigned long g_tUltimaAlteracaoLocal;
extern volatile unsigned long g_tLedComandoAte;
extern volatile bool g_erroSistema;
// Epoch (segundos) da última ação oriunda do painel web. 32 bits são
// atômicos no ESP32 e permitem ordenar comandos vindos do aplicativo.
extern volatile uint32_t g_ultimaAcaoWebEpoch;
extern volatile bool g_reinicioPendente;
extern volatile unsigned long g_tReinicioAgendado;

extern Preferences prefs;

inline void agendarReinicio(unsigned long atrasoMs = 2000UL) {
    g_tReinicioAgendado = millis() + atrasoMs;
    g_reinicioPendente = true;
}

inline void registrarAcaoLocalWeb() {
    g_tUltimaAlteracaoLocal = millis();
    time_t agora = time(NULL);
    g_ultimaAcaoWebEpoch = agora >= 1600000000L ? (uint32_t)agora : 0;
}

inline void sinalizarComandoRecebido() {
    // Apenas agenda o pulso; a task de I/O controla o pino sem bloquear as
    // rotas web, a leitura de sensores ou o processamento do Firebase.
    g_tLedComandoAte = millis() + DURACAO_PULSO_LED_COMANDO;
}

inline bool horarioValido(const String& horario) {
    if (horario.length() != 5 || horario[2] != ':') return false;
    if (horario[0] < '0' || horario[0] > '2' || horario[1] < '0' || horario[1] > '9' ||
        horario[3] < '0' || horario[3] > '5' || horario[4] < '0' || horario[4] > '9') return false;
    int horas = (horario[0] - '0') * 10 + (horario[1] - '0');
    return horas <= 23;
}

inline bool horarioAtivo(const String& liga, const String& desliga, const String& agora) {
    if (!horarioValido(liga) || !horarioValido(desliga) || !horarioValido(agora)) return false;
    if (liga == desliga) return false;

    int minAgora   = agora.substring(0, 2).toInt()   * 60 + agora.substring(3).toInt();
    int minLiga    = liga.substring(0, 2).toInt()    * 60 + liga.substring(3).toInt();
    int minDesliga = desliga.substring(0, 2).toInt() * 60 + desliga.substring(3).toInt();

    if (minLiga < minDesliga) {
        return (minAgora >= minLiga && minAgora < minDesliga);
    } else {
        return (minAgora >= minLiga || minAgora < minDesliga);
    }
}

inline bool numeroFinito(float valor) {
    return isfinite(valor);
}

inline String gerarSenhaAdmin() {
    static const char alfabeto[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
    String senha;
    senha.reserve(ADMIN_PASSWORD_LENGTH);
    for (uint8_t i = 0; i < ADMIN_PASSWORD_LENGTH; i++) {
        senha += alfabeto[esp_random() % (sizeof(alfabeto) - 1)];
    }
    return senha;
}

inline void sanitizarConfigRele(ConfigRele& rele, int indice) {
    rele.nome.trim();
    if (rele.nome.length() == 0) rele.nome = "Tomada " + String(indice + 1);
    if (rele.nome.length() > MAX_NOME_RELE_LENGTH) rele.nome.remove(MAX_NOME_RELE_LENGTH);
    if (rele.modo > MODE_CO2) rele.modo = MODE_MANUAL;
    if (rele.tipo_termostato > 1) rele.tipo_termostato = 0;
    if (!horarioValido(rele.horario_liga)) rele.horario_liga = "08:00";
    if (!horarioValido(rele.horario_desliga)) rele.horario_desliga = "17:00";

    if (!numeroFinito(rele.temp_min) || !numeroFinito(rele.temp_max) ||
        rele.temp_min < -10.0f || rele.temp_max > 80.0f || rele.temp_min >= rele.temp_max) {
        rele.temp_min = 24.5f;
        rele.temp_max = 26.0f;
    }
    if (!numeroFinito(rele.ph_min) || !numeroFinito(rele.ph_max) ||
        rele.ph_min < 0.0f || rele.ph_max > 14.0f || rele.ph_min >= rele.ph_max) {
        rele.ph_min = 6.4f;
        rele.ph_max = 6.8f;
    }
}

// Função para inicializar as preferências e carregar dados
inline void carregarConfiguracoes() {
    if (!prefs.begin("acquaguard", true)) {
        // Mesmo com a NVS indisponível, nunca exponha AP/Web/OTA sem senha.
        g_config.senhaAdmin = ADMIN_DEFAULT_PASSWORD;
        return;
    }
    
    g_config.wifiSSID   = prefs.getString("wifi_ssid", WIFI_SSID_DEFAULT);
    g_config.wifiPass   = prefs.getString("wifi_pass", WIFI_PASSWORD_DEFAULT);
    g_config.senhaAdmin = prefs.getString("admin_pwd", "");
    g_config.tensaoRede = prefs.getFloat("tensao", 127.0f);
    g_config.phAdc7     = prefs.getFloat("ph_adc7", 2048.0f);
    g_config.phAdc4     = prefs.getFloat("ph_adc4", 1300.0f);
    g_config.phAdc10    = prefs.getFloat("ph_adc10", 2800.0f);
    
    for (int i = 0; i < 6; i++) {
        String keyModo    = "m_" + String(i);
        String keyEst     = "e_" + String(i);
        String keyLiga    = "l_" + String(i);
        String keyDesl    = "d_" + String(i);
        String keyNome    = "n_" + String(i);
        String keyKwh     = "k_" + String(i);
        String keyTt      = "tt_" + String(i);
        String keyTmin    = "tmin_" + String(i);
        String keyTmax    = "tmax_" + String(i);
        String keyPmin    = "pmin_" + String(i);
        String keyPmax    = "pmax_" + String(i);
        String keyC2a     = "c2a_" + String(i);

        g_config.reles[i].modo            = (uint8_t)prefs.getInt(keyModo.c_str(), MODE_MANUAL);
        g_config.reles[i].estado_manual   = prefs.getBool(keyEst.c_str(), false);
        g_config.reles[i].horario_liga    = prefs.getString(keyLiga.c_str(), "08:00");
        g_config.reles[i].horario_desliga = prefs.getString(keyDesl.c_str(), "17:00");
        g_config.reles[i].nome            = prefs.getString(keyNome.c_str(), "Tomada " + String(i + 1));
        g_config.reles[i].tipo_termostato = (uint8_t)prefs.getInt(keyTt.c_str(), 0);
        g_config.reles[i].temp_min        = prefs.getFloat(keyTmin.c_str(), 24.5f);
        g_config.reles[i].temp_max        = prefs.getFloat(keyTmax.c_str(), 26.0f);
        g_config.reles[i].ph_min          = prefs.getFloat(keyPmin.c_str(), 6.4f);
        g_config.reles[i].ph_max          = prefs.getFloat(keyPmax.c_str(), 6.8f);
        g_config.reles[i].co2_usa_agenda  = prefs.getBool(keyC2a.c_str(), true);
        
        g_dados.kwh[i] = prefs.getDouble(keyKwh.c_str(), 0.0);
    }
    
    prefs.end();

    g_config.wifiSSID.trim();
    if (g_config.wifiSSID.length() > MAX_WIFI_SSID_LENGTH) g_config.wifiSSID = "";
    if (g_config.wifiPass.length() > MAX_WIFI_PASSWORD_LENGTH) g_config.wifiPass = "";
    if (!numeroFinito(g_config.tensaoRede) || g_config.tensaoRede < 80.0f || g_config.tensaoRede > 300.0f) g_config.tensaoRede = 127.0f;
    if (!numeroFinito(g_config.phAdc7) || !numeroFinito(g_config.phAdc4) ||
        g_config.phAdc7 < 10.0f || g_config.phAdc7 > 4085.0f ||
        g_config.phAdc4 < 10.0f || g_config.phAdc4 > 4085.0f || fabs(g_config.phAdc7 - g_config.phAdc4) < 30.0f) {
        g_config.phAdc7 = 2048.0f;
        g_config.phAdc4 = 1300.0f;
        g_config.phAdc10 = 2800.0f;
    }
    if (!numeroFinito(g_config.phAdc10) || g_config.phAdc10 < 10.0f || g_config.phAdc10 > 4085.0f) g_config.phAdc10 = 2800.0f;
    for (int i = 0; i < 6; i++) sanitizarConfigRele(g_config.reles[i], i);

    // Migra instalações já provisionadas para a senha padrão solicitada.
    if (g_config.senhaAdmin != ADMIN_DEFAULT_PASSWORD) {
        g_config.senhaAdmin = ADMIN_DEFAULT_PASSWORD;
        if (prefs.begin("acquaguard", false)) {
            prefs.putString("admin_pwd", g_config.senhaAdmin);
            prefs.end();
        }
    }
    
    double total = 0.0;
    for (int i = 0; i < 6; i++) total += g_dados.kwh[i];
    g_dados.kwhTotal = total;
}

inline bool salvarConfiguracoes() {
    ConfigSistema cfg;
    if (xMutexConfig == NULL || xMutexPrefs == NULL ||
        xSemaphoreTake(xMutexConfig, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    cfg = g_config;
    xSemaphoreGive(xMutexConfig);

    if (xSemaphoreTake(xMutexPrefs, pdMS_TO_TICKS(250)) != pdTRUE) return false;
    if (!prefs.begin("acquaguard", false)) {
        xSemaphoreGive(xMutexPrefs);
        return false;
    }
    
    prefs.putString("wifi_ssid", cfg.wifiSSID);
    prefs.putString("wifi_pass", cfg.wifiPass);
    prefs.putString("admin_pwd", cfg.senhaAdmin);
    prefs.putFloat("tensao", cfg.tensaoRede);
    prefs.putFloat("ph_adc7", cfg.phAdc7);
    prefs.putFloat("ph_adc4", cfg.phAdc4);
    prefs.putFloat("ph_adc10", cfg.phAdc10);
    
    for (int i = 0; i < 6; i++) {
        String keyModo = "m_" + String(i);
        String keyEst  = "e_" + String(i);
        String keyLiga = "l_" + String(i);
        String keyDesl = "d_" + String(i);
        String keyNome = "n_" + String(i);
        String keyTt   = "tt_" + String(i);
        String keyTmin = "tmin_" + String(i);
        String keyTmax = "tmax_" + String(i);
        String keyPmin = "pmin_" + String(i);
        String keyPmax = "pmax_" + String(i);
        String keyC2a  = "c2a_" + String(i);

        prefs.putInt(keyModo.c_str(), (int)cfg.reles[i].modo);
        prefs.putBool(keyEst.c_str(), cfg.reles[i].estado_manual);
        prefs.putString(keyLiga.c_str(), cfg.reles[i].horario_liga);
        prefs.putString(keyDesl.c_str(), cfg.reles[i].horario_desliga);
        prefs.putString(keyNome.c_str(), cfg.reles[i].nome);
        prefs.putInt(keyTt.c_str(), (int)cfg.reles[i].tipo_termostato);
        prefs.putFloat(keyTmin.c_str(), cfg.reles[i].temp_min);
        prefs.putFloat(keyTmax.c_str(), cfg.reles[i].temp_max);
        prefs.putFloat(keyPmin.c_str(), cfg.reles[i].ph_min);
        prefs.putFloat(keyPmax.c_str(), cfg.reles[i].ph_max);
        prefs.putBool(keyC2a.c_str(),   cfg.reles[i].co2_usa_agenda);
    }
    
    prefs.end();
    xSemaphoreGive(xMutexPrefs);
    return true;
}

static double s_kwhUltimoSalvo[6] = {-1.0, -1.0, -1.0, -1.0, -1.0, -1.0};

inline bool salvarKwhNvs() {
    double kwhLocal[6] = {0};
    if (xMutexDados == NULL || xMutexPrefs == NULL ||
        xSemaphoreTake(xMutexDados, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    for (int i = 0; i < 6; i++) kwhLocal[i] = g_dados.kwh[i];
    xSemaphoreGive(xMutexDados);

    if (xSemaphoreTake(xMutexPrefs, pdMS_TO_TICKS(250)) != pdTRUE) return false;
    if (!prefs.begin("acquaguard", false)) {
        xSemaphoreGive(xMutexPrefs);
        return false;
    }
    for (int i = 0; i < 6; i++) {
        if (fabs(kwhLocal[i] - s_kwhUltimoSalvo[i]) >= 0.001) {
                String keyKwh = "k_" + String(i);
                if (prefs.putDouble(keyKwh.c_str(), kwhLocal[i]) == sizeof(double)) {
                    s_kwhUltimoSalvo[i] = kwhLocal[i];
                }
        }
    }
    prefs.end();
    xSemaphoreGive(xMutexPrefs);
    return true;
}

#endif // CONFIG_H
