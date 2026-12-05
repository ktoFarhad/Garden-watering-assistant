#pragma once
#include <Arduino.h>
 
// Web UI for Garden Watering Assistant - STAGE 1 (mode list, time, outage banner)
const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="ru">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
<title>Умный полив — Garden Assistant</title>
<style>
:root{--bg:#090d16;--card-bg:#121826;--card-subtle:#192234;--border:rgba(255,255,255,.08);--border-active:rgba(16,185,129,.4);--text-main:#f8fafc;--text-muted:#94a3b8;--text-dim:#64748b;--accent:#10b981;--accent-glow:rgba(16,185,129,.25);--water-blue:#0ea5e9;--water-glow:rgba(14,165,233,.3);--warning:#f59e0b;--danger:#ef4444;--danger-glow:rgba(239,68,68,.25);--radius-sm:8px;--radius-md:14px;--radius-lg:20px;--radius-full:9999px;--shadow-sm:0 2px 4px rgba(0,0,0,.2);--shadow-md:0 8px 24px rgba(0,0,0,.3);--transition:all .25s cubic-bezier(.4,0,.2,1)}
[data-theme="light"]{--bg:#f3f6f9;--card-bg:#fff;--card-subtle:#f8fafc;--border:rgba(0,0,0,.08);--border-active:rgba(16,185,129,.5);--text-main:#0f172a;--text-muted:#475569;--text-dim:#94a3b8;--shadow-sm:0 1px 3px rgba(0,0,0,.06);--shadow-md:0 10px 25px rgba(0,0,0,.06)}
*{box-sizing:border-box;margin:0;padding:0;-webkit-tap-highlight-color:transparent}
body{font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Oxygen,Ubuntu,Cantarell,"Helvetica Neue",sans-serif;background:var(--bg);color:var(--text-main);min-height:100vh;display:flex;flex-direction:column;align-items:center;padding:16px;transition:background-color .3s,color .3s;line-height:1.5}
.container{width:100%;max-width:580px;display:flex;flex-direction:column;gap:16px}
header{display:flex;align-items:center;justify-content:space-between;padding:6px 2px}
.brand{display:flex;align-items:center;gap:12px}
.logo-icon{width:42px;height:42px;background:linear-gradient(135deg,#10b981,#059669);border-radius:var(--radius-md);display:flex;align-items:center;justify-content:center;box-shadow:0 4px 12px var(--accent-glow);color:#fff;font-size:22px}
.brand-text h1{font-size:1.15rem;font-weight:700;letter-spacing:-.02em}
.brand-text p{font-size:.75rem;color:var(--text-dim);font-weight:500}
.header-actions{display:flex;align-items:center;gap:8px}
.icon-btn{background:var(--card-bg);border:1px solid var(--border);color:var(--text-muted);width:38px;height:38px;border-radius:var(--radius-full);display:flex;align-items:center;justify-content:center;cursor:pointer;transition:var(--transition);outline:none}
.icon-btn:hover{color:var(--text-main);border-color:var(--border-active);transform:translateY(-1px)}
.status-pill{display:flex;align-items:center;gap:6px;font-size:.75rem;font-weight:600;padding:6px 12px;border-radius:var(--radius-full);background:var(--card-bg);border:1px solid var(--border)}
.status-dot{width:8px;height:8px;border-radius:50%;background:#94a3b8}
.status-dot.online{background:var(--accent);box-shadow:0 0 10px var(--accent);animation:pulse 2s infinite}
.status-dot.offline{background:var(--danger)}
.status-dot.demo{background:#a855f7;box-shadow:0 0 8px #a855f7}
@keyframes pulse{0%,100%{opacity:1;transform:scale(1)}50%{opacity:.5;transform:scale(.9)}}
.card{background:var(--card-bg);border:1px solid var(--border);border-radius:var(--radius-lg);padding:20px;box-shadow:var(--shadow-sm);transition:var(--transition);position:relative;overflow:hidden}
.card-title{font-size:.85rem;font-weight:600;color:var(--text-dim);text-transform:uppercase;letter-spacing:.05em;margin-bottom:14px;display:flex;align-items:center;justify-content:space-between}
.hero-card{padding:24px;display:flex;flex-direction:column;align-items:center;text-align:center;gap:16px;background:linear-gradient(180deg,var(--card-bg),var(--card-subtle))}
.hero-card.is-watering{border-color:var(--water-blue);box-shadow:0 0 25px var(--water-glow)}
.hero-icon-wrap{width:80px;height:80px;border-radius:50%;display:flex;align-items:center;justify-content:center;background:var(--card-subtle);border:2px solid var(--border);position:relative;transition:var(--transition)}
.hero-card.is-watering .hero-icon-wrap{background:rgba(14,165,233,.15);border-color:var(--water-blue);color:var(--water-blue)}
.ripple-ring{position:absolute;inset:-8px;border-radius:50%;border:2px solid var(--water-blue);opacity:0;pointer-events:none}
.hero-card.is-watering .ripple-ring{animation:ripple 2s infinite cubic-bezier(0,.2,.8,1)}
@keyframes ripple{0%{transform:scale(.9);opacity:.8}100%{transform:scale(1.4);opacity:0}}
.hero-status-title{font-size:1.35rem;font-weight:700;letter-spacing:-.01em}
.hero-badge{display:inline-flex;align-items:center;gap:6px;padding:4px 12px;border-radius:var(--radius-full);font-size:.8rem;font-weight:600;background:var(--card-subtle);border:1px solid var(--border);color:var(--text-muted)}
.hero-badge.active{background:rgba(14,165,233,.15);border-color:rgba(14,165,233,.3);color:var(--water-blue)}
.mode-list{display:grid;grid-template-columns:repeat(auto-fit,minmax(120px,1fr));background:var(--card-subtle);border:1px solid var(--border);border-radius:var(--radius-md);padding:4px;gap:4px;width:100%}
.mode-btn{padding:10px 8px;border:1px solid transparent;background:transparent;color:var(--text-muted);font-size:.85rem;font-weight:600;border-radius:10px;cursor:pointer;display:flex;align-items:center;justify-content:center;gap:6px;transition:var(--transition);word-break:break-word}
.mode-btn.active{background:var(--card-bg);color:var(--text-main);box-shadow:var(--shadow-sm);border-color:var(--accent)}
.mode-description{font-size:.8rem;color:var(--text-muted);text-align:center;line-height:1.4;margin-top:4px}
.soil-main{display:flex;flex-direction:column;gap:16px}
.average-moisture-box{display:flex;align-items:center;justify-content:space-between;padding:16px;background:var(--card-subtle);border-radius:var(--radius-md);border:1px solid var(--border)}
.moisture-val-group{display:flex;flex-direction:column}
.moisture-percent-large{font-size:2.5rem;font-weight:800;letter-spacing:-.03em;line-height:1}
.moisture-state-chip{display:inline-flex;align-items:center;gap:4px;font-size:.75rem;font-weight:700;padding:3px 10px;border-radius:var(--radius-full);margin-top:6px;width:fit-content}
.state-dry{background:rgba(245,158,11,.15);color:var(--warning);border:1px solid rgba(245,158,11,.3)}
.state-optimal{background:rgba(16,185,129,.15);color:var(--accent);border:1px solid rgba(16,185,129,.3)}
.state-wet{background:rgba(14,165,233,.15);color:var(--water-blue);border:1px solid rgba(14,165,233,.3)}
.moisture-scale{display:flex;flex-direction:column;gap:6px}
.scale-bar-track{height:10px;background:var(--card-subtle);border-radius:var(--radius-full);overflow:hidden;position:relative;border:1px solid var(--border)}
.scale-bar-fill{height:100%;width:0;border-radius:var(--radius-full);transition:width .6s cubic-bezier(.4,0,.2,1),background-color .4s;background:var(--accent)}
.scale-markers{display:flex;justify-content:space-between;font-size:.7rem;color:var(--text-dim);font-weight:500;padding:0 2px}
.scale-markers span.active-threshold{color:var(--text-muted);font-weight:700}
.sensors-grid{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-top:4px}
.sensor-item{background:var(--card-subtle);border:1px solid var(--border);border-radius:var(--radius-md);padding:12px;display:flex;flex-direction:column;gap:6px}
.sensor-label{font-size:.75rem;color:var(--text-dim);font-weight:600}
.sensor-val{font-size:1.25rem;font-weight:700}
.sensor-adc{font-size:.7rem;color:var(--text-dim)}
.mini-progress{height:4px;background:rgba(255,255,255,.05);border-radius:2px;overflow:hidden;margin-top:2px}
.mini-fill{height:100%;width:0;background:var(--accent);border-radius:2px;transition:width .4s}
.climate-grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.climate-box{background:var(--card-subtle);border:1px solid var(--border);border-radius:var(--radius-md);padding:16px;display:flex;align-items:center;gap:14px}
.climate-icon-wrap{width:44px;height:44px;border-radius:12px;display:flex;align-items:center;justify-content:center;font-size:20px}
.temp-icon{background:rgba(245,158,11,.12);color:var(--warning)}
.hum-icon{background:rgba(14,165,233,.12);color:var(--water-blue)}
.climate-info p{font-size:.75rem;color:var(--text-dim);font-weight:500}
.climate-info h3{font-size:1.35rem;font-weight:700;letter-spacing:-.02em}
.control-section{display:flex;flex-direction:column;gap:14px}
.duration-chips{display:flex;gap:8px;overflow-x:auto;padding-bottom:2px;scrollbar-width:none}
.duration-chips::-webkit-scrollbar{display:none}
.chip{background:var(--card-subtle);border:1px solid var(--border);color:var(--text-muted);padding:8px 14px;border-radius:var(--radius-full);font-size:.8rem;font-weight:600;cursor:pointer;white-space:nowrap;transition:var(--transition)}
.chip.active{background:var(--card-bg);border-color:var(--accent);color:var(--accent);box-shadow:0 0 12px var(--accent-glow)}
.slider-row{display:flex;align-items:center;gap:12px}
.slider-row input[type=range]{flex:1;height:6px;border-radius:3px;accent-color:var(--accent);background:var(--card-subtle);cursor:pointer}
.duration-display{min-width:60px;font-size:.85rem;font-weight:700;color:var(--text-main);text-align:right}
.action-btn{width:100%;padding:15px;border:none;border-radius:var(--radius-md);font-size:1rem;font-weight:700;cursor:pointer;display:flex;align-items:center;justify-content:center;gap:10px;transition:var(--transition);box-shadow:var(--shadow-sm)}
.btn-start{background:linear-gradient(135deg,#10b981,#059669);color:#fff;box-shadow:0 4px 14px var(--accent-glow)}
.btn-start:hover{transform:translateY(-2px);box-shadow:0 6px 20px var(--accent-glow)}
.btn-stop{background:linear-gradient(135deg,#ef4444,#dc2626);color:#fff;box-shadow:0 4px 14px var(--danger-glow)}
.btn-stop:hover{transform:translateY(-2px);box-shadow:0 6px 20px var(--danger-glow)}
.btn-ghost{background:var(--card-subtle);color:var(--text-muted);border:1px solid var(--border);padding:11px;font-size:.85rem}
.action-btn:active{transform:translateY(0)}
.system-info-list{display:flex;flex-direction:column;gap:10px;font-size:.8rem}
.info-row{display:flex;justify-content:space-between;align-items:center;padding:6px 0;border-bottom:1px solid var(--border)}
.info-row:last-child{border-bottom:none}
.info-key{color:var(--text-dim);font-weight:500;display:flex;align-items:center;gap:6px}
.info-val{color:var(--text-muted);font-weight:600;max-width:60%;text-align:right;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.modal-backdrop{position:fixed;inset:0;background:rgba(0,0,0,.65);backdrop-filter:blur(4px);display:flex;align-items:center;justify-content:center;padding:20px;z-index:100;opacity:0;pointer-events:none;transition:opacity .25s}
.modal-backdrop.open{opacity:1;pointer-events:auto}
.modal{background:var(--card-bg);border:1px solid var(--border);border-radius:var(--radius-lg);padding:24px;width:100%;max-width:440px;box-shadow:var(--shadow-md);display:flex;flex-direction:column;gap:16px;transform:translateY(12px);transition:transform .25s}
.modal-backdrop.open .modal{transform:translateY(0)}
.modal-header{display:flex;align-items:center;justify-content:space-between}
.modal-header h3{font-size:1.1rem;font-weight:700}
.form-group{display:flex;flex-direction:column;gap:6px}
.form-group label{font-size:.8rem;color:var(--text-dim);font-weight:600}
.form-input{background:var(--card-subtle);border:1px solid var(--border);color:var(--text-main);padding:10px 14px;border-radius:var(--radius-md);font-size:.9rem;outline:none;transition:var(--transition)}
.form-input:focus{border-color:var(--accent);box-shadow:0 0 0 3px var(--accent-glow)}
.toast-container{position:fixed;bottom:24px;left:50%;transform:translateX(-50%);display:flex;flex-direction:column;gap:8px;z-index:200;pointer-events:none}
.toast{background:var(--card-bg);color:var(--text-main);border:1px solid var(--border);border-radius:var(--radius-full);padding:10px 20px;font-size:.85rem;font-weight:600;box-shadow:var(--shadow-md);display:flex;align-items:center;gap:8px;animation:toastIn .3s ease,toastOut .3s ease 2.7s forwards}
@keyframes toastIn{from{opacity:0;transform:translateY(16px)}to{opacity:1;transform:translateY(0)}}
@keyframes toastOut{from{opacity:1;transform:translateY(0)}to{opacity:0;transform:translateY(16px)}}
.alert-banner{background:rgba(239,68,68,.12);border:1px solid rgba(239,68,68,.3);color:var(--danger);padding:12px 16px;border-radius:var(--radius-md);font-size:.8rem;font-weight:600;display:flex;align-items:center;gap:10px}
.alert-banner.warn{background:rgba(245,158,11,.12);border-color:rgba(245,158,11,.35);color:var(--warning)}
.mm-list{display:flex;flex-direction:column;gap:8px;margin-bottom:12px}
.mm-row{display:flex;align-items:center;justify-content:space-between;gap:10px;background:var(--card-subtle);border:1px solid var(--border);border-radius:var(--radius-md);padding:10px 12px}
.mm-row.active{border-color:var(--accent)}
.mm-info{min-width:0;flex:1}
.mm-name{font-weight:700;font-size:.9rem}
.mm-sum{font-size:.72rem;color:var(--text-dim);line-height:1.35}
.mm-btns{display:flex;gap:6px}
.mm-btn{background:var(--card-bg);border:1px solid var(--border);color:var(--text-muted);border-radius:var(--radius-full);padding:6px 12px;font-size:.75rem;font-weight:600;cursor:pointer}
.mm-btn.del{color:var(--danger)}
.mm-actions{display:flex;flex-direction:column;gap:8px}
.ed-box{display:flex;flex-direction:column;gap:8px;padding:12px;background:var(--card-subtle);border:1px solid var(--border);border-radius:var(--radius-md)}
.ed-row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.ed-row .form-input{flex:1;min-width:90px}
.ed-check{display:flex;align-items:center;gap:8px;font-size:.85rem;font-weight:600;cursor:pointer}
.ed-hint{font-size:.7rem;color:var(--text-dim);line-height:1.35}
.wk-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(68px,1fr));gap:8px;margin-top:12px}
.wk-day{background:var(--card-subtle);border:1px solid var(--border);border-radius:var(--radius-md);padding:8px 4px;text-align:center;font-size:.72rem;color:var(--text-muted)}
.wk-day b{display:block;font-size:.8rem;color:var(--text-main)}
.wk-ico{font-size:1.3rem;line-height:1.6}
.wx-top{display:flex;gap:10px;flex-wrap:wrap;font-size:.8rem;color:var(--text-muted);font-weight:600}
.wx-top span{background:var(--card-subtle);border:1px solid var(--border);border-radius:var(--radius-full);padding:4px 12px}
</style>
</head>
<body>
<div class="container">
  <header>
    <div class="brand">
      <div class="logo-icon">🌱</div>
      <div class="brand-text"><h1>Умный полив</h1><p>ESP32-C3 SuperMini</p></div>
    </div>
    <div class="header-actions">
      <div class="status-pill" id="statusPill" title="Статус подключения">
        <div class="status-dot offline" id="statusDot"></div><span id="statusText">Офлайн</span>
      </div>
      <button class="icon-btn" id="themeBtn" title="Сменить тему">
        <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="5"></circle><line x1="12" y1="1" x2="12" y2="3"></line><line x1="12" y1="21" x2="12" y2="23"></line><line x1="4.22" y1="4.22" x2="5.64" y2="5.64"></line><line x1="18.36" y1="18.36" x2="19.78" y2="19.78"></line><line x1="1" y1="12" x2="3" y2="12"></line><line x1="21" y1="12" x2="23" y2="12"></line><line x1="4.22" y1="19.78" x2="5.64" y2="18.36"></line><line x1="18.36" y1="5.64" x2="19.78" y2="4.22"></line></svg>
      </button>
      <button class="icon-btn" id="settingsBtn" title="Настройки">
        <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="3"></circle><path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 0 1 0 2.83 2 2 0 0 1-2.83 0l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 0 1-2 2 2 2 0 0 1-2-2v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 0 1-2.83 0 2 2 0 0 1 0-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 0 1-2-2 2 2 0 0 1 2-2h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 0 1 0-2.83 2 2 0 0 1 2.83 0l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 0 1 2-2 2 2 0 0 1 2 2v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 0 1 2.83 0 2 2 0 0 1 0 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9a1.65 1.65 0 0 0 1.51 1H21a2 2 0 0 1 2 2 2 2 0 0 1-2 2h-.09a1.65 1.65 0 0 0-1.51 1z"></path></svg>
      </button>
    </div>
  </header>
 
  <div class="alert-banner" id="sensorFaultBanner" style="display:none">
    <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M10.29 3.86L1.82 18a2 2 0 0 0 1.71 3h16.94a2 2 0 0 0 1.71-3L13.71 3.86a2 2 0 0 0-3.42 0z"></path><line x1="12" y1="9" x2="12" y2="13"></line><line x1="12" y1="17" x2="12.01" y2="17"></line></svg>
    <div>Сбой датчиков почвы! Проверьте подключение HW-390 (GPIO 4, 3, 1).</div>
  </div>
  <div class="alert-banner warn" id="outageBanner" style="display:none">
    <span>⚠️</span>
    <div>Нет связи Wi-Fi (возможно, нет света). Автоматика на паузе, клапан может не открыться. Когда связь вернётся, плата сама отправит команду OFF.</div>
  </div>
 
  <div class="alert-banner warn" id="heatBanner" style="display:none">
    <span>🔥</span>
    <div id="heatText"></div>
  </div>
 
  <div class="card hero-card" id="heroCard">
    <div class="hero-icon-wrap" id="heroIconWrap">
      <div class="ripple-ring"></div>
      <svg id="heroWaterIcon" width="38" height="38" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M12 2.69l5.66 5.66a8 8 0 1 1-11.31 0z"></path></svg>
    </div>
    <div>
      <div class="hero-status-title" id="wateringTitle">Полив выключен</div>
      <div style="margin-top:6px"><span class="hero-badge" id="wateringModeBadge">Режим</span></div>
    </div>
    <div class="mode-list" id="modeList"></div>
    <div class="mode-description" id="modeDescription">Загрузка режимов...</div>
  </div>
 
  <div class="card">
    <div class="card-title"><span>Режимы</span><span id="modeCountText" style="font-size:.75rem">—</span></div>
    <div class="mm-list" id="modeManage"></div>
    <div class="mm-actions">
      <button class="action-btn btn-start" id="btnNewMode" onclick="openEditor('new')">＋ Создать режим</button>
      <button class="action-btn btn-ghost" onclick="exportModes()">⬇ Скачать копию режимов</button>
      <label class="action-btn btn-ghost" style="cursor:pointer">⬆ Загрузить копию режимов<input type="file" id="importFile" accept=".json,application/json" hidden onchange="importModes(this)"></label>
    </div>
  </div>
 
  <div class="card">
    <div class="card-title">
      <span>Влажность почвы (HW-390)</span>
      <span id="soilAvgBadge" class="moisture-state-chip state-optimal">Оптимально</span>
    </div>
    <div class="soil-main">
      <div class="average-moisture-box">
        <div class="moisture-val-group">
          <span class="sensor-label">Средняя влажность</span>
          <div class="moisture-percent-large" id="avgMoistureVal">0%</div>
        </div>
        <div style="text-align:right">
          <div class="sensor-label">Пороги режима</div>
          <div style="font-size:.85rem;font-weight:700;margin-top:4px;color:var(--text-muted)" id="thrText">—</div>
        </div>
      </div>
      <div class="moisture-scale">
        <div class="scale-bar-track"><div class="scale-bar-fill" id="avgMoistureFill"></div></div>
        <div class="scale-markers">
          <span>0% (Сухо)</span>
          <span class="active-threshold" id="markStart">35% Старт</span>
          <span class="active-threshold" id="markStop">55% Стоп</span>
          <span>100% (Влажно)</span>
        </div>
      </div>
      <div class="sensors-grid">
        <div class="sensor-item"><span class="sensor-label">Датчик 1 (G4)</span><div class="sensor-val" id="soil1Percent">--%</div><div class="sensor-adc" id="soil1Adc">ADC: ----</div><div class="mini-progress"><div class="mini-fill" id="soil1Bar"></div></div></div>
        <div class="sensor-item"><span class="sensor-label">Датчик 2 (G3)</span><div class="sensor-val" id="soil2Percent">--%</div><div class="sensor-adc" id="soil2Adc">ADC: ----</div><div class="mini-progress"><div class="mini-fill" id="soil2Bar"></div></div></div>
        <div class="sensor-item"><span class="sensor-label">Датчик 3 (G1)</span><div class="sensor-val" id="soil3Percent">--%</div><div class="sensor-adc" id="soil3Adc">ADC: ----</div><div class="mini-progress"><div class="mini-fill" id="soil3Bar"></div></div></div>
      </div>
    </div>
  </div>
 
  <div class="card">
    <div class="card-title">
      <span>Микроклимат (AHT10)</span>
      <span id="ahtStatusChip" style="font-size:.75rem;color:var(--accent);font-weight:600">I2C активен</span>
    </div>
    <div class="climate-grid">
      <div class="climate-box">
        <div class="climate-icon-wrap temp-icon"><svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M14 14.76V3.5a2.5 2.5 0 0 0-5 0v11.26a4.5 4.5 0 1 0 5 0z"></path></svg></div>
        <div class="climate-info"><p>Температура</p><h3 id="tempVal">-- °C</h3></div>
      </div>
      <div class="climate-box">
        <div class="climate-icon-wrap hum-icon"><svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 2.69l5.66 5.66a8 8 0 1 1-11.31 0z"></path></svg></div>
        <div class="climate-info"><p>Влажность воздуха</p><h3 id="humVal">-- %</h3></div>
      </div>
    </div>
  </div>
 
  <div class="card">
    <div class="card-title"><span>Погода и солнце</span><span id="wxNote" style="font-size:.75rem">—</span></div>
    <div class="wx-top"><span id="sunriseText">🌅 —</span><span id="sunsetText">🌇 —</span></div>
    <div class="wk-grid" id="wxWeek"></div>
  </div>
 
  <div class="card">
    <div class="card-title">
      <span>Управление клапаном</span>
      <span style="font-size:.75rem;color:var(--text-dim)">Ручной режим</span>
    </div>
    <div class="control-section">
      <div style="font-size:.8rem;color:var(--text-muted);font-weight:500">Длительность полива:</div>
      <div class="duration-chips">
        <button class="chip" onclick="setDurationPreset(15)">15 сек</button>
        <button class="chip active" onclick="setDurationPreset(30)">30 сек</button>
        <button class="chip" onclick="setDurationPreset(60)">1 мин</button>
        <button class="chip" onclick="setDurationPreset(120)">2 мин</button>
        <button class="chip" onclick="setDurationPreset(300)">5 мин</button>
        <button class="chip" onclick="setDurationPreset(600)">10 мин</button>
      </div>
      <div class="slider-row">
        <input type="range" id="durationSlider" min="5" max="600" step="5" value="30" oninput="onDurationSliderChange(this.value)">
        <div class="duration-display" id="durationDisplay">30 сек</div>
      </div>
      <button class="action-btn btn-start" id="btnAction" onclick="handleActionButtonClick()">
        <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5"><polygon points="5 3 19 12 5 21 5 3"></polygon></svg>
        <span id="btnActionText">Запустить полив</span>
      </button>
    </div>
  </div>
 
  <div class="card">
    <div class="card-title"><span>Статус системы</span></div>
    <div class="system-info-list">
      <div class="info-row"><span class="info-key">🕒 Время платы:</span><span class="info-val" id="timeText">—</span></div>
      <div class="info-row"><span class="info-key">⏭️ Следующий полив:</span><span class="info-val" id="nextText">—</span></div>
      <div class="info-row"><span class="info-key">📋 Последнее событие:</span><span class="info-val" id="lastEventText">Загрузка...</span></div>
      <div class="info-row"><span class="info-key">⏱️ Защита по времени:</span><span class="info-val">Максимум 10 мин</span></div>
      <div class="info-row"><span class="info-key">🛡️ Защита от сбоя:</span><span class="info-val">3 плохих замера</span></div>
      <div class="info-row"><span class="info-key">🔌 Реле клапана:</span><span class="info-val">CR-NAC100 (220V NC)</span></div>
    </div>
  </div>
</div>
 
<div class="modal-backdrop" id="settingsModal">
  <div class="modal">
    <div class="modal-header">
      <h3>Настройки</h3>
      <button class="icon-btn" onclick="toggleSettingsModal(false)">✕</button>
    </div>
    <div class="form-group">
      <label for="espHostInput">Адрес ESP32 (IP или домен):</label>
      <input type="text" id="espHostInput" class="form-input" placeholder="http://192.168.1.120 или оставьте пустым">
      <span style="font-size:.7rem;color:var(--text-dim)">Оставьте пустым, если страница загружена напрямую с ESP32.</span>
    </div>
    <div class="form-group">
      <label for="pollIntervalInput">Интервал опроса:</label>
      <select id="pollIntervalInput" class="form-input">
        <option value="1000">1 секунда</option>
        <option value="2000" selected>2 секунды</option>
        <option value="5000">5 секунд</option>
      </select>
    </div>
    <div class="form-group">
      <label style="display:flex;align-items:center;gap:8px;cursor:pointer">
        <input type="checkbox" id="demoModeCheckbox" onchange="toggleDemoMode(this.checked)">
        <span>Демо-режим (эмуляция датчиков)</span>
      </label>
      <span style="font-size:.7rem;color:var(--text-dim)">Для проверки интерфейса без контроллера.</span>
    </div>
    <div class="form-group">
      <label for="heatInput">Предупреждение о жаре, °C (0 = выключено):</label>
      <input type="number" id="heatInput" class="form-input" min="0" max="60" value="35">
      <span style="font-size:.7rem;color:var(--text-dim)">По датчику AHT10: экран включится и покажет HEAT. Датчик нужно держать в тени.</span>
    </div>
    <button class="action-btn btn-ghost" onclick="resetModes()">Вернуть стандартные режимы</button>
    <button class="action-btn btn-start" onclick="saveSettings()">Сохранить настройки</button>
  </div>
</div>
 
<div class="modal-backdrop" id="editorModal">
  <div class="modal" style="max-height:92vh;overflow-y:auto">
    <div class="modal-header">
      <h3 id="editorTitle">Режим</h3>
      <button class="icon-btn" onclick="closeEditor()">✕</button>
    </div>
    <div class="form-group">
      <label for="edName">Название (до 12 символов, латиница/цифры, видно на экране платы)</label>
      <input type="text" id="edName" class="form-input" maxlength="12" oninput="this.value=this.value.replace(/[^A-Za-z0-9 _+\-]/g,'')">
    </div>
    <div class="form-group">
      <label for="edTrigger">Когда проверять</label>
      <select id="edTrigger" class="form-input" onchange="toggleEditorFields()">
        <option value="1">Постоянно, по датчикам почвы</option>
        <option value="2">По времени (до 3 запусков в день)</option>
      </select>
    </div>
    <div class="ed-box" id="edTimeBox">
      <div class="ed-hint">Время запуска (до 3 раз в день):</div>
      <div class="ed-row">
        <select id="edK0" class="form-input" onchange="toggleEditorFields()"><option value="x">— не используется</option><option value="0">По часам</option><option value="1">Восход ± мин</option><option value="2">Закат ± мин</option></select>
        <input type="time" id="edT0" class="form-input">
        <input type="number" id="edO0" class="form-input" min="-120" max="120" step="5" value="0" placeholder="± мин">
      </div>
      <div class="ed-row">
        <select id="edK1" class="form-input" onchange="toggleEditorFields()"><option value="x">— не используется</option><option value="0">По часам</option><option value="1">Восход ± мин</option><option value="2">Закат ± мин</option></select>
        <input type="time" id="edT1" class="form-input">
        <input type="number" id="edO1" class="form-input" min="-120" max="120" step="5" value="0" placeholder="± мин">
      </div>
      <div class="ed-row">
        <select id="edK2" class="form-input" onchange="toggleEditorFields()"><option value="x">— не используется</option><option value="0">По часам</option><option value="1">Восход ± мин</option><option value="2">Закат ± мин</option></select>
        <input type="time" id="edT2" class="form-input">
        <input type="number" id="edO2" class="form-input" min="-120" max="120" step="5" value="0" placeholder="± мин">
      </div>
      <div class="ed-hint">Для восхода и заката число — смещение в минутах: минус = раньше (закат −60 = за час до заката), плюс = позже (восход +60 = через час после восхода).</div>
      <div class="ed-row">
        <label for="edDur" style="font-size:.8rem;color:var(--text-dim);font-weight:600">Длительность полива, мин (0.5–10):</label>
        <input type="number" id="edDur" class="form-input" min="0.5" max="10" step="0.5" value="5">
      </div>
    </div>
    <div class="ed-box">
      <label class="ed-check"><input type="checkbox" id="edSoil" onchange="toggleEditorFields()"> Учитывать влажность почвы</label>
      <div class="ed-row">
        <input type="number" id="edS0" class="form-input" min="0" max="100" value="35">
        <input type="number" id="edS1" class="form-input" min="0" max="100" value="55">
      </div>
      <div class="ed-hint" id="edSoilHint"></div>
    </div>
    <div class="ed-box">
      <label class="ed-check"><input type="checkbox" id="edWx"> Учитывать погоду (дождь, заморозки, сильный ветер)</label>
      <label class="ed-check"><input type="checkbox" id="edHb"> Не поливать при жаре (порог — в настройках)</label>
    </div>
    <div class="ed-box">
      <label class="ed-check"><input type="checkbox" id="edWin" onchange="toggleEditorFields()"> Разрешённое время (в остальное время не поливать)</label>
      <div class="ed-row">
        <input type="time" id="edW0" class="form-input" value="05:00">
        <input type="time" id="edW1" class="form-input" value="09:00">
      </div>
      <div class="ed-hint">Например, 05:00–09:00: полив только утром, в жару не включится.</div>
    </div>
    <div class="form-group">
      <label for="edAo">После отключения света / Wi-Fi</label>
      <select id="edAo" class="form-input">
        <option value="0">Продолжить этот режим</option>
        <option value="1">Перейти в ручной режим</option>
      </select>
    </div>
    <button class="action-btn btn-start" onclick="saveEditor()">Сохранить режим</button>
  </div>
</div>
 
<div class="toast-container" id="toastContainer"></div>
 
<script>
const DEMO_MODES = [
  {i:0,n:'Manual',t:0,times:[],dur:300,soil:0,s0:0,s1:0,wx:0,win:0,w0:0,w1:0,ao:0},
  {i:1,n:'Auto',t:1,times:[],dur:300,soil:1,s0:35,s1:55,wx:1,win:0,w0:0,w1:0,ao:0},
  {i:2,n:'Morn+Eve',t:2,times:[420,1080],dur:300,soil:1,s0:45,s1:60,wx:1,win:0,w0:0,w1:0,ao:0}
];
 
const state = {
  modes: [], modeId: 0, modeName: '', manual: true,
  watering: false,
  soilRaw: [0,0,0], soilPercent: [0,0,0], soilAverage: 0,
  temperature: null, humidity: null, sensorValid: true,
  time: null, next: null, outage: false,
  heat: 35, heatActive: false, forecast: null, sunrise: null, sunset: null,
  lastEvent: 'Подключение...',
  espHost: localStorage.getItem('garden_esp_host') || '',
  pollInterval: parseInt(localStorage.getItem('garden_poll_interval') || '2000', 10),
  isDemo: localStorage.getItem('garden_demo_mode') === 'true',
  wateringSeconds: 30,
  theme: localStorage.getItem('garden_theme') || 'dark',
  manualStopTimeout: null
};
let pollTimer = null;
 
window.addEventListener('DOMContentLoaded', () => {
  document.documentElement.setAttribute('data-theme', state.theme);
  document.getElementById('espHostInput').value = state.espHost;
  document.getElementById('pollIntervalInput').value = state.pollInterval;
  document.getElementById('demoModeCheckbox').checked = state.isDemo;
  document.getElementById('settingsBtn').addEventListener('click', () => toggleSettingsModal(true));
  document.getElementById('themeBtn').addEventListener('click', toggleTheme);
  startPolling();
});
 
function toggleTheme() {
  state.theme = state.theme === 'dark' ? 'light' : 'dark';
  document.documentElement.setAttribute('data-theme', state.theme);
  localStorage.setItem('garden_theme', state.theme);
  showToast('Тема: ' + (state.theme === 'dark' ? 'тёмная' : 'светлая'));
}
function toggleSettingsModal(open) {
  if (open) document.getElementById('heatInput').value = state.heat;
  document.getElementById('settingsModal').classList.toggle('open', open);
}
function saveSettings() {
  let host = document.getElementById('espHostInput').value.trim();
  if (host && !host.startsWith('http://') && !host.startsWith('https://')) host = 'http://' + host;
  if (host.endsWith('/')) host = host.slice(0, -1);
  state.espHost = host;
  localStorage.setItem('garden_esp_host', host);
  state.pollInterval = parseInt(document.getElementById('pollIntervalInput').value, 10);
  localStorage.setItem('garden_poll_interval', state.pollInterval);
  const heat = parseInt(document.getElementById('heatInput').value, 10);
  if (!isNaN(heat) && heat !== state.heat) {
    if (state.isDemo) state.heat = heat;
    else fetch(getApiUrl('/heat?value=' + heat)).then(r => r.json()).then(d => { applyStatus(d); updateUI(); })
      .catch(() => showToast('Не удалось сохранить порог жары'));
  }
  toggleSettingsModal(false);
  showToast('Настройки сохранены');
  startPolling();
}
function toggleDemoMode(enabled) {
  state.isDemo = enabled;
  localStorage.setItem('garden_demo_mode', enabled ? 'true' : 'false');
  showToast(enabled ? 'Демо-режим включен' : 'Демо-режим выключен');
  startPolling();
}
function showToast(message) {
  const c = document.getElementById('toastContainer');
  const t = document.createElement('div');
  t.className = 'toast';
  t.textContent = message;
  c.appendChild(t);
  setTimeout(() => { if (t.parentNode) t.remove(); }, 3000);
}
 
function getApiUrl(path) { return (state.espHost || window.location.origin) + path; }
function startPolling() {
  if (pollTimer) clearInterval(pollTimer);
  fetchStatus();
  pollTimer = setInterval(fetchStatus, state.pollInterval);
}
 
async function fetchStatus() {
  if (state.isDemo) { runDemoSimulation(); updateUI(); return; }
  try {
    const controller = new AbortController();
    const timeoutId = setTimeout(() => controller.abort(), 4000);
    const res = await fetch(getApiUrl('/status'), { signal: controller.signal, headers: { 'Accept': 'application/json' } });
    clearTimeout(timeoutId);
    if (!res.ok) throw new Error('HTTP ' + res.status);
    applyStatus(await res.json());
    setConnectionStatus('online', 'Онлайн');
    updateUI();
  } catch (err) {
    setConnectionStatus('offline', 'Офлайн');
    if (!state.isDemo) document.getElementById('lastEventText').innerText = 'Нет связи с ESP32';
  }
}
 
function applyStatus(d) {
  state.modes = d.modes || [];
  state.modeId = d.modeId || 0;
  state.modeName = d.modeName || '';
  state.manual = d.manual !== undefined ? !!d.manual : state.modeId === 0;
  state.watering = !!d.watering;
  state.soilRaw = d.soilRaw || [0,0,0];
  state.soilPercent = d.soilPercent || [0,0,0];
  state.soilAverage = d.soilAverage !== undefined ? d.soilAverage : 0;
  state.temperature = (d.temperature === null || d.temperature === undefined) ? null : d.temperature;
  state.humidity = (d.humidity === null || d.humidity === undefined) ? null : d.humidity;
  state.sensorValid = d.sensorValid !== undefined ? d.sensorValid : true;
  state.time = d.time || null;
  state.next = d.next || null;
  state.outage = !!d.outage;
  state.heat = d.heat !== undefined ? d.heat : state.heat;
  state.heatActive = !!d.heatActive;
  state.forecast = d.forecast || null;
  state.sunrise = d.sunrise || null;
  state.sunset = d.sunset || null;
  state.lastEvent = d.lastEvent || 'Готово';
}
 
function setConnectionStatus(type, text) {
  document.getElementById('statusDot').className = 'status-dot ' + (state.isDemo ? 'demo' : type);
  document.getElementById('statusText').innerText = state.isDemo ? 'Демо-режим' : text;
}
 
// ---- mode helpers ----
function hm(m) { return String(Math.floor(m / 60)).padStart(2, '0') + ':' + String(m % 60).padStart(2, '0'); }
function durText(s) {
  if (s < 60) return s + ' сек';
  const m = Math.floor(s / 60), r = s % 60;
  return r ? m + 'м ' + r + 'с' : m + ' мин';
}
function slotText(m, i) {
  const k = (m.k && m.k[i]) || 0, o = (m.o && m.o[i]) || 0;
  if (k === 0) return hm(m.times[i]);
  const base = k === 1 ? 'восход' : 'закат';
  return o === 0 ? base : base + (o > 0 ? ' +' : ' −') + Math.abs(o) + ' мин';
}
function slotList(m) { return m.times.map((_, i) => slotText(m, i)).join(', '); }
function modeSummary(m) {
  if (!m) return '';
  if (m.t === 0) return 'Ручное управление: автоматики нет, клапан включается по кнопке на заданное время (макс. 10 мин).';
  let s;
  if (m.t === 1) {
    s = 'По датчикам: старт при влажности ≤ ' + m.s0 + '%, стоп при ≥ ' + m.s1 + '%.';
  } else {
    s = 'По времени: ' + slotList(m) + ' на ' + durText(m.dur) + '.';
    if (m.soil) s += ' Только если почва ≤ ' + m.s0 + '% (останов при ≥ ' + m.s1 + '%).';
  }
  if (m.wx) s += ' Учитывает погоду.';
  if (m.hb) s += ' Не поливает в жару.';
  if (m.win) s += ' Окно: ' + hm(m.w0) + '–' + hm(m.w1) + '.';
  s += m.ao ? ' После отключения света переходит в ручной.' : '';
  return s;
}
function activeModeObj() { return state.modes.find(m => m.i === state.modeId); }
 
function renderModes() {
  const list = document.getElementById('modeList');
  const key = JSON.stringify(state.modes) + '#' + state.modeId;
  if (list.dataset.key === key) return;
  list.dataset.key = key;
  renderManager();
  list.innerHTML = '';
  state.modes.forEach(m => {
    const b = document.createElement('button');
    b.className = 'mode-btn' + (m.i === state.modeId ? ' active' : '');
    b.textContent = (m.t === 0 ? '✋ ' : (m.t === 1 ? '📡 ' : '⏰ ')) + m.n;
    b.onclick = () => selectMode(m.i);
    list.appendChild(b);
  });
}
 
function updateUI() {
  renderModes();
  const am = activeModeObj();
  const heroCard = document.getElementById('heroCard');
  const wateringTitle = document.getElementById('wateringTitle');
  const badge = document.getElementById('wateringModeBadge');
  const btnAction = document.getElementById('btnAction');
  const btnActionText = document.getElementById('btnActionText');
 
  if (state.watering) {
    heroCard.classList.add('is-watering');
    wateringTitle.innerText = 'Идёт полив сада...';
    wateringTitle.style.color = 'var(--water-blue)';
    badge.className = 'hero-badge active';
    badge.innerText = '💧 Клапан открыт';
    btnAction.className = 'action-btn btn-stop';
    btnActionText.innerText = 'Остановить полив';
  } else {
    heroCard.classList.remove('is-watering');
    wateringTitle.innerText = 'Полив выключен';
    wateringTitle.style.color = 'var(--text-main)';
    badge.className = 'hero-badge';
    badge.innerText = 'Режим: ' + (state.modeName || (am ? am.n : '—'));
    btnAction.className = 'action-btn btn-start';
    btnActionText.innerText = 'Запустить полив';
  }
  document.getElementById('modeDescription').innerText = modeSummary(am);
  document.getElementById('outageBanner').style.display = state.outage ? 'flex' : 'none';
  renderWeather();
 
  // thresholds of the active mode
  const usesSoil = am && am.soil;
  const lo = usesSoil ? am.s0 : 35, hi = usesSoil ? am.s1 : 55;
  document.getElementById('thrText').innerText = usesSoil ? (lo + '% 💧 ' + hi + '%') : '— (режим без датчиков)';
  document.getElementById('markStart').innerText = lo + '% Старт';
  document.getElementById('markStop').innerText = hi + '% Стоп';
 
  const avgVal = Math.round(state.soilAverage);
  const avgFill = document.getElementById('avgMoistureFill');
  const avgBadge = document.getElementById('soilAvgBadge');
  document.getElementById('avgMoistureVal').innerText = avgVal + '%';
  avgFill.style.width = Math.min(100, Math.max(0, avgVal)) + '%';
  if (avgVal <= lo) {
    avgBadge.className = 'moisture-state-chip state-dry';
    avgBadge.innerText = 'Сухо (≤' + lo + '%)';
    avgFill.style.backgroundColor = 'var(--warning)';
  } else if (avgVal >= hi) {
    avgBadge.className = 'moisture-state-chip state-wet';
    avgBadge.innerText = 'Влажно (≥' + hi + '%)';
    avgFill.style.backgroundColor = 'var(--water-blue)';
  } else {
    avgBadge.className = 'moisture-state-chip state-optimal';
    avgBadge.innerText = 'Оптимально';
    avgFill.style.backgroundColor = 'var(--accent)';
  }
 
  for (let i = 0; i < 3; i++) {
    const p = state.soilPercent[i] !== undefined ? state.soilPercent[i] : 0;
    const raw = state.soilRaw[i] !== undefined ? state.soilRaw[i] : 0;
    document.getElementById('soil' + (i + 1) + 'Percent').innerText = p + '%';
    document.getElementById('soil' + (i + 1) + 'Adc').innerText = 'ADC: ' + raw;
    const bar = document.getElementById('soil' + (i + 1) + 'Bar');
    bar.style.width = Math.min(100, Math.max(0, p)) + '%';
    bar.style.backgroundColor = p <= lo ? 'var(--warning)' : (p >= hi ? 'var(--water-blue)' : 'var(--accent)');
  }
 
  document.getElementById('sensorFaultBanner').style.display = state.sensorValid ? 'none' : 'flex';
 
  const tempEl = document.getElementById('tempVal'), humEl = document.getElementById('humVal'), ahtChip = document.getElementById('ahtStatusChip');
  if (state.temperature !== null && state.humidity !== null) {
    tempEl.innerText = state.temperature.toFixed(1) + ' °C';
    humEl.innerText = state.humidity.toFixed(1) + ' %';
    ahtChip.innerText = 'I2C активен';
    ahtChip.style.color = 'var(--accent)';
  } else {
    tempEl.innerText = '-- °C';
    humEl.innerText = '-- %';
    ahtChip.innerText = 'Не подключен';
    ahtChip.style.color = 'var(--text-dim)';
  }
 
  document.getElementById('timeText').innerText = state.time || 'нет (ждём NTP)';
  document.getElementById('nextText').innerText = state.next ? ('в ' + state.next + (am ? ' (' + durText(am.dur) + ')' : '')) : '—';
  document.getElementById('lastEventText').innerText = state.lastEvent || '—';
}
 
// ---- actions ----
async function selectMode(id) {
  const m = state.modes.find(x => x.i === id);
  if (state.isDemo) {
    state.modeId = id; state.modeName = m ? m.n : '';
    if (state.watering) state.watering = false;
    state.lastEvent = 'Режим: ' + state.modeName;
    updateUI();
    showToast('Режим: ' + state.modeName);
    return;
  }
  try {
    const res = await fetch(getApiUrl('/mode?id=' + id));
    if (!res.ok) throw new Error(await res.text() || res.statusText);
    applyStatus(await res.json());
    updateUI();
    showToast('Режим: ' + state.modeName);
  } catch (err) {
    showToast('Ошибка смены режима: ' + err.message);
  }
}
 
async function resetModes() {
  if (!confirm('Вернуть стандартные режимы? Все свои режимы будут удалены.')) return;
  if (state.isDemo) {
    state.modes = JSON.parse(JSON.stringify(DEMO_MODES)); state.modeId = 0; updateUI();
    toggleSettingsModal(false);
    return;
  }
  try {
    const res = await fetch(getApiUrl('/modes/reset'));
    if (!res.ok) throw new Error(res.statusText);
    applyStatus(await res.json());
    updateUI();
    toggleSettingsModal(false);
    showToast('Режимы сброшены');
  } catch (err) {
    showToast('Ошибка: ' + err.message);
  }
}
 
function setDurationPreset(seconds) {
  state.wateringSeconds = seconds;
  document.getElementById('durationSlider').value = seconds;
  updateDurationDisplay(seconds);
  highlightChip(seconds);
}
function onDurationSliderChange(val) {
  const seconds = parseInt(val, 10);
  state.wateringSeconds = seconds;
  updateDurationDisplay(seconds);
  highlightChip(seconds);
}
function highlightChip(seconds) {
  const chips = document.querySelectorAll('.duration-chips .chip');
  chips.forEach(c => c.classList.remove('active'));
  const hit = Array.from(chips).find(c => (c.getAttribute('onclick') || '').includes('(' + seconds + ')'));
  if (hit) hit.classList.add('active');
}
function updateDurationDisplay(sec) {
  document.getElementById('durationDisplay').innerText = durText(sec);
}
 
async function handleActionButtonClick() {
  if (state.watering) { stopWatering(); return; }
  if (!state.manual) {
    showToast('Переключаю в ручной режим для полива...');
    await selectMode(0);
  }
  startWatering(state.wateringSeconds);
}
 
async function startWatering(seconds) {
  if (state.isDemo) {
    state.watering = true;
    state.lastEvent = 'Ручной полив запущен на ' + seconds + ' сек';
    updateUI();
    showToast('Полив запущен на ' + seconds + ' сек');
    clearTimeout(state.manualStopTimeout);
    state.manualStopTimeout = setTimeout(() => {
      if (state.watering) { state.watering = false; state.lastEvent = 'Время полива истекло'; updateUI(); showToast('Полив завершён'); }
    }, seconds * 1000);
    return;
  }
  try {
    const res = await fetch(getApiUrl('/water?seconds=' + seconds));
    if (!res.ok) throw new Error((await res.text()) || res.statusText);
    const d = await res.json();
    applyStatus(d);
    updateUI();
    showToast('Полив запущен на ' + seconds + ' сек');
  } catch (err) {
    showToast('Не удалось запустить полив: ' + err.message);
  }
}
 
async function stopWatering() {
  if (state.isDemo) {
    state.watering = false;
    clearTimeout(state.manualStopTimeout);
    state.lastEvent = 'Полив остановлен пользователем';
    updateUI();
    showToast('Полив остановлен');
    return;
  }
  try {
    const res = await fetch(getApiUrl('/stop'));
    if (!res.ok) throw new Error(res.statusText);
    applyStatus(await res.json());
    updateUI();
    showToast('Полив остановлен');
  } catch (err) {
    showToast('Ошибка остановки полива: ' + err.message);
  }
}
 
// ---- mode manager / editor / backup ----
const $ = id => document.getElementById(id);
let editingId = 'new';
 
function renderManager() {
  const box = $('modeManage');
  $('modeCountText').innerText = state.modes.length + ' / 8';
  $('btnNewMode').style.display = state.modes.length >= 8 ? 'none' : 'flex';
  box.innerHTML = '';
  state.modes.forEach(m => {
    const row = document.createElement('div');
    row.className = 'mm-row' + (m.i === state.modeId ? ' active' : '');
    const info = document.createElement('div');
    info.className = 'mm-info';
    const nm = document.createElement('div');
    nm.className = 'mm-name';
    nm.textContent = m.n + (m.i === 0 ? ' (встроенный)' : '') + (m.i === state.modeId ? ' ✓' : '');
    const sm = document.createElement('div');
    sm.className = 'mm-sum';
    sm.textContent = modeSummary(m);
    info.append(nm, sm);
    row.appendChild(info);
    if (m.i !== 0) {
      const btns = document.createElement('div');
      btns.className = 'mm-btns';
      const ed = document.createElement('button');
      ed.className = 'mm-btn';
      ed.textContent = 'Изменить';
      ed.onclick = () => openEditor(m.i);
      const del = document.createElement('button');
      del.className = 'mm-btn del';
      del.textContent = 'Удалить';
      del.onclick = () => deleteMode(m.i);
      btns.append(ed, del);
      row.appendChild(btns);
    }
    box.appendChild(row);
  });
}
 
function timeToMin(s) {
  if (!s) return null;
  const p = s.split(':');
  return parseInt(p[0], 10) * 60 + parseInt(p[1], 10);
}
 
function openEditor(id) {
  editingId = id;
  const m = id === 'new'
    ? { n: '', t: 1, times: [], dur: 300, soil: 1, s0: 35, s1: 55, wx: 1, win: 0, w0: 300, w1: 540, ao: 0 }
    : state.modes.find(x => x.i === id);
  if (!m) return;
  $('editorTitle').innerText = id === 'new' ? 'Новый режим' : 'Изменить режим';
  $('edName').value = m.n;
  $('edTrigger').value = String(m.t === 2 ? 2 : 1);
  for (let k = 0; k < 3; k++) {
    const has = m.times[k] !== undefined;
    const kind = has ? ((m.k && m.k[k]) || 0) : 'x';
    $('edK' + k).value = String(kind);
    $('edT' + k).value = has && kind === 0 ? hm(m.times[k]) : '';
    $('edO' + k).value = has && m.o ? (m.o[k] || 0) : 0;
  }
  $('edHb').checked = !!m.hb;
  $('edDur').value = (m.dur / 60).toFixed(1).replace('.0', '');
  $('edSoil').checked = !!m.soil;
  $('edS0').value = m.s0;
  $('edS1').value = m.s1;
  $('edWx').checked = !!m.wx;
  $('edWin').checked = !!m.win;
  $('edW0').value = hm(m.w0);
  $('edW1').value = hm(m.w1);
  $('edAo').value = String(m.ao ? 1 : 0);
  toggleEditorFields();
  $('editorModal').classList.add('open');
}
 
function closeEditor() { $('editorModal').classList.remove('open'); }
 
function toggleEditorFields() {
  const t = parseInt($('edTrigger').value, 10);
  $('edTimeBox').style.display = t === 2 ? 'flex' : 'none';
  for (let k = 0; k < 3; k++) {
    const kd = $('edK' + k).value;
    $('edT' + k).style.display = kd === '0' ? '' : 'none';
    $('edO' + k).style.display = (kd === '1' || kd === '2') ? '' : 'none';
  }
  const soil = $('edSoil');
  if (t === 1) { soil.checked = true; soil.disabled = true; } else { soil.disabled = false; }
  $('edS0').disabled = !soil.checked;
  $('edS1').disabled = !soil.checked;
  $('edW0').disabled = !$('edWin').checked;
  $('edW1').disabled = !$('edWin').checked;
  $('edSoilHint').innerText = t === 1
    ? 'Первое число: включить полив при влажности ≤ X%. Второе: выключить при ≥ Y%.'
    : 'Первое число: поливать, только если почва сухая (≤ X%). Второе: остановить полив раньше, если почва дошла до Y%.';
}
 
function normMode(m) {
  const num = (v, d) => { v = Number(v); return isNaN(v) ? d : v; };
  return {
    n: String(m.n || 'Mode').replace(/[^A-Za-z0-9 _+\-]/g, '').slice(0, 12) || 'Mode',
    t: num(m.t, 1) === 2 ? 2 : 1,
    times: Array.isArray(m.times) ? m.times.map(Number).filter(v => v >= 0 && v < 1440).slice(0, 3) : [],
    k: Array.isArray(m.k) ? m.k.map(v => [0, 1, 2].includes(Number(v)) ? Number(v) : 0).slice(0, 3) : [],
    o: Array.isArray(m.o) ? m.o.map(v => Math.max(-120, Math.min(120, Math.round(Number(v) || 0)))).slice(0, 3) : [],
    hb: m.hb ? 1 : 0,
    dur: Math.min(600, Math.max(5, num(m.dur, 300))),
    soil: m.soil ? 1 : 0,
    s0: Math.min(100, Math.max(0, num(m.s0, 35))),
    s1: Math.min(100, Math.max(0, num(m.s1, 55))),
    wx: m.wx ? 1 : 0,
    win: m.win ? 1 : 0,
    w0: Math.min(1439, Math.max(0, num(m.w0, 300))),
    w1: Math.min(1439, Math.max(0, num(m.w1, 540))),
    ao: m.ao ? 1 : 0
  };
}
 
async function postMode(id, raw) {
  const m = normMode(raw);
  if (state.isDemo) {
    if (id === 'new') { m.i = state.modes.length; state.modes.push(m); }
    else { m.i = id; state.modes[id] = m; }
    return;
  }
  const body = new URLSearchParams({
    id: String(id), name: m.n, t: m.t, times: m.times.join(','), dur: m.dur,
    kinds: m.times.map((_, i) => m.k[i] || 0).join(','), offs: m.times.map((_, i) => m.o[i] || 0).join(','), hb: m.hb,
    soil: m.soil, s0: m.s0, s1: m.s1, wx: m.wx, win: m.win, w0: m.w0, w1: m.w1, ao: m.ao
  });
  const res = await fetch(getApiUrl('/modes/save'), { method: 'POST', body });
  if (!res.ok) throw new Error((await res.text()) || res.statusText);
  applyStatus(await res.json());
}
 
async function saveEditor() {
  const name = $('edName').value.replace(/[^A-Za-z0-9 _+\-]/g, '').trim();
  if (!name) { showToast('Введите название (латиница или цифры)'); return; }
  const t = parseInt($('edTrigger').value, 10);
  const times = [], kinds = [], offs = [];
  if (t === 2) {
    for (let k = 0; k < 3; k++) {
      const kd = $('edK' + k).value;
      if (kd === 'x') continue;
      if (kd === '0') {
        const mv = timeToMin($('edT' + k).value);
        if (mv === null) continue;
        times.push(mv); kinds.push(0); offs.push(0);
      } else {
        times.push(0); kinds.push(parseInt(kd, 10));
        offs.push(Math.max(-120, Math.min(120, parseInt($('edO' + k).value, 10) || 0)));
      }
    }
  }
  if (t === 2 && !times.length) { showToast('Укажите хотя бы одно время запуска'); return; }
  const soil = t === 1 ? 1 : ($('edSoil').checked ? 1 : 0);
  const s0 = parseInt($('edS0').value, 10), s1 = parseInt($('edS1').value, 10);
  if (soil && (isNaN(s0) || isNaN(s1) || s0 >= s1)) { showToast('Порог старта должен быть меньше порога остановки'); return; }
  const win = $('edWin').checked ? 1 : 0;
  const w0 = timeToMin($('edW0').value), w1 = timeToMin($('edW1').value);
  if (win && (w0 === null || w1 === null || w0 === w1)) { showToast('Задайте начало и конец разрешённого времени'); return; }
  let dur = Math.round(parseFloat($('edDur').value) * 60);
  if (isNaN(dur)) dur = 300;
  dur = Math.min(600, Math.max(30, dur));
  const m = { n: name, t, times, k: kinds, o: offs, hb: $('edHb').checked ? 1 : 0, dur, soil, s0: isNaN(s0) ? 35 : s0, s1: isNaN(s1) ? 55 : s1,
              wx: $('edWx').checked ? 1 : 0, win, w0: w0 === null ? 300 : w0, w1: w1 === null ? 540 : w1,
              ao: parseInt($('edAo').value, 10) };
  try {
    await postMode(editingId, m);
    closeEditor();
    updateUI();
    showToast('Режим сохранён');
  } catch (err) {
    showToast('Не удалось сохранить: ' + err.message);
  }
}
 
async function deleteMode(id) {
  const m = state.modes.find(x => x.i === id);
  if (!m || !confirm('Удалить режим «' + m.n + '»?')) return;
  if (state.isDemo) {
    state.modes.splice(id, 1);
    state.modes.forEach((x, k) => x.i = k);
    if (state.modeId === id) state.modeId = 0; else if (state.modeId > id) state.modeId--;
    updateUI();
    return;
  }
  try {
    const res = await fetch(getApiUrl('/modes/delete?id=' + id));
    if (!res.ok) throw new Error((await res.text()) || res.statusText);
    applyStatus(await res.json());
    updateUI();
    showToast('Режим удалён');
  } catch (err) {
    showToast('Ошибка удаления: ' + err.message);
  }
}
 
function exportModes() {
  const data = { app: 'garden-watering', version: 1, modes: state.modes.filter(m => m.i !== 0).map(m => normMode(m)) };
  const blob = new Blob([JSON.stringify(data, null, 1)], { type: 'application/json' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = 'garden-modes.json';
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 2000);
  showToast('Копия режимов скачана');
}
 
async function importModes(input) {
  const f = input.files[0];
  input.value = '';
  if (!f) return;
  try {
    const data = JSON.parse(await f.text());
    const list = (data.modes || []).filter(m => m && Number(m.t) !== 0).slice(0, 7);
    if (!list.length) throw new Error('в файле нет режимов');
    if (!confirm('Заменить текущие режимы (кроме Manual) режимами из файла: ' + list.length + ' шт.?')) return;
    if (state.isDemo) {
      state.modes = [state.modes[0]];
      state.modeId = 0;
    } else {
      const r = await fetch(getApiUrl('/modes/clear'));
      if (!r.ok) throw new Error(r.statusText);
      applyStatus(await r.json());
    }
    for (const m of list) await postMode('new', m);
    updateUI();
    showToast('Режимы загружены: ' + list.length);
  } catch (err) {
    showToast('Ошибка загрузки: ' + err.message);
  }
}
 
// ---- weather, sun, heat ----
function wxIcon(c) {
  if (c === 0) return '☀️';
  if (c <= 3) return '⛅';
  if (c === 45 || c === 48) return '🌫️';
  if (c >= 51 && c <= 67) return '🌧️';
  if ((c >= 71 && c <= 77) || c === 85 || c === 86) return '❄️';
  if (c >= 80 && c <= 82) return '🌦️';
  if (c >= 95) return '⛈️';
  return '⛅';
}
function renderWeather() {
  if (state.isDemo && !state.forecast) {
    state.forecast = [29,31,33,36,34,30,28].map((mx, i) => ({ max: mx, min: mx - 8, rain: [10,0,0,5,60,70,20][i], code: [0,1,2,0,61,63,3][i] }));
    state.sunrise = '06:41'; state.sunset = '18:32';
  }
  document.getElementById('sunriseText').innerText = '🌅 Восход ' + (state.sunrise || '—');
  document.getElementById('sunsetText').innerText = '🌇 Закат ' + (state.sunset || '—');
  const box = document.getElementById('wxWeek');
  const f = state.forecast;
  document.getElementById('wxNote').innerText = f ? '7 дней' : 'нет данных';
  box.innerHTML = '';
  if (f) {
    const dn = ['Вс', 'Пн', 'Вт', 'Ср', 'Чт', 'Пт', 'Сб'];
    const today = new Date().getDay();
    f.forEach((d, i) => {
      const el = document.createElement('div');
      el.className = 'wk-day';
      el.innerHTML = '<b>' + (i === 0 ? 'Сегодня' : dn[(today + i) % 7]) + '</b><div class="wk-ico">' + wxIcon(d.code) +
        '</div>' + d.max + '° / ' + d.min + '°<br>💧' + d.rain + '%';
      box.appendChild(el);
    });
  }
  const banner = document.getElementById('heatBanner');
  const txt = document.getElementById('heatText');
  const todayMax = f ? f[0].max : null;
  if (state.heat > 0 && state.heatActive && state.temperature !== null) {
    txt.innerText = 'Жара ' + state.temperature.toFixed(1) + ' °C (порог ' + state.heat + ' °C). Проверьте полив и растения.';
    banner.style.display = 'flex';
  } else if (state.heat > 0 && todayMax !== null && todayMax >= state.heat) {
    txt.innerText = 'Сегодня по прогнозу до ' + todayMax + ' °C (порог ' + state.heat + ' °C).';
    banner.style.display = 'flex';
  } else {
    banner.style.display = 'none';
  }
}
 
// ---- demo ----
function runDemoSimulation() {
  if (!state.modes.length) {
    state.modes = JSON.parse(JSON.stringify(DEMO_MODES));
    state.modeId = 0; state.modeName = 'Manual';
  }
  if (state.soilRaw[0] === 0) {
    state.soilPercent = [42, 40, 44];
    state.soilRaw = [2100, 2150, 2050];
    state.temperature = 23.6;
    state.humidity = 58.4;
  } else {
    if (state.watering) {
      for (let i = 0; i < 3; i++) if (state.soilPercent[i] < 85) { state.soilPercent[i] += 1; state.soilRaw[i] -= 20; }
    } else if (Math.random() > 0.6) {
      for (let i = 0; i < 3; i++) state.soilPercent[i] = Math.max(20, state.soilPercent[i] + (Math.random() > 0.5 ? 0 : -1));
    }
    state.temperature = parseFloat((23.5 + (Math.random() * 0.4 - 0.2)).toFixed(1));
    state.humidity = parseFloat((58.0 + (Math.random() * 0.8 - 0.4)).toFixed(1));
  }
  state.soilAverage = Math.round((state.soilPercent[0] + state.soilPercent[1] + state.soilPercent[2]) / 3);
  const d = new Date();
  state.time = String(d.getHours()).padStart(2, '0') + ':' + String(d.getMinutes()).padStart(2, '0');
  const am = activeModeObj();
  state.next = am && am.t === 2 && am.times.length ? hm(am.times[0]) : null;
  if (am && am.t === 1) {
    if (!state.watering && state.soilAverage <= am.s0) { state.watering = true; state.lastEvent = 'Автополив: почва сухая'; }
    else if (state.watering && state.soilAverage >= am.s1) { state.watering = false; state.lastEvent = 'Автополив: почва увлажнена'; }
  }
}
</script>
</body>
</html>
)rawliteral";
 
