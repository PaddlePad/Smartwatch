// ESP32-S3 WiFi Manager Web Interface
// This script handles network scanning, authentication, and WiFi connection

// Configuration
const CONFIG = {
    REQUIRE_AUTH: false,
    API_BASE: '/api',
    AUTH_LOGIN_ENDPOINT: '/auth/login',
    AUTH_STATUS_ENDPOINT: '/auth/status',
    SCAN_ENDPOINT: '/wifi/scan',
    CONNECT_ENDPOINT: '/wifi/connect',
    STATUS_ENDPOINT: '/wifi/status',
    SCAN_TIMEOUT: 15000,
    CONNECT_TIMEOUT: 30000,
    AUTH_TIMEOUT: 10000,
    STATUS_TIMEOUT: 10000
};

// State
let authenticated = false;
let isScanning = false;
let selectedNetwork = null;
let selectedNetworkSecurity = true;
let currentNetworks = [];

// DOM Elements
const authSection = document.getElementById('authSection');
const mainContent = document.getElementById('mainContent');
const authForm = document.getElementById('authForm');
const scanBtn = document.getElementById('scanBtn');
const rescanBtn = document.getElementById('rescanBtn');
const statusSection = document.getElementById('statusSection');
const statusCard = document.getElementById('statusCard');
const statusIcon = document.getElementById('statusIcon');
const statusText = document.getElementById('statusText');
const connectForm = document.getElementById('connectForm');
const networksList = document.getElementById('networksList');
const networksSection = document.getElementById('networksSection');
const connectionSection = document.getElementById('connectionSection');
const scanLoading = document.getElementById('scanLoading');
const cancelBtn = document.getElementById('cancelBtn');
const ssidInput = document.getElementById('ssid');
const password2Input = document.getElementById('password2');
const passwordGroup = document.getElementById('passwordGroup');
const rememberCredentialsInput = document.getElementById('rememberCredentials');
const scanHint = document.getElementById('scanHint');
const successMessage = document.getElementById('successMessage');
const errorMessage = document.getElementById('errorMessage');
const successText = document.getElementById('successText');
const errorText = document.getElementById('errorText');
const connectionOverview = document.getElementById('connectionOverview');
const currentSsid = document.getElementById('currentSsid');
const currentIp = document.getElementById('currentIp');
const currentRssi = document.getElementById('currentRssi');
const currentMode = document.getElementById('currentMode');

// Event Listeners
if (authForm) authForm.addEventListener('submit', handleAuthentication);
if (scanBtn) scanBtn.addEventListener('click', handleScanNetworks);
if (rescanBtn) rescanBtn.addEventListener('click', handleScanNetworks);
if (connectForm) connectForm.addEventListener('submit', handleConnect);
if (cancelBtn) cancelBtn.addEventListener('click', handleCancel);
if (networksList) networksList.addEventListener('click', handleNetworkSelect);

document.addEventListener('DOMContentLoaded', () => {
    console.log('WiFi Manager initialized');
    if (!CONFIG.REQUIRE_AUTH) {
        authenticated = true;
        if (authSection) authSection.style.display = 'none';
        if (mainContent) mainContent.style.display = 'block';
        refreshConnectionOverview();
        return;
    }
    initializeAuthState();
});

/**
 * Initialize authentication state from backend session
 */
async function initializeAuthState() {
    try {
        const response = await fetchWithTimeout(`${CONFIG.API_BASE}${CONFIG.AUTH_STATUS_ENDPOINT}`, {
            method: 'GET',
            credentials: 'same-origin'
        }, CONFIG.AUTH_TIMEOUT);

        if (!response.ok) {
            return;
        }

        const session = await parseJsonSafe(response);
        if (session && session.authenticated === true) {
            authenticated = true;
            authSection.style.display = 'none';
            mainContent.style.display = 'block';
            showStatus('Authenticated', '✓', 'success');
            refreshConnectionOverview();
        }
    } catch (_) {
        // Keep login form visible when session endpoint is unavailable.
    }
}

/**
 * Handle admin authentication
 */
async function handleAuthentication(e) {
    e.preventDefault();

    if (!CONFIG.REQUIRE_AUTH) {
        authenticated = true;
        if (authSection) authSection.style.display = 'none';
        if (mainContent) mainContent.style.display = 'block';
        showStatus('Authentication bypassed', '✓', 'success');
        return;
    }

    const password = document.getElementById('password').value;

    try {
        const response = await fetchWithTimeout(`${CONFIG.API_BASE}${CONFIG.AUTH_LOGIN_ENDPOINT}`, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            credentials: 'same-origin',
            body: JSON.stringify({ password })
        }, CONFIG.AUTH_TIMEOUT);

        const authResult = await parseJsonSafe(response);

        if (!response.ok || !authResult?.success) {
            throw new Error(authResult?.message || 'Invalid password');
        }

        authenticated = true;
        if (authSection) authSection.style.display = 'none';
        if (mainContent) mainContent.style.display = 'block';
        if (authForm) authForm.reset();
        showStatus('Authenticated successfully', '✓', 'success');
        refreshConnectionOverview();
    } catch (error) {
        showStatus(error.message || 'Authentication failed', '✕', 'error');
        document.getElementById('password').value = '';
    }
}

/**
 * Show status message
 */
function showStatus(message, icon, type) {
    successMessage.style.display = 'none';
    errorMessage.style.display = 'none';
    statusIcon.textContent = icon;
    statusText.textContent = message;
    statusCard.className = `status-card status-${type}`;
    statusSection.style.display = 'block';
    
    if (type === 'error') {
        setTimeout(() => {
            statusSection.style.display = 'none';
        }, 3000);
    }
}

/**
 * Handle network scanning
 */
async function handleScanNetworks() {
    if (isScanning) return;
    
    isScanning = true;
    scanBtn.disabled = true;
    rescanBtn.style.display = 'none';
    networksSection.style.display = 'block';
    connectionSection.style.display = 'none';
    networksList.innerHTML = '';
    scanLoading.style.display = 'flex';
    scanHint.style.display = 'none';
    
    try {
        const networks = await scanForNetworks();
        displayNetworks(networks);
    } catch (error) {
        console.error('Scan error:', error);
        showStatus(`Scan failed: ${error.message}`, '✕', 'error');
        networksList.innerHTML = '<p style="text-align: center; color: #999;">Failed to scan networks</p>';
    } finally {
        isScanning = false;
        scanBtn.disabled = false;
        scanLoading.style.display = 'none';
        rescanBtn.style.display = 'block';
    }
}

/**
 * Scan for available WiFi networks
 * In a real implementation, this would call the ESP32 backend API
 */
async function scanForNetworks() {
    const response = await fetchWithTimeout(`${CONFIG.API_BASE}${CONFIG.SCAN_ENDPOINT}`, {
        method: 'GET',
        credentials: 'same-origin'
    }, CONFIG.SCAN_TIMEOUT);

    const payload = await parseJsonSafe(response);
    if (!response.ok) {
        throw new Error(payload?.message || 'Scan request failed');
    }

    return normalizeNetworks(payload);
}

/**
 * Display scanned networks
 */
function displayNetworks(networks) {
    currentNetworks = networks;

    if (!networks || networks.length === 0) {
        networksList.innerHTML = '<p style="text-align: center; color: #999;">No networks found</p>';
        return;
    }
    
    networksList.innerHTML = networks.map((network, index) => {
        const signalStrength = getSignalStrength(network.rssi);
        const securityIcon = network.security ? '🔒' : '🔓';
        
        return `
            <div class="network-item" data-index="${index}">
                <div class="network-info">
                    <div class="network-name">${escapeHtml(network.ssid)}</div>
                    <div class="network-details">
                        Signal: ${signalStrength} | Security: ${network.security ? 'WPA2/WPA3' : 'Open'}
                    </div>
                </div>
                <div class="network-signal">${securityIcon}</div>
            </div>
        `;
    }).join('');
}

/**
 * Get signal strength indicator
 */
function getSignalStrength(rssi) {
    if (rssi > -50) return '████ Excellent';
    if (rssi > -60) return '███ Good';
    if (rssi > -70) return '██ Fair';
    return '█ Weak';
}

/**
 * Handle network selection
 */
function handleNetworkSelect(e) {
    const networkItem = e.target.closest('.network-item');
    if (!networkItem) return;

    const networkIndex = Number(networkItem.dataset.index);
    const selected = currentNetworks[networkIndex];
    const ssid = selected?.ssid || '';
    if (!ssid) return;
    const isSecure = Boolean(selected?.security);
    
    // Highlight selected network
    document.querySelectorAll('.network-item').forEach(item => {
        item.classList.remove('selected');
    });
    networkItem.classList.add('selected');
    
    // Show connection form
    ssidInput.value = ssid;
    selectedNetworkSecurity = isSecure;

    if (isSecure) {
        password2Input.value = '';
        password2Input.disabled = false;
        password2Input.placeholder = 'Enter WiFi password';
        if (passwordGroup) passwordGroup.style.display = 'flex';
        connectionSection.style.display = 'block';
        password2Input.focus();
    } else {
        password2Input.value = '';
        password2Input.disabled = true;
        password2Input.placeholder = 'No password required';
        if (passwordGroup) passwordGroup.style.display = 'none';
        connectionSection.style.display = 'none';
        quickConnectOpenNetwork(ssid);
    }
    
    selectedNetwork = ssid;
}

async function quickConnectOpenNetwork(ssid) {
    showStatus(`Connecting to open network "${ssid}"...`, '⏳', 'loading');

    try {
        const result = await connectToNetwork(ssid, '', getRememberPreference());
        if (result.success) {
            showConnectionSuccess();
            refreshConnectionOverview();
        } else {
            showStatus(`Connection failed: ${result.message}`, '✕', 'error');
        }
    } catch (error) {
        console.error('Quick connect error:', error);
        showStatus(`Connection error: ${error.message}`, '✕', 'error');
    }
}

/**
 * Handle WiFi connection
 */
async function handleConnect(e) {
    e.preventDefault();
    
    const ssid = ssidInput.value.trim();
    const password = password2Input.value;
    const remember = getRememberPreference();
    const connectBtn = connectForm.querySelector('button[type="submit"]');
    
    if (!ssid) {
        showStatus('Please select or enter a network name', '✕', 'error');
        return;
    }
    
    showStatus('Connecting to WiFi...', '⏳', 'loading');
    connectForm.style.pointerEvents = 'none';
    if (connectBtn) connectBtn.disabled = true;
    
    try {
        const result = await connectToNetwork(ssid, password, remember);
        
        if (result.success) {
            showConnectionSuccess();
            resetForm();
            refreshConnectionOverview();
        } else {
            showStatus(`Connection failed: ${result.message}`, '✕', 'error');
        }
    } catch (error) {
        console.error('Connection error:', error);
        showStatus(`Connection error: ${error.message}`, '✕', 'error');
    } finally {
        connectForm.style.pointerEvents = 'auto';
        if (connectBtn) connectBtn.disabled = false;
    }
}

/**
 * Connect to WiFi network
 * In a real implementation, this would call the ESP32 backend API
 */
async function connectToNetwork(ssid, password, remember = true) {
    const response = await fetchWithTimeout(`${CONFIG.API_BASE}${CONFIG.CONNECT_ENDPOINT}`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        credentials: 'same-origin',
        body: JSON.stringify({ ssid, password, remember })
    }, CONFIG.CONNECT_TIMEOUT);

    const payload = await parseJsonSafe(response);
    if (!response.ok) {
        return {
            success: false,
            message: payload?.message || 'Connection failed'
        };
    }

    return {
        success: payload?.success !== false,
        message: payload?.message || 'Connected'
    };
}

/**
 * Show connection success message
 */
function showConnectionSuccess() {
    statusSection.style.display = 'none';
    successMessage.style.display = 'flex';
    successText.textContent = `Connected to "${selectedNetwork}" successfully!`;
    
    // Hide success message after 5 seconds
    setTimeout(() => {
        successMessage.style.display = 'none';
        handleCancel();
    }, 5000);
}

/**
 * Cancel connection
 */
function handleCancel() {
    connectionSection.style.display = 'none';
    ssidInput.value = '';
    password2Input.value = '';
    password2Input.disabled = false;
    password2Input.placeholder = 'Enter WiFi password';
    if (passwordGroup) passwordGroup.style.display = 'flex';
    selectedNetworkSecurity = true;
    selectedNetwork = null;
    document.querySelectorAll('.network-item').forEach(item => {
        item.classList.remove('selected');
    });
}

/**
 * Reset form and UI
 */
function resetForm() {
    if (authForm) authForm.reset();
    if (connectForm) connectForm.reset();
    selectedNetwork = null;
    selectedNetworkSecurity = true;
    password2Input.disabled = false;
    password2Input.placeholder = 'Enter WiFi password';
    if (passwordGroup) passwordGroup.style.display = 'flex';
    if (networksSection) networksSection.style.display = 'none';
    if (connectionSection) connectionSection.style.display = 'none';
    if (networksList) networksList.innerHTML = '';
    if (scanBtn) {
        scanBtn.disabled = false;
        scanBtn.textContent = 'Scan Networks';
    }
}

/**
 * Escape HTML special characters for security
 */
function escapeHtml(text) {
    const div = document.createElement('div');
    div.textContent = text;
    return div.innerHTML;
}

// Service Worker / Auto-reconnect (optional enhancement)
// This could automatically reconnect if the WiFi is lost
function setupAutoReconnect() {
    // Check connection status periodically
    setInterval(() => {
        // TODO: Implement connection status check via API
    }, 10000);
}

/**
 * Fetch helper with timeout
 */
async function fetchWithTimeout(url, options, timeoutMs) {
    const controller = new AbortController();
    const timeoutId = setTimeout(() => controller.abort(), timeoutMs);

    try {
        return await fetch(url, {
            ...options,
            signal: controller.signal
        });
    } catch (error) {
        if (error.name === 'AbortError') {
            throw new Error('Request timeout');
        }
        throw error;
    } finally {
        clearTimeout(timeoutId);
    }
}

/**
 * Parse JSON safely
 */
async function parseJsonSafe(response) {
    try {
        return await response.json();
    } catch (_) {
        return null;
    }
}

/**
 * Normalize different scan payload formats to one schema
 */
function normalizeNetworks(payload) {
    const source = Array.isArray(payload)
        ? payload
        : Array.isArray(payload?.networks)
            ? payload.networks
            : [];

    return source
        .map((network) => {
            const ssid = String(network?.ssid || '').trim();
            if (!ssid) return null;

            const rssi = Number.isFinite(Number(network?.rssi)) ? Number(network.rssi) : -100;
            const security = network?.security !== undefined
                ? Boolean(network.security)
                : Boolean(network?.authmode) && String(network.authmode).toLowerCase() !== 'open';

            return { ssid, rssi, security };
        })
        .filter(Boolean);
}

function getRememberPreference() {
    return rememberCredentialsInput ? Boolean(rememberCredentialsInput.checked) : true;
}

async function refreshConnectionOverview() {
    if (!connectionOverview) return;

    try {
        const response = await fetchWithTimeout(`${CONFIG.API_BASE}${CONFIG.STATUS_ENDPOINT}`, {
            method: 'GET',
            credentials: 'same-origin'
        }, CONFIG.STATUS_TIMEOUT);

        if (!response.ok) {
            connectionOverview.style.display = 'none';
            return;
        }

        const payload = await parseJsonSafe(response);
        const normalized = normalizeConnectionStatus(payload);
        if (!normalized.connected) {
            connectionOverview.style.display = 'none';
            return;
        }

        currentSsid.textContent = normalized.ssid;
        currentIp.textContent = normalized.ip;
        currentRssi.textContent = normalized.rssiText;
        currentMode.textContent = normalized.mode;
        connectionOverview.style.display = 'block';
    } catch (_) {
        connectionOverview.style.display = 'none';
    }
}

function normalizeConnectionStatus(payload) {
    const connected = Boolean(
        payload?.connected ??
        payload?.isConnected ??
        payload?.station?.connected
    );

    const ssid = String(
        payload?.ssid ??
        payload?.station?.ssid ??
        '-'
    );

    const ip = String(
        payload?.ip ??
        payload?.station?.ip ??
        payload?.ipAddress ??
        '-'
    );

    const rssiValue = Number(
        payload?.rssi ??
        payload?.station?.rssi
    );

    const mode = String(
        payload?.mode ??
        payload?.wifiMode ??
        'STA'
    ).toUpperCase();

    const rssiText = Number.isFinite(rssiValue)
        ? `${rssiValue} dBm (${getSignalStrength(rssiValue)})`
        : '-';

    return {
        connected,
        ssid,
        ip,
        mode,
        rssiText
    };
}
