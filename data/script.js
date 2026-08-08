/**
 * AcquaGuard Dashboard — script.js v4.4 (Local-First com Controlador de CO2 / pH)
 * Controle de relés (Manual, Agendamento, Termostato, CO2/pH), Medição de Consumo e Calibração de pH.
 */

const POLLING_INTERVAL_MS = 2000;
const LOCAL_OVERRIDE_TIMEOUT_MS = 5000;

const RELAY_NAMES = [
    'Tomada 1', 'Tomada 2', 'Tomada 3',
    'Tomada 4', 'Tomada 5', 'Tomada 6',
];

let relayState = [false, false, false, false, false, false];
let relayMode = [0, 0, 0, 0, 0, 0]; // 0=Manual, 1=Agendamento, 2=Termostato, 3=CO2/pH
let tensaoAtual = 127;
let isFirstLoad = true;

const overrideUntil = [0, 0, 0, 0, 0, 0];

document.addEventListener('DOMContentLoaded', () => {
    buildRelayGrid();
    fetchData();
    setInterval(fetchData, POLLING_INTERVAL_MS);
    fetchAndRenderHistory('24h');
    setInterval(() => fetchAndRenderHistory(currentHistoryRange), 60000);
});

function buildRelayGrid() {
    const grid = document.getElementById('relayGrid');
    if (!grid) return;
    grid.innerHTML = '';

    for (let i = 0; i < 6; i++) {
        const card = document.createElement('div');
        card.className = 'relay-card';
        card.id = `relayCard${i}`;
        card.innerHTML = `
            <div class="relay-top">
                <div class="relay-info">
                    <div class="relay-title-row">
                        <span class="relay-name" id="relayName${i}">${RELAY_NAMES[i]}</span>
                        <button class="btn-edit-name" onclick="renameRelay(${i})" title="Renomear esta tomada">✏️</button>
                    </div>
                    <span class="relay-status-label" id="relayStatusLabel${i}">Desligado</span>
                </div>
                <label class="toggle" title="Ligar / Desligar">
                    <input
                        type="checkbox"
                        id="relay${i}"
                        onchange="toggleRelay(${i}, this.checked)"
                    >
                    <span class="toggle-slider"></span>
                </label>
            </div>

            <!-- Métricas de Energia do Canal -->
            <div class="relay-energy-metrics">
                <div class="metric-pill" title="Corrente Instantânea">
                    <span class="metric-icon">🔌</span>
                    <span id="relayAmperes${i}">0.00 A</span>
                </div>
                <div class="metric-pill" title="Potência Instantânea">
                    <span class="metric-icon">⚡</span>
                    <span id="relayWatts${i}">0 W</span>
                </div>
                <div class="metric-pill" title="Consumo Acumulado">
                    <span class="metric-icon">🔋</span>
                    <span id="relayKwh${i}">0.000 kWh</span>
                </div>
            </div>

            <!-- Seletor de Modo (4 Opções) -->
            <div class="relay-mode-row">
                <span class="relay-mode-label">Modo:</span>
                <div class="relay-mode-tabs">
                    <button
                        class="mode-tab active"
                        id="modeTabManual${i}"
                        onclick="selectMode(${i}, 0)"
                    >Manual</button>
                    <button
                        class="mode-tab"
                        id="modeTabSchedule${i}"
                        onclick="selectMode(${i}, 1)"
                    >Agenda</button>
                    <button
                        class="mode-tab"
                        id="modeTabThermo${i}"
                        onclick="selectMode(${i}, 2)"
                    >Termostato</button>
                    <button
                        class="mode-tab"
                        id="modeTabCo2${i}"
                        onclick="selectMode(${i}, 3)"
                    >CO2 / pH</button>
                </div>
            </div>

            <!-- Painel 1: Agendamento por Horário -->
            <div class="relay-schedule" id="relaySchedule${i}" style="display:none;">
                <div class="schedule-row">
                    <div class="schedule-field">
                        <label for="schedLiga${i}">⏰ Ligar às</label>
                        <input type="time" id="schedLiga${i}" class="time-input" value="08:00" oninput="this.dataset.userEdited='1'">
                    </div>
                    <div class="schedule-field">
                        <label for="schedDesliga${i}">🛑 Desligar às</label>
                        <input type="time" id="schedDesliga${i}" class="time-input" value="17:00" oninput="this.dataset.userEdited='1'">
                    </div>
                </div>
                <button class="btn-save-schedule" id="btnSaveSchedule${i}" onclick="saveSchedule(${i})">
                    💾 Salvar Agendamento
                </button>
                <span class="schedule-saved-msg" id="scheduleSaved${i}"></span>
            </div>

            <!-- Painel 2: Controle por Termostato / Temperatura -->
            <div class="relay-schedule relay-thermo" id="relayThermo${i}" style="display:none;">
                <div class="thermo-type-row">
                    <label for="thermoType${i}">Dispositivo:</label>
                    <select id="thermoType${i}" class="thermo-select" onchange="saveThermostat(${i})">
                        <option value="0">🔥 Aquecedor / Termostato</option>
                        <option value="1">❄️ Resfriador / Ventoinha</option>
                    </select>
                </div>
                <div class="schedule-row" style="margin-top:8px;">
                    <div class="schedule-field">
                        <label for="tempMin${i}">🟢 Temp. Mín (°C)</label>
                        <input type="number" step="0.1" id="tempMin${i}" class="time-input" value="24.5" oninput="this.dataset.userEdited='1'">
                    </div>
                    <div class="schedule-field">
                        <label for="tempMax${i}">🔴 Temp. Máx (°C)</label>
                        <input type="number" step="0.1" id="tempMax${i}" class="time-input" value="26.0" oninput="this.dataset.userEdited='1'">
                    </div>
                </div>
                <button class="btn-save-schedule" id="btnSaveThermo${i}" onclick="saveThermostat(${i})">
                    🌡️ Salvar Termostato
                </button>
                <span class="schedule-saved-msg" id="thermoSaved${i}"></span>
            </div>

            <!-- Painel 3: Controle de CO2 e Proteção de pH -->
            <div class="relay-schedule relay-co2" id="relayCo2${i}" style="display:none;">
                <div class="schedule-row">
                    <div class="schedule-field">
                        <label for="phMin${i}">🛡️ pH Mín. (Corta CO2)</label>
                        <input type="number" step="0.05" id="phMin${i}" class="time-input" value="6.40" oninput="this.dataset.userEdited='1'">
                    </div>
                    <div class="schedule-field">
                        <label for="phMax${i}">💨 pH Máx. (Injeta)</label>
                        <input type="number" step="0.05" id="phMax${i}" class="time-input" value="6.80" oninput="this.dataset.userEdited='1'">
                    </div>
                </div>
                <div class="schedule-row" style="margin-top:8px; align-items: center;">
                    <label style="display:flex;align-items:center;gap:6px;font-size:0.82rem;color:var(--text-muted);cursor:pointer;">
                        <input type="checkbox" id="co2UseSched${i}" checked> Usar Horário da Agenda
                    </label>
                </div>
                <button class="btn-save-schedule" id="btnSaveCo2${i}" onclick="saveCo2Config(${i})">
                    💨 Salvar CO2 / pH
                </button>
                <span class="schedule-saved-msg" id="co2Saved${i}"></span>
            </div>
        `;
        grid.appendChild(card);
    }
}

async function fetchData() {
    try {
        const res = await fetch('/api/data', { signal: AbortSignal.timeout(5000) });
        if (!res.ok) throw new Error(`HTTP ${res.status}`);

        const data = await res.json();
        updateDashboard(data);
        clearAlert('alertWifi');
        setStatusPill('statusWifi', true);

        // Oculta o spinner de carregamento inicial ("Conectando ao ESP32...")
        const overlay = document.getElementById('loadingOverlay');
        if (overlay) overlay.style.display = 'none';

        if (isFirstLoad) {
            isFirstLoad = false;
            tensaoAtual = data.tensaoRede || 127;
            const selectEl = document.getElementById('selectTensao');
            if (selectEl) selectEl.value = String(tensaoAtual);
            setText('tensaoLabel', `${tensaoAtual}V`);
        }
    } catch (err) {
        console.error('[AcquaGuard] Erro ao buscar dados:', err.message);
        setStatusPill('statusWifi', false);
        showAlert('Conexão perdida com o ESP32.', 'warn', 'alertWifi');

        // Em caso de erro na primeira carga, oculta o overlay para permitir visualizar mensagens
        const overlay = document.getElementById('loadingOverlay');
        if (overlay && isFirstLoad) overlay.style.display = 'none';
    }
}

function updateDashboard(data) {
    updateTemperatura(data);
    updatePH(data);

    setText('valorPotencia', formatNum(data.potenciaTotalW, 1));
    setText('valorKwhTotal', formatNum(data.kwhTotal, 3));
    setText('horaAtual', data.horaAtual || '--:--');

    const pctPow = Math.min(100, Math.max(0, (data.potenciaTotalW / 2000) * 100));
    setWidth('progressPower', pctPow);

    // Correntes e Potências por Canal
    if (Array.isArray(data.correntes)) {
        data.correntes.forEach((c, i) => setText(`relayAmperes${i}`, `${formatNum(c, 2)} A`));
    }
    if (Array.isArray(data.potenciasW)) {
        data.potenciasW.forEach((p, i) => setText(`relayWatts${i}`, `${formatNum(p, 0)} W`));
    }
    if (Array.isArray(data.kwh)) {
        data.kwh.forEach((k, i) => setText(`relayKwh${i}`, `${formatNum(k, 3)} kWh`));
    }

    // Configurações de Relé
    if (Array.isArray(data.reles_config)) {
        data.reles_config.forEach((cfg, i) => {
            const nameEl = document.getElementById(`relayName${i}`);
            if (nameEl) nameEl.textContent = cfg.nome || RELAY_NAMES[i];

            const backendMode = parseInt(cfg.modo);
            if (relayMode[i] !== backendMode) {
                relayMode[i] = backendMode;
                applyModeUI(i, backendMode);
            }

            const ligaEl = document.getElementById(`schedLiga${i}`);
            const desligaEl = document.getElementById(`schedDesliga${i}`);
            if (ligaEl && !ligaEl.dataset.userEdited) ligaEl.value = cfg.horario_liga || '08:00';
            if (desligaEl && !desligaEl.dataset.userEdited) desligaEl.value = cfg.horario_desliga || '17:00';

            const ttEl = document.getElementById(`thermoType${i}`);
            const tminEl = document.getElementById(`tempMin${i}`);
            const tmaxEl = document.getElementById(`tempMax${i}`);

            if (ttEl && !ttEl.dataset.userEdited) ttEl.value = String(cfg.tipo_termostato || 0);
            if (tminEl && !tminEl.dataset.userEdited) tminEl.value = formatNum(cfg.temp_min || 24.5, 1);
            if (tmaxEl && !tmaxEl.dataset.userEdited) tmaxEl.value = formatNum(cfg.temp_max || 26.0, 1);

            const pminEl = document.getElementById(`phMin${i}`);
            const pmaxEl = document.getElementById(`phMax${i}`);
            const c2aEl = document.getElementById(`co2UseSched${i}`);

            if (pminEl && !pminEl.dataset.userEdited) pminEl.value = formatNum(cfg.ph_min || 6.4, 2);
            if (pmaxEl && !pmaxEl.dataset.userEdited) pmaxEl.value = formatNum(cfg.ph_max || 6.8, 2);
            if (c2aEl) c2aEl.checked = (cfg.co2_usa_agenda !== false);
        });
    }

    // Estado dos relés
    if (Array.isArray(data.reles)) {
        const agora = Date.now();
        data.reles.forEach((estado, i) => {
            if (agora < overrideUntil[i]) return;
            const chk = document.getElementById(`relay${i}`);
            if (chk && chk.checked !== estado) chk.checked = estado;
            relayState[i] = estado;
            updateRelayStatusLabel(i, estado);
            updateRelayCardStyle(i, estado);
        });
    }

    // Dados de Calibração de pH
    if (data.phUltimoAdc !== undefined) {
        setText('phRawAdc', Math.round(data.phUltimoAdc));
        setText('calibAdcLive', Math.round(data.phUltimoAdc));
    }
    if (data.phAdc7 !== undefined) setText('calibAdc7Val', Math.round(data.phAdc7));
    if (data.phAdc4 !== undefined) setText('calibAdc4Val', Math.round(data.phAdc4));
    if (data.phAdc10 !== undefined) setText('calibAdc10Val', Math.round(data.phAdc10));

    handleSensorAlerts(data);

    const lastUpdateEl = document.getElementById('ultimaAtualizacao');
    if (lastUpdateEl) lastUpdateEl.textContent = new Date().toLocaleTimeString('pt-BR');
}

function updateTemperatura(data) {
    const val = data.temperatura;
    const ok = data.ds18b20Ok;
    const pct = Math.min(100, Math.max(0, (val / 35) * 100));

    setText('valorTemp', ok ? formatNum(val, 1) : '--.-');
    setWidth('progressTemp', ok ? pct : 0);

    const badge = document.getElementById('badgeTemp');
    if (!ok) {
        setBadge(badge, 'Erro', 'danger');
    } else if (val >= 30) {
        setBadge(badge, 'Alerta', 'danger');
    } else if (val >= 28.5) {
        setBadge(badge, 'Atenção', 'warn');
    } else {
        setBadge(badge, 'Normal', 'ok');
    }
}

function updatePH(data) {
    const val = data.ph;
    const valido = data.phValido;
    const pct = valido ? Math.min(100, Math.max(0, (val / 14) * 100)) : 0;

    setText('valorPH', valido ? formatNum(val, 2) : '--.-');
    setWidth('progressPH', pct);
}

function handleSensorAlerts(data) {
    if (data.ds18b20Ok === false) {
        showAlert('⚠️ Sensor DS18B20 desconectado ou com falha de leitura!', 'danger', 'alertDS18B20');
    } else {
        clearAlert('alertDS18B20');
    }
}

// ═══════════════════════════════════════════════════════════════
//  CONTROLE DE RELÉS & MODOS (MANUAL, AGENDA, TERMOSTATO, CO2/PH)
// ═══════════════════════════════════════════════════════════════

async function toggleRelay(id, state) {
    overrideUntil[id] = Date.now() + LOCAL_OVERRIDE_TIMEOUT_MS;
    relayState[id] = state;
    updateRelayStatusLabel(id, state);
    updateRelayCardStyle(id, state);

    if (relayMode[id] !== 0) {
        selectMode(id, 0);
    }

    try {
        const res = await fetch(`/api/relay/toggle?id=${id}&state=${state ? 1 : 0}`, { method: 'POST' });
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
    } catch (err) {
        console.error('[AcquaGuard] Erro ao acionar relé:', err.message);
        const chk = document.getElementById(`relay${id}`);
        if (chk) chk.checked = !state;
        relayState[id] = !state;
        updateRelayStatusLabel(id, !state);
        updateRelayCardStyle(id, !state);
        overrideUntil[id] = 0;
        showAlert('Erro ao comunicar com o ESP32.', 'danger', 'alertRele');
    }
}

async function selectMode(id, mode) {
    relayMode[id] = mode;
    applyModeUI(id, mode);

    try {
        const res = await fetch(`/api/relay/mode?id=${id}&mode=${mode}`, { method: 'POST' });
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        console.log(`[AcquaGuard] Relé ${id} modo alterado para: ${mode}`);
    } catch (err) {
        console.error('[AcquaGuard] Erro ao alterar modo:', err.message);
        showAlert('Erro ao alterar modo do relé.', 'danger', 'alertRele');
    }
}

function applyModeUI(id, mode) {
    const tabManual   = document.getElementById(`modeTabManual${id}`);
    const tabSchedule = document.getElementById(`modeTabSchedule${id}`);
    const tabThermo   = document.getElementById(`modeTabThermo${id}`);
    const tabCo2      = document.getElementById(`modeTabCo2${id}`);

    const schedDiv  = document.getElementById(`relaySchedule${id}`);
    const thermoDiv = document.getElementById(`relayThermo${id}`);
    const co2Div    = document.getElementById(`relayCo2${id}`);

    const toggleChk = document.getElementById(`relay${id}`);

    if (tabManual)   tabManual.classList.toggle('active', mode === 0);
    if (tabSchedule) tabSchedule.classList.toggle('active', mode === 1);
    if (tabThermo)   tabThermo.classList.toggle('active', mode === 2);
    if (tabCo2)      tabCo2.classList.toggle('active', mode === 3);

    if (schedDiv)  schedDiv.style.display  = mode === 1 ? 'block' : 'none';
    if (thermoDiv) thermoDiv.style.display = mode === 2 ? 'block' : 'none';
    if (co2Div)    co2Div.style.display    = mode === 3 ? 'block' : 'none';

    if (toggleChk) toggleChk.disabled = (mode !== 0);

    const card = document.getElementById(`relayCard${id}`);
    if (card) card.classList.toggle('relay-card--auto', mode !== 0);
}

async function saveSchedule(id) {
    const ligaEl = document.getElementById(`schedLiga${id}`);
    const desligaEl = document.getElementById(`schedDesliga${id}`);
    const btn = document.getElementById(`btnSaveSchedule${id}`);
    const savedMsg = document.getElementById(`scheduleSaved${id}`);

    if (!ligaEl || !desligaEl) return;
    const liga = ligaEl.value;
    const desliga = desligaEl.value;

    if (!liga || !desliga) {
        showAlert('Preencha os dois horários antes de salvar.', 'warn', 'alertSchedule');
        return;
    }

    btn.disabled = true;
    btn.textContent = '⏳ Salvando...';

    try {
        const res = await fetch(
            `/api/relay/config?id=${id}&horario_liga=${encodeURIComponent(liga)}&horario_desliga=${encodeURIComponent(desliga)}`,
            { method: 'POST' }
        );
        if (!res.ok) throw new Error(`HTTP ${res.status}`);

        ligaEl.dataset.userEdited = '1';
        desligaEl.dataset.userEdited = '1';

        savedMsg.textContent = `✅ Agendamento Salvo!`;
        savedMsg.className = 'schedule-saved-msg schedule-saved-msg--ok';
        setTimeout(() => { savedMsg.textContent = ''; savedMsg.className = 'schedule-saved-msg'; }, 4000);
    } catch (err) {
        console.error('[AcquaGuard] Erro ao salvar agendamento:', err.message);
        savedMsg.textContent = '❌ Erro ao salvar.';
        savedMsg.className = 'schedule-saved-msg schedule-saved-msg--err';
    } finally {
        btn.disabled = false;
        btn.textContent = '💾 Salvar Agendamento';
    }
}

async function saveThermostat(id) {
    const ttEl = document.getElementById(`thermoType${id}`);
    const tminEl = document.getElementById(`tempMin${id}`);
    const tmaxEl = document.getElementById(`tempMax${id}`);
    const btn = document.getElementById(`btnSaveThermo${id}`);
    const savedMsg = document.getElementById(`thermoSaved${id}`);

    if (!ttEl || !tminEl || !tmaxEl) return;

    const tipo = ttEl.value;
    const tmin = tminEl.value;
    const tmax = tmaxEl.value;

    ttEl.dataset.userEdited = '1';
    tminEl.dataset.userEdited = '1';
    tmaxEl.dataset.userEdited = '1';

    if (btn) {
        btn.disabled = true;
        btn.textContent = '⏳ Salvando...';
    }

    try {
        const res = await fetch(
            `/api/relay/config?id=${id}&tipo_termostato=${tipo}&temp_min=${tmin}&temp_max=${tmax}`,
            { method: 'POST' }
        );
        if (!res.ok) throw new Error(`HTTP ${res.status}`);

        const nomeDisp = (tipo == 1) ? '❄️ Ventoinha' : '🔥 Aquecedor';
        console.log(`[AcquaGuard] Relé ${id} Termostato salvo -> ${nomeDisp} (${tmin}°C a ${tmax}°C)`);

        if (savedMsg) {
            savedMsg.textContent = `✅ ${nomeDisp} Salvo (${tmin}°C a ${tmax}°C)!`;
            savedMsg.className = 'schedule-saved-msg schedule-saved-msg--ok';
            setTimeout(() => { 
                savedMsg.textContent = ''; 
                savedMsg.className = 'schedule-saved-msg';
                delete ttEl.dataset.userEdited;
                delete tminEl.dataset.userEdited;
                delete tmaxEl.dataset.userEdited;
            }, 4000);
        }
    } catch (err) {
        console.error('[AcquaGuard] Erro ao salvar termostato:', err.message);
        if (savedMsg) {
            savedMsg.textContent = '❌ Erro ao salvar.';
            savedMsg.className = 'schedule-saved-msg schedule-saved-msg--err';
        }
    } finally {
        if (btn) {
            btn.disabled = false;
            btn.textContent = '🌡️ Salvar Termostato';
        }
    }
}

async function saveCo2Config(id) {
    const pminEl = document.getElementById(`phMin${id}`);
    const pmaxEl = document.getElementById(`phMax${id}`);
    const c2aEl  = document.getElementById(`co2UseSched${id}`);
    const btn    = document.getElementById(`btnSaveCo2${id}`);
    const savedMsg = document.getElementById(`co2Saved${id}`);

    if (!pminEl || !pmaxEl) return;

    const pmin = pminEl.value;
    const pmax = pmaxEl.value;
    const c2a  = c2aEl && c2aEl.checked ? 1 : 0;

    btn.disabled = true;
    btn.textContent = '⏳ Salvando...';

    try {
        const res = await fetch(
            `/api/relay/config?id=${id}&ph_min=${pmin}&ph_max=${pmax}&co2_usa_agenda=${c2a}`,
            { method: 'POST' }
        );
        if (!res.ok) throw new Error(`HTTP ${res.status}`);

        pminEl.dataset.userEdited = '1';
        pmaxEl.dataset.userEdited = '1';

        savedMsg.textContent = `✅ CO2 / pH Salvo (Mín ${pmin} / Máx ${pmax})!`;
        savedMsg.className = 'schedule-saved-msg schedule-saved-msg--ok';
        setTimeout(() => { savedMsg.textContent = ''; savedMsg.className = 'schedule-saved-msg'; }, 4000);
    } catch (err) {
        console.error('[AcquaGuard] Erro ao salvar CO2:', err.message);
        savedMsg.textContent = '❌ Erro ao salvar.';
        savedMsg.className = 'schedule-saved-msg schedule-saved-msg--err';
    } finally {
        btn.disabled = false;
        btn.textContent = '💨 Salvar CO2 / pH';
    }
}

// ═══════════════════════════════════════════════════════════════
//  CALIBRAÇÃO DE PH (2 PONTOS: 7.00 e 4.00)
// ═══════════════════════════════════════════════════════════════

function openPhModal() {
    document.getElementById('phModal').style.display = 'flex';
    fetchData();
}

function closePhModal() {
    document.getElementById('phModal').style.display = 'none';
}

async function calibratePhPoint(point) {
    if (!confirm(point === 'reset' ? 'Deseja restaurar a calibração de fábrica?' : `Confirma a calibração para o ponto pH ${point}.00?`)) {
        return;
    }
    try {
        const res = await fetch(`/api/ph/calibrate?point=${point}`, { method: 'POST' });
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        showAlert(`Ponto pH ${point} calibrado com sucesso!`, 'ok', 'alertPh');
        fetchData();
    } catch (err) {
        console.error('Erro ao calibrar pH:', err.message);
        showAlert('Erro ao calibrar pH.', 'danger', 'alertPh');
    }
}

// ═══════════════════════════════════════════════════════════════
//  TENSÃO E KWH
// ═══════════════════════════════════════════════════════════════

async function changeVoltage(voltage) {
    try {
        const res = await fetch(`/api/config/tensao?v=${encodeURIComponent(voltage)}`, { method: 'POST' });
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        tensaoAtual = parseFloat(voltage);
        setText('tensaoLabel', `${tensaoAtual}V`);
    } catch (err) {
        console.error('Erro ao alterar tensão:', err.message);
        showAlert('Erro ao alterar tensão da rede.', 'danger', 'alertTensao');
    }
}

async function resetKwh(id = -1) {
    if (!confirm(id === -1 ? 'Deseja zerar todos os contadores de kWh?' : `Deseja zerar o consumo do relé ${id + 1}?`)) {
        return;
    }
    try {
        const url = id === -1 ? '/api/reset_kwh' : `/api/reset_kwh?id=${id}`;
        const res = await fetch(url, { method: 'POST' });
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        fetchData();
    } catch (err) {
        console.error('Erro ao zerar kWh:', err.message);
        showAlert('Erro ao zerar contadores de kWh.', 'danger', 'alertKwh');
    }
}

function openLogsModal() {
    const modal = document.getElementById('logsModal');
    if (modal) modal.style.display = 'flex';
    fetchLogs();
}

function closeLogsModal() {
    const modal = document.getElementById('logsModal');
    if (modal) modal.style.display = 'none';
}

async function fetchLogs() {
    const area = document.getElementById('logsTextarea');
    if (!area) return;
    area.value = 'Carregando logs do ESP32...';
    try {
        const res = await fetch('/api/logs');
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        const text = await res.text();
        area.value = text || 'Nenhum log registrado até o momento.';
        area.scrollTop = area.scrollHeight;
    } catch (err) {
        console.error('[AcquaGuard] Erro ao buscar logs:', err.message);
        area.value = 'Erro ao conectar aos logs do ESP32.';
    }
}

async function renameRelay(id) {
    const currentNameEl = document.getElementById(`relayName${id}`);
    const currentName = currentNameEl ? currentNameEl.textContent : `Tomada ${id + 1}`;
    
    const novoNome = prompt(`Digite o novo nome para a Tomada ${id + 1}:`, currentName);
    if (novoNome === null) return;
    
    const nomeLimpo = novoNome.trim();
    if (!nomeLimpo) return;

    if (currentNameEl) {
        currentNameEl.textContent = nomeLimpo;
        currentNameEl.dataset.userEdited = '1';
    }

    try {
        const res = await fetch(`/api/relay/config?id=${id}&nome=${encodeURIComponent(nomeLimpo)}`, { method: 'POST' });
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        console.log(`[AcquaGuard] Relé ${id} renomeado para: "${nomeLimpo}"`);
        setTimeout(() => { if (currentNameEl) delete currentNameEl.dataset.userEdited; }, 4000);
    } catch (err) {
        console.error('[AcquaGuard] Erro ao renomear relé:', err.message);
        showAlert('Erro ao salvar o nome da tomada no ESP32.', 'danger', 'alertRele');
    }
}

window.changeVoltage = changeVoltage;
window.resetKwh = resetKwh;
window.toggleRelay = toggleRelay;
window.selectMode = selectMode;
window.saveSchedule = saveSchedule;
window.saveThermostat = saveThermostat;
window.saveCo2Config = saveCo2Config;
window.openPhModal = openPhModal;
window.closePhModal = closePhModal;
window.calibratePhPoint = calibratePhPoint;
window.openLogsModal = openLogsModal;
window.closeLogsModal = closeLogsModal;
window.fetchLogs = fetchLogs;
window.renameRelay = renameRelay;

// ═══════════════════════════════════════════════════════════════
//  HELPERS DE LOGS & UI
// ═══════════════════════════════════════════════════════════════

function updateRelayStatusLabel(id, state) {
    const label = document.getElementById(`relayStatusLabel${id}`);
    if (!label) return;
    label.textContent = state ? 'Ligado' : 'Desligado';
    label.className = 'relay-status-label' + (state ? ' relay-status-label--on' : '');
}

function updateRelayCardStyle(id, state) {
    const card = document.getElementById(`relayCard${id}`);
    if (!card) return;
    card.classList.toggle('relay-card--on', state);
}

let logsInterval = null;

window.openLogsModal = function () {
    document.getElementById('logsModal').style.display = 'flex';
    fetchLogs();
    logsInterval = setInterval(fetchLogs, 3000);
};

window.closeLogsModal = function () {
    document.getElementById('logsModal').style.display = 'none';
    if (logsInterval) clearInterval(logsInterval);
};

window.fetchLogs = async function () {
    try {
        const res = await fetch('/api/logs');
        if (res.ok) {
            const text = await res.text();
            const textarea = document.getElementById('logsTextarea');
            const atBottom = textarea.scrollHeight - textarea.clientHeight <= textarea.scrollTop + 1;
            textarea.value = text;
            if (atBottom) textarea.scrollTop = textarea.scrollHeight;
        }
    } catch (err) {
        console.error('Erro ao buscar logs:', err);
    }
};

function setText(id, text) {
    const el = document.getElementById(id);
    if (el) el.textContent = text;
}

function setWidth(id, pct) {
    const el = document.getElementById(id);
    if (el) el.style.width = pct + '%';
}

function formatNum(val, decimals = 1) {
    if (val === null || val === undefined || isNaN(val)) return '--.-';
    return Number(val).toFixed(decimals);
}

function setStatusPill(id, connected) {
    const pill = document.getElementById(id);
    if (!pill) return;
    pill.classList.toggle('connected', !!connected);
}

function setBadge(el, text, type) {
    if (!el) return;
    el.textContent = text;
    el.className = 'card-badge' + (type ? ' ' + type : '');
}

function showAlert(msg, type = 'warn', alertId = 'alertGeneric') {
    const area = document.getElementById('alertArea');
    if (!area) return;
    clearAlert(alertId);
    const el = document.createElement('div');
    el.id = alertId;
    el.className = `alert alert--${type}`;
    el.innerHTML = `<span>${msg}</span>`;
    area.appendChild(el);
    area.style.display = 'block';
}

// ═══════════════════════════════════════════════════════════════
//  GRÁFICOS E HISTÓRICO (CHART.JS - 24h, 7d, 30d, 1y)
// ═══════════════════════════════════════════════════════════════

let currentHistoryRange = '24h';
let chartTempInstance = null;
let chartPhInstance   = null;
let chartKwhInstance  = null;

window.selectHistoryRange = function(range) {
    currentHistoryRange = range;
    ['24h', '7d', '30d', '1y'].forEach(r => {
        const btn = document.getElementById(`rangeBtn${r}`);
        if (btn) btn.classList.toggle('active', r === range);
    });
    fetchAndRenderHistory(range);
};

async function fetchAndRenderHistory(range = '24h') {
    try {
        const res = await fetch(`/api/history?range=${range}`);
        if (!res.ok) return;
        const data = await res.json();

        const labels = data.labels || [];
        const tempVals = data.temperatura || [];
        const phVals = data.ph || [];
        const kwhVals = data.kwh || [];

        renderChartTemp(labels, tempVals);
        renderChartPh(labels, phVals);
        renderChartKwh(labels, kwhVals);
    } catch (err) {
        console.error('[AcquaGuard] Erro ao buscar histórico:', err);
    }
}

function renderChartTemp(labels, dataVals) {
    const ctx = document.getElementById('chartTemp');
    if (!ctx) return;
    
    if (chartTempInstance) chartTempInstance.destroy();

    chartTempInstance = new Chart(ctx, {
        type: 'line',
        data: {
            labels: labels,
            datasets: [{
                label: 'Temperatura (°C)',
                data: dataVals,
                borderColor: '#ff4466',
                backgroundColor: 'rgba(255, 68, 102, 0.15)',
                borderWidth: 2,
                fill: true,
                tension: 0.35,
                pointRadius: labels.length > 50 ? 0 : 3,
            }]
        },
        options: getChartOptions('°C', 20, 32)
    });
}

function renderChartPh(labels, dataVals) {
    const ctx = document.getElementById('chartPh');
    if (!ctx) return;

    if (chartPhInstance) chartPhInstance.destroy();

    chartPhInstance = new Chart(ctx, {
        type: 'line',
        data: {
            labels: labels,
            datasets: [{
                label: 'pH',
                data: dataVals,
                borderColor: '#00e5c8',
                backgroundColor: 'rgba(0, 229, 200, 0.15)',
                borderWidth: 2,
                fill: true,
                tension: 0.35,
                pointRadius: labels.length > 50 ? 0 : 3,
            }]
        },
        options: getChartOptions('pH', 4, 10)
    });
}

function renderChartKwh(labels, dataVals) {
    const ctx = document.getElementById('chartKwh');
    if (!ctx) return;

    if (chartKwhInstance) chartKwhInstance.destroy();

    chartKwhInstance = new Chart(ctx, {
        type: 'line',
        data: {
            labels: labels,
            datasets: [{
                label: 'Consumo (kWh)',
                data: dataVals,
                borderColor: '#00c8ff',
                backgroundColor: 'rgba(0, 200, 255, 0.15)',
                borderWidth: 2,
                fill: true,
                tension: 0.35,
                pointRadius: labels.length > 50 ? 0 : 3,
            }]
        },
        options: getChartOptions('kWh')
    });
}

function getChartOptions(unit, minSuggested, maxSuggested) {
    return {
        responsive: true,
        maintainAspectRatio: false,
        plugins: {
            legend: { display: false },
            tooltip: {
                backgroundColor: 'rgba(15, 23, 42, 0.92)',
                titleColor: '#e2f0ff',
                bodyColor: '#38bdf8',
                borderColor: 'rgba(37, 99, 235, 0.3)',
                borderWidth: 1,
                padding: 10,
                displayColors: false,
                callbacks: {
                    label: (context) => ` ${context.parsed.y} ${unit}`
                }
            }
        },
        scales: {
            x: {
                grid: { color: 'rgba(37, 99, 235, 0.06)' },
                ticks: { color: '#475569', font: { size: 10, weight: '500' }, maxRotation: 45 }
            },
            y: {
                suggestedMin: minSuggested,
                suggestedMax: maxSuggested,
                grid: { color: 'rgba(37, 99, 235, 0.08)' },
                ticks: { color: '#475569', font: { size: 10, weight: '500' } }
            }
        }
    };
}

function clearAlert(alertId) {
    const el = document.getElementById(alertId);
    if (el) el.remove();
    const area = document.getElementById('alertArea');
    if (area && area.children.length === 0) area.style.display = 'none';
}
