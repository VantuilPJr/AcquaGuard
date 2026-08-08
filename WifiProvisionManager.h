
#ifndef WIFI_PROVISION_MANAGER_H
#define WIFI_PROVISION_MANAGER_H

#include "Config.h"
#include "Logger.h"
#include <DNSServer.h>

// ═══════════════════════════════════════════════════════════════════
//  GERENCIADOR DE PROVISIONAMENTO DE WI-FI (CAPTIVE PORTAL & AP MODE)
// ═══════════════════════════════════════════════════════════════════

static DNSServer dnsServer;
const byte DNS_PORT = 53;

inline void iniciarConexaoWifi() {
    String ssid = g_config.wifiSSID;
    String pass = g_config.wifiPass;

    addLogf("[Wi-Fi] Tentando conectar à rede salva: '%s'...\n", ssid.c_str());

    if (ssid.length() > 0) {
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false); // Desativa economia de energia para máxima estabilidade
        WiFi.setAutoReconnect(true);
        WiFi.begin(ssid.c_str(), pass.c_str());

        unsigned long inicio = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - inicio < 12000) {
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }

    if (WiFi.status() == WL_CONNECTED) {
        g_wifiConectado = true;
        g_emModoAP      = false;
        addLog("[Wi-Fi] CONECTADO COM SUCESSO! IP: " + WiFi.localIP().toString());
        configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
    } else {
        addLog("[Wi-Fi] FALHA AO CONECTAR! Iniciando Modo Access Point (Captive Portal)...");
        g_wifiConectado = false;
        g_emModoAP      = true;

        WiFi.mode(WIFI_AP_STA);
        String apSSID = "AcquaGuard-Setup";
        if (!WiFi.softAP(apSSID.c_str(), ADMIN_DEFAULT_PASSWORD)) {
            addLog("[Wi-Fi AP] Falha ao iniciar o AP protegido.");
            return;
        }

        IPAddress apIP = WiFi.softAPIP();
        addLogf("[Wi-Fi AP] Ponto de Acesso protegido ativo: %s | IP: %s\n", apSSID.c_str(), apIP.toString().c_str());

        // Inicia Servidor DNS para Captive Portal (redireciona qualquer consulta para 192.168.4.1)
        dnsServer.start(DNS_PORT, "*", apIP);
    }
}

inline void processarWifiManager() {
    if (g_emModoAP) {
        dnsServer.processNextRequest();
    }
}

#endif
