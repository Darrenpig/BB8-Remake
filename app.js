/* UI layer: fixed-step loop, heartbeat, scenario runner, canvas rendering. */
(function () {
  'use strict';

  var B = window.BB8;
  var DT = B.DT;
  var AUTO_END = 11.5;

  var $ = function (sel) { return document.querySelector(sel); };

  var el = {
    stage: $('#stage'),
    phase: $('#phase'),
    stageMode: $('#stageMode'),
    posVal: $('#posVal'),
    yawVal: $('#yawVal'),
    hudPitch: $('#hudPitch'),
    hudSpeed: $('#hudSpeed'),
    hudPwm: $('#hudPwm'),
    hudBatt: $('#hudBatt'),
    thr: $('#thr'),
    thrVal: $('#thrVal'),
    turn: $('#turn'),
    turnVal: $('#turnVal'),
    chkBeat: $('#chkBeat'),
    mode: $('#mode'),
    log: $('#log'),
    btnAuto: $('#btnAuto'),
    autoBar: $('#autoBar'),
    autoPhase: $('#autoPhase'),
    autoClock: $('#autoClock'),
    results: $('#results'),
    checks: $('#checks'),
    metrics: $('#metrics'),
    verdict: $('#verdict'),
    chips: {
      arm: $('[data-chip="arm"]'),
      tilt: $('[data-chip="tilt"]'),
      battery: $('[data-chip="battery"]'),
      comm: $('[data-chip="comm"]'),
      sensor: $('[data-chip="sensor"]'),
      overspeed: $('[data-chip="overspeed"]')
    }
  };

  var chartEls = {
    pitch: { canvas: $('#chPitch'), value: $('#chPitchVal'), min: -40, max: 40, color: '#ff4e22', pos: true },
    speed: { canvas: $('#chSpeed'), value: $('#chSpeedVal'), min: -0.5, max: 1.2, color: '#6cd696', pos: true },
    pwm: { canvas: $('#chPwm'), value: $('#chPwmVal'), min: -1000, max: 1000, color: '#7aa7ff', pos: true },
    batt: { canvas: $('#chBatt'), value: $('#chBattVal'), min: 9, max: 13, color: '#ffb340', pos: false, guide: 10.5 }
  };

  var state = B.createState();
  var history = [];
  var effects = [];
  var auto = null;
  var heartbeat = true;
  var lastHistoryAt = -1;
  var logLines = 0;
  var lastFrame = performance.now();
  var acc = 0;

  var MODE_NAMES = { 0: 'NORMAL', 3: '负重', 5: '原地平衡', 7: '低速' };

  var CHECK_LABELS = {
    telemetry_stream_alive: '遥测流持续输出',
    drive_tracks_speed: '行驶速度跟踪',
    upright_during_drive: '行驶中保持直立',
    disturbance_recovered: '扰动后回正',
    tilt_fault_latched: '倾角故障锁存',
    tilt_stops_motors: '倾角故障停电机',
    battery_fault_latched: '低压故障锁存',
    battery_stops_motors: '低压故障停电机',
    comm_stops_motors: '通信超时停电机',
    rearm_motion_restored: '重新使能恢复运动',
    comm_fault_detected: '通信超时检出',
    comm_fault_cleared: '通信恢复解除',
    no_nan_values: '数值无 NaN'
  };

  /* ---------------------------------- utils --------------------------------- */

  function setText(node, text) {
    if (node && node.textContent !== text) node.textContent = text;
  }

  function fixed(v, digits) {
    var n = Number(v.toFixed(digits));
    return (n === 0 ? 0 : n).toFixed(digits);
  }

  function pad(n, width) {
    var s = String(n);
    while (s.length < width) s = ' ' + s;
    return s;
  }

  function resetWorld() {
    state = B.createState();
    history = [];
    effects = [];
    lastHistoryAt = -1;
    auto = null;
    el.log.innerHTML = '';
    logLines = 0;
    el.results.classList.remove('show');
    el.verdict.className = 'verdict';
    el.verdict.textContent = '未运行';
    el.checks.innerHTML = '<li class="pending">点击「运行 13 项验证场景」开始</li>';
    el.metrics.innerHTML = '';
    el.autoBar.style.width = '0%';
    el.autoPhase.textContent = '未运行';
    el.autoClock.textContent = '0.0 / 11.5 s';
    el.thr.value = '0';
    el.turn.value = '0';
    el.thrVal.textContent = '0';
    el.turnVal.textContent = '0';
    document.body.classList.remove('is-auto');
    el.btnAuto.innerHTML = '<span class="play">▶</span> 运行 13 项验证场景';
    updateChips();
  }

  /* --------------------------------- logging -------------------------------- */

  function appendLine(ev) {
    var line = document.createElement('div');
    line.className = 'line ' + (ev.kind || 'info');
    var t = document.createElement('span');
    t.className = 't';
    t.textContent = pad(ev.t.toFixed(2), 6);
    line.appendChild(t);
    line.appendChild(document.createTextNode(ev.text));
    el.log.appendChild(line);
    logLines++;
    while (logLines > 140) {
      el.log.removeChild(el.log.firstChild);
      logLines--;
    }
    el.log.scrollTop = el.log.scrollHeight;
  }

  function drainEvents() {
    if (!state.events.length) return;
    var evs = state.events.splice(0);
    for (var i = 0; i < evs.length; i++) appendLine(evs[i]);
  }

  /* ---------------------------------- effects -------------------------------- */

  function later(seconds, fn) {
    effects.push({ at: state.t + seconds, fn: fn });
  }

  function runEffects() {
    if (!effects.length) return;
    effects.sort(function (a, b) { return a.at - b.at; });
    while (effects.length && effects[0].at <= state.t + 1e-9) {
      var e = effects.shift();
      e.fn();
    }
  }

  /* --------------------------------- heartbeat ------------------------------- */

  function heartbeatTick() {
    if (auto || !heartbeat || !state.armed) return;
    if (state.t - state.lastCommandAt < 0.1) return;
    if (state.drive.throttle === 0 && state.drive.turn === 0) {
      B.send(state, 'CMD,STOP');
    } else {
      B.send(state, 'CMD,DRIVE,THR=' + state.drive.throttle + ',TURN=' + state.drive.turn);
    }
  }

  /* ------------------------------- auto scenario ----------------------------- */

  function autoPhaseName(tick) {
    if (tick < 1000) return '启动';
    if (tick < 3000) return '待机';
    if (tick < 5000) return '直线行驶';
    if (tick < 6000) return '转向';
    if (tick < 7000) return '停车';
    if (tick < 7200) return '扰动';
    if (tick < 8000) return '回正';
    if (tick < 8200) return '倾角故障';
    if (tick < 9000) return '重新使能';
    if (tick < 9200) return '低压故障';
    if (tick < 10000) return '恢复';
    if (tick < 10700) return '通信丢失';
    return '恢复行驶';
  }

  function startAuto() {
    resetWorld();
    state = B.createState();
    auto = {
      lastTick: -1,
      telemetry0: state.telemetryCount,
      speedSum: 0,
      speedN: 0,
      maxPitchNormal: 0,
      pitchAt7500: null,
      motorAt8500: null,
      faultSeen: { tilt: false, battery: false, comm: false },
      motorAtFault: { tilt: null, battery: null, comm: null },
      faultAt: { tilt: null, battery: null, comm: null },
      commCleared: false,
      nan: false
    };
    document.body.classList.add('is-auto');
    el.btnAuto.innerHTML = '<span class="play">■</span> 停止演示';
    el.results.classList.remove('show');
    el.verdict.className = 'verdict';
    el.verdict.textContent = '运行中';
    el.checks.innerHTML = '<li class="pending">场景运行中，约 11.5 s …</li>';
    el.metrics.innerHTML = '';
    appendLine({ t: 0, kind: 'info', text: '—— 场景开始：完全复刻 bb8ctl.py demo ——' });
  }

  function stopAuto(message) {
    auto = null;
    document.body.classList.remove('is-auto');
    el.btnAuto.innerHTML = '<span class="play">▶</span> 运行 13 项验证场景';
    el.autoPhase.textContent = message || '已停止';
    B.send(state, 'CMD,STOP');
    el.thr.value = '0';
    el.turn.value = '0';
    el.thrVal.textContent = '0';
    el.turnVal.textContent = '0';
  }

  function autoSchedule() {
    var tick = Math.round(state.t * 1000);
    if (tick === auto.lastTick) return;
    auto.lastTick = tick;

    function snd(body) { B.send(state, body); }

    if (tick === 0) {
      snd('CMD,STOP');
      snd('CMD,AUTO,1');
    }
    if (tick % 100 === 0) {
      if (tick === 8200 || tick === 9300) snd('CMD,CLEAR');
      if (tick === 1000 || tick === 8200 || tick === 9300) snd('CMD,ARM');
      if (tick >= 1000 && tick < 3000) snd('CMD,STOP');
      else if (tick >= 3000 && tick < 5000) snd('CMD,DRIVE,THR=40,TURN=0');
      else if (tick >= 5000 && tick < 6000) snd('CMD,DRIVE,THR=20,TURN=30');
      else if (tick >= 6000 && tick < 8200) snd('CMD,STOP');
      else if (tick >= 8200 && tick < 8800) snd('CMD,DRIVE,THR=20,TURN=0');
      else if (tick >= 8800 && tick < 10000) snd('CMD,STOP');
      else if (tick >= 10000 && tick < 10700) { /* 故意静默，触发通信超时 */ }
      else if (tick >= 10700 && tick < 11000) snd('CMD,STOP');
      else if (tick >= 11000) snd('CMD,DRIVE,THR=20,TURN=0');
    }
    if (tick === 7000) state.plant.disturbance = 4.0;
    else if (tick === 7100) state.plant.disturbance = 0;
    else if (tick === 8000) B.forceAttitude(state, 50, 0);
    else if (tick === 8100) B.resetPlant(state);
    else if (tick === 9000) B.setBattery(state, 10.0);
    else if (tick === 9200) B.setBattery(state, 12.0);
  }

  function autoSample() {
    if (!auto) return;
    var tick = Math.round(state.t * 1000);
    var s = B.sensors(state);
    var motorSum = Math.abs(state.motors.left) + Math.abs(state.motors.right);

    if (tick >= 4000 && tick < 5000) {
      auto.speedSum += state.plant.speed;
      auto.speedN++;
    }
    if (tick > 1000 && tick < 7000) {
      auto.maxPitchNormal = Math.max(auto.maxPitchNormal, Math.abs(s.pitchDeg));
    }
    if (tick === 7500) auto.pitchAt7500 = Math.abs(s.pitchDeg);
    if (tick === 8500) auto.motorAt8500 = motorSum;

    ['tilt', 'battery', 'comm'].forEach(function (name) {
      if (state.faults[name] && !auto.faultSeen[name]) {
        auto.faultSeen[name] = true;
        auto.faultAt[name] = tick;
        auto.motorAtFault[name] = motorSum;
      }
    });

    if (tick >= 10710 && !state.faults.comm && state.armed) auto.commCleared = true;
    if (!isFinite(state.plant.speed) || !isFinite(state.plant.pitch) ||
        !isFinite(state.plant.battery)) {
      auto.nan = true;
    }

    if (tick >= 11500) finishAuto();
  }

  function finishAuto() {
    var a = auto;
    if (!a) return;
    auto = null;

    var avgSpeed = a.speedN ? a.speedSum / a.speedN : 0;
    var checks = [
      ['telemetry_stream_alive', state.telemetryCount - a.telemetry0 > 20],
      ['drive_tracks_speed', avgSpeed > 0.25],
      ['upright_during_drive', a.maxPitchNormal < 25],
      ['disturbance_recovered', a.pitchAt7500 !== null && a.pitchAt7500 < 10],
      ['tilt_fault_latched', a.faultSeen.tilt],
      ['tilt_stops_motors', a.faultSeen.tilt && a.motorAtFault.tilt < 0.001],
      ['battery_fault_latched', a.faultSeen.battery],
      ['battery_stops_motors', a.faultSeen.battery && a.motorAtFault.battery < 0.001],
      ['comm_stops_motors', a.faultSeen.comm && a.motorAtFault.comm < 0.001],
      ['rearm_motion_restored', a.motorAt8500 !== null && a.motorAt8500 > 1.0],
      ['comm_fault_detected', a.faultSeen.comm],
      ['comm_fault_cleared', a.commCleared],
      ['no_nan_values', !a.nan]
    ];

    var passed = checks.filter(function (c) { return c[1]; }).length;
    el.checks.innerHTML = '';
    checks.forEach(function (c) {
      var li = document.createElement('li');
      li.className = c[1] ? 'pass' : 'fail';
      li.textContent = CHECK_LABELS[c[0]] || c[0];
      var id = document.createElement('small');
      id.textContent = c[0];
      li.appendChild(id);
      el.checks.appendChild(li);
    });

    el.metrics.innerHTML = '';
    [
      ['平均速度', avgSpeed.toFixed(3) + ' m/s'],
      ['最大俯仰', a.maxPitchNormal.toFixed(3) + '°'],
      ['踢后俯仰', (a.pitchAt7500 === null ? '—' : a.pitchAt7500.toFixed(3) + '°')],
      ['遥测帧数', String(state.telemetryCount - a.telemetry0)],
      ['倾角故障', a.faultAt.tilt === null ? '—' : a.faultAt.tilt + ' ms'],
      ['低压故障', a.faultAt.battery === null ? '—' : a.faultAt.battery + ' ms'],
      ['通信超时', a.faultAt.comm === null ? '—' : a.faultAt.comm + ' ms'],
      ['末位置', state.plant.position.toFixed(3) + ' m']
    ].forEach(function (row) {
      var div = document.createElement('div');
      var dt = document.createElement('dt');
      var dd = document.createElement('dd');
      dt.textContent = row[0];
      dd.textContent = row[1];
      div.appendChild(dt);
      div.appendChild(dd);
      el.metrics.appendChild(div);
    });

    el.verdict.className = 'verdict ' + (passed === checks.length ? 'pass' : 'fail');
    el.verdict.textContent = passed + ' / ' + checks.length + (passed === checks.length ? ' PASS' : ' FAIL');
    el.results.classList.add('show');
    el.autoBar.style.width = '100%';
    el.autoPhase.textContent = passed === checks.length ? '全部通过' : '存在失败项';
    el.autoClock.textContent = '11.5 / 11.5 s';
    document.body.classList.remove('is-auto');
    var box = el.results.getBoundingClientRect();
    if (box.top > window.innerHeight - 80 || box.bottom < 120) {
      el.results.scrollIntoView({ behavior: 'smooth', block: 'center' });
    }
    el.btnAuto.innerHTML = '<span class="play">▶</span> 再跑一次';

    state.drive.throttle = 0;
    state.drive.turn = 0;
    B.send(state, 'CMD,STOP');
    appendLine({ t: state.t, kind: passed === checks.length ? 'ok' : 'err', text: '—— 场景结束：' + passed + '/' + checks.length + ' PASS ——' });
  }

  /* -------------------------------- frame loop ------------------------------- */

  function beforeStep() {
    runEffects();
    if (auto) autoSchedule();
    heartbeatTick();
  }

  function afterStep() {
    if (auto) autoSample();
    if (state.t - lastHistoryAt >= 0.02) {
      lastHistoryAt = state.t;
      var s = B.sensors(state);
      history.push({
        t: state.t,
        pitch: s.pitchDeg,
        speed: state.plant.speed,
        pwm: state.pwm,
        batt: state.plant.battery
      });
      while (history.length && history[0].t < state.t - 13) history.shift();
    }
  }

  function loop(now) {
    var real = Math.max(0, Math.min(0.12, (now - lastFrame) / 1000));
    lastFrame = now;
    acc += real;

    var steps = 0;
    while (acc >= DT && steps < 48) {
      beforeStep();
      B.step(state, DT);
      afterStep();
      acc -= DT;
      steps++;
    }
    if (acc > DT * 48) acc = 0;

    drainEvents();
    draw(now);
    requestAnimationFrame(loop);
  }

  /* --------------------------------- rendering ------------------------------- */

  function updateHud() {
    var s = B.sensors(state);
    setText(el.hudPitch, fixed(s.pitchDeg, 1) + '°');
    setText(el.hudSpeed, fixed(state.plant.speed, 2) + ' m/s');
    setText(el.hudPwm, Math.round(state.pwm).toString());
    setText(el.hudBatt, fixed(state.plant.battery, 2) + ' V');
    setText(el.posVal, fixed(state.plant.position, 2) + ' m');
    setText(el.yawVal, Math.round(state.plant.yaw * 180 / Math.PI) + '°');
    setText(el.stageMode, MODE_NAMES[state.mode] || ('MODE ' + state.mode));
    updateChips();
    updatePhase();
    el.chkBeat.checked = heartbeat;
    setText(el.chkBeat.parentNode.querySelector('span'), heartbeat ? '10 Hz 保活' : '保活已断开');

    setText(chartEls.pitch.value, fixed(s.pitchDeg, 2) + '°');
    setText(chartEls.speed.value, fixed(state.plant.speed, 2) + ' m/s');
    setText(chartEls.pwm.value, Math.round(state.pwm).toString());
    setText(chartEls.batt.value, fixed(state.plant.battery, 2) + ' V');

    if (auto) {
      var pct = Math.min(100, (state.t / AUTO_END) * 100);
      el.autoBar.style.width = pct.toFixed(1) + '%';
      el.autoPhase.textContent = autoPhaseName(Math.round(state.t * 1000));
      el.autoClock.textContent = state.t.toFixed(1) + ' / 11.5 s';
    }
  }

  function updateChips() {
    var arm = el.chips.arm;
    if (state.armed) {
      arm.textContent = 'ARMED';
      arm.classList.add('on');
    } else {
      arm.textContent = 'DISARMED';
      arm.classList.remove('on');
    }
    ['tilt', 'battery', 'comm', 'sensor', 'overspeed'].forEach(function (k) {
      el.chips[k].classList.toggle('on', !!state.faults[k]);
    });
  }

  function updatePhase() {
    var text;
    if (auto) {
      text = '场景运行中 · ' + autoPhaseName(Math.round(state.t * 1000));
    } else if (!state.armed) {
      text = '待上使能 · 发送 $CMD,ARM#';
    } else {
      var mask = B.faultMask(state);
      if (mask) {
        text = '故障停机 · ' + B.faultName(mask);
      } else if (Math.abs(state.plant.speed) > 0.05) {
        text = '行驶中 · 平衡闭环 200 Hz';
      } else {
        text = '平衡保持 · 200 Hz';
      }
    }
    setText(el.phase, text);
  }

  function fitCanvas(canvas) {
    var dpr = Math.min(2, window.devicePixelRatio || 1);
    var w = canvas.clientWidth;
    var h = canvas.clientHeight;
    if (!w || !h) return null;
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
      canvas.width = Math.round(w * dpr);
      canvas.height = Math.round(h * dpr);
    }
    var ctx = canvas.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { ctx: ctx, w: w, h: h };
  }

  function roundRect(ctx, x, y, w, h, r) {
    r = Math.min(r, h / 2, w / 2);
    ctx.beginPath();
    ctx.moveTo(x + r, y);
    ctx.arcTo(x + w, y, x + w, y + h, r);
    ctx.arcTo(x + w, y + h, x, y + h, r);
    ctx.arcTo(x, y + h, x, y, r);
    ctx.arcTo(x, y, x + w, y, r);
    ctx.closePath();
  }

  function drawStage(now) {
    var fit = fitCanvas(el.stage);
    if (!fit) return;
    var ctx = fit.ctx;
    var W = fit.w;
    var H = fit.h;

    var bg = ctx.createLinearGradient(0, 0, 0, H);
    bg.addColorStop(0, '#0c0f15');
    bg.addColorStop(0.62, '#0a0d12');
    bg.addColorStop(1, '#080a0e');
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, W, H);

    var glow = ctx.createRadialGradient(W * 0.5, H * 0.74, 6, W * 0.5, H * 0.74, W * 0.55);
    glow.addColorStop(0, 'rgba(255,78,34,0.10)');
    glow.addColorStop(1, 'rgba(255,78,34,0)');
    ctx.fillStyle = glow;
    ctx.fillRect(0, 0, W, H);

    var floorY = H * 0.8;

    /* perspective floor */
    ctx.save();
    ctx.strokeStyle = 'rgba(242,239,232,0.055)';
    ctx.lineWidth = 1;
    for (var k = -7; k <= 7; k++) {
      ctx.beginPath();
      ctx.moveTo(W * 0.5 + k * W * 0.022, H * 0.44);
      ctx.lineTo(W * 0.5 + k * W * 0.13, floorY + H * 0.2);
      ctx.stroke();
    }
    ctx.beginPath();
    ctx.moveTo(0, floorY);
    ctx.lineTo(W, floorY);
    ctx.strokeStyle = 'rgba(242,239,232,0.14)';
    ctx.stroke();
    ctx.restore();

    /* moving distance ticks */
    var pxPerMeter = Math.min(190, W * 0.2);
    var spacing = 0.25 * pxPerMeter;
    var offset = (-state.plant.position * pxPerMeter) % spacing;
    if (offset > 0) offset -= spacing;
    ctx.save();
    ctx.strokeStyle = 'rgba(242,239,232,0.12)';
    for (var x = offset; x < W + spacing; x += spacing) {
      ctx.beginPath();
      ctx.moveTo(x, floorY + 2);
      ctx.lineTo(x, floorY + (x % (spacing * 4) === 0 ? 14 : 8));
      ctx.stroke();
    }
    ctx.restore();

    var R = Math.min(H * 0.24, W * 0.135, 96);
    var cx = W * 0.5;
    var cy = floorY - R - 6;
    var roll = state.plant.position / R;

    /* shadow */
    ctx.save();
    ctx.translate(cx, floorY + 3);
    ctx.scale(1, 0.17);
    var sg = ctx.createRadialGradient(0, 0, 0, 0, 0, R * 1.15);
    sg.addColorStop(0, 'rgba(0,0,0,0.62)');
    sg.addColorStop(0.65, 'rgba(0,0,0,0.22)');
    sg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = sg;
    ctx.beginPath();
    ctx.arc(0, 0, R * 1.15, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();

    /* attitude arc behind the ball */
    var limit = B.CONFIG.tiltLimitDeg * Math.PI / 180;
    var pitchRad = B.sensors(state).pitchDeg * Math.PI / 180;
    var arcR = R * 1.3;
    ctx.save();
    ctx.lineWidth = 2;
    ctx.strokeStyle = 'rgba(242,239,232,0.14)';
    ctx.beginPath();
    ctx.arc(cx, cy, arcR, -Math.PI / 2 - limit, -Math.PI / 2 + limit);
    ctx.stroke();

    ctx.strokeStyle = 'rgba(255,95,86,0.5)';
    ctx.lineWidth = 2;
    [-limit, limit].forEach(function (a) {
      var ax = cx + Math.cos(-Math.PI / 2 + a) * arcR;
      var ay = cy + Math.sin(-Math.PI / 2 + a) * arcR;
      ctx.beginPath();
      ctx.moveTo(ax, ay);
      ctx.lineTo(cx + Math.cos(-Math.PI / 2 + a) * (arcR + 7),
                 cy + Math.sin(-Math.PI / 2 + a) * (arcR + 7));
      ctx.stroke();
    });

    var needle = -Math.PI / 2 + Math.max(-limit, Math.min(limit, pitchRad));
    ctx.strokeStyle = Math.abs(pitchRad) > limit ? '#ff5f56' : '#ff4e22';
    ctx.lineWidth = 2.5;
    ctx.beginPath();
    ctx.moveTo(cx + Math.cos(needle) * (R * 1.06), cy + Math.sin(needle) * (R * 1.06));
    ctx.lineTo(cx + Math.cos(needle) * (arcR + 2), cy + Math.sin(needle) * (arcR + 2));
    ctx.stroke();
    ctx.restore();

    /* ball */
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, cy, R, 0, Math.PI * 2);
    ctx.clip();

    var base = ctx.createRadialGradient(cx - R * 0.35, cy - R * 0.42, R * 0.15, cx, cy, R * 1.2);
    base.addColorStop(0, '#ffffff');
    base.addColorStop(0.55, '#f1eee7');
    base.addColorStop(1, '#c2beb6');
    ctx.fillStyle = base;
    ctx.fillRect(cx - R, cy - R, R * 2, R * 2);

    ctx.translate(cx, cy);
    ctx.rotate(roll);

    ctx.strokeStyle = 'rgba(70,66,60,0.10)';
    ctx.lineWidth = 1;
    for (var s = -2; s <= 2; s++) {
      ctx.beginPath();
      ctx.ellipse(s * R * 0.34, 0, R * 0.34, R * 0.98, 0, 0, Math.PI * 2);
      ctx.stroke();
    }

    var bands = [-0.56, 0.04, 0.62];
    ctx.fillStyle = '#ff4e22';
    for (var b = 0; b < bands.length; b++) {
      roundRect(ctx, -R * 1.5, bands[b] * R - R * 0.085, R * 3, R * 0.17, R * 0.085);
      ctx.fill();
    }

    ctx.beginPath();
    ctx.arc(-0.52 * R, -0.22 * R, R * 0.085, 0, Math.PI * 2);
    ctx.fill();
    ctx.beginPath();
    ctx.arc(0.46 * R, -0.34 * R, R * 0.055, 0, Math.PI * 2);
    ctx.fill();
    ctx.beginPath();
    ctx.arc(0.34 * R, 0.56 * R, R * 0.062, 0, Math.PI * 2);
    ctx.fill();

    ctx.restore();

    var shade = ctx.createRadialGradient(cx - R * 0.38, cy - R * 0.46, R * 0.1, cx, cy, R * 1.05);
    shade.addColorStop(0, 'rgba(255,255,255,0.30)');
    shade.addColorStop(0.45, 'rgba(255,255,255,0)');
    shade.addColorStop(1, 'rgba(0,0,0,0.32)');
    ctx.fillStyle = shade;
    ctx.beginPath();
    ctx.arc(cx, cy, R, 0, Math.PI * 2);
    ctx.fill();

    ctx.strokeStyle = 'rgba(255,255,255,0.30)';
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    ctx.arc(cx, cy, R - 0.75, 0, Math.PI * 2);
    ctx.stroke();

    /* head: wide dome seated on the shell */
    var headRX = R * 0.64;
    var headRY = R * 0.52;
    var headY = cy - R * 0.82;
    var lean = Math.sin(state.plant.yaw) * R * 0.05;

    ctx.save();
    ctx.translate(cx + lean, headY);

    ctx.beginPath();
    ctx.ellipse(0, 0, headRX, headRY, 0, Math.PI, 0);
    ctx.closePath();
    var hg = ctx.createLinearGradient(0, -headRY, 0, 0);
    hg.addColorStop(0, '#d2d1cd');
    hg.addColorStop(0.5, '#a4a3a0');
    hg.addColorStop(1, '#82817e');
    ctx.fillStyle = hg;
    ctx.fill();

    ctx.save();
    ctx.clip();
    ctx.fillStyle = '#ff4e22';
    ctx.fillRect(-headRX, -headRY * 0.7, headRX * 2, headRY * 0.3);
    ctx.restore();

    ctx.strokeStyle = 'rgba(255,255,255,0.22)';
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    ctx.ellipse(0, 0, headRX, headRY, 0, Math.PI, 0);
    ctx.stroke();

    ctx.fillStyle = 'rgba(10,12,16,0.16)';
    ctx.fillRect(-headRX * 0.92, -1.5, headRX * 1.84, 3);

    ctx.beginPath();
    ctx.fillStyle = '#111318';
    ctx.arc(headRX * 0.42, -headRY * 0.52, headRY * 0.16, 0, Math.PI * 2);
    ctx.fill();
    ctx.beginPath();
    ctx.fillStyle = 'rgba(255,255,255,0.85)';
    ctx.arc(headRX * 0.47, -headRY * 0.58, headRY * 0.045, 0, Math.PI * 2);
    ctx.fill();

    ctx.strokeStyle = 'rgba(242,239,232,0.55)';
    ctx.lineWidth = 1.3;
    ctx.beginPath();
    ctx.moveTo(headRX * 0.02, -headRY * 0.97);
    ctx.lineTo(headRX * 0.16, -headRY * 1.28);
    ctx.stroke();
    ctx.fillStyle = '#ff4e22';
    ctx.beginPath();
    ctx.arc(headRX * 0.16, -headRY * 1.31, headRY * 0.055, 0, Math.PI * 2);
    ctx.fill();

    ctx.restore();

    /* fault tint */
    var mask = B.faultMask(state);
    if (mask) {
      var pulse = 0.10 + 0.05 * Math.sin(now / 160);
      ctx.fillStyle = 'rgba(255,60,50,' + pulse.toFixed(3) + ')';
      ctx.fillRect(0, 0, W, H);
    }
    if (!state.armed) {
      ctx.fillStyle = 'rgba(8,10,14,0.14)';
      ctx.fillRect(0, 0, W, H);
    }
  }

  function drawChart(canvas, opt) {
    var fit = fitCanvas(canvas);
    if (!fit) return;
    var ctx = fit.ctx;
    var W = fit.w;
    var H = fit.h;

    ctx.clearRect(0, 0, W, H);

    ctx.strokeStyle = 'rgba(242,239,232,0.07)';
    ctx.lineWidth = 1;
    for (var i = 1; i <= 3; i++) {
      var y = (H / 4) * i;
      ctx.beginPath();
      ctx.moveTo(0, y);
      ctx.lineTo(W, y);
      ctx.stroke();
    }

    var min = opt.min;
    var max = opt.max;
    var span = max - min;

    if (opt.guide !== undefined) {
      var gy = H - ((opt.guide - min) / span) * H;
      ctx.save();
      ctx.setLineDash([4, 4]);
      ctx.strokeStyle = 'rgba(255,95,86,0.45)';
      ctx.beginPath();
      ctx.moveTo(0, gy);
      ctx.lineTo(W, gy);
      ctx.stroke();
      ctx.restore();
    }

    var t1 = state.t;
    var t0 = t1 - 12;

    function px(t) { return ((t - t0) / 12) * W; }
    function py(v) { return H - ((Math.max(min, Math.min(max, v)) - min) / span) * H; }

    var pts = [];
    for (var k = 0; k < history.length; k++) {
      var h = history[k];
      if (h.t < t0) continue;
      pts.push([px(h.t), py(h[opt.key])]);
    }

    if (pts.length > 1) {
      ctx.beginPath();
      ctx.moveTo(pts[0][0], pts[0][1]);
      for (var p = 1; p < pts.length; p++) ctx.lineTo(pts[p][0], pts[p][1]);

      var grad = ctx.createLinearGradient(0, 0, 0, H);
      grad.addColorStop(0, opt.color + '44');
      grad.addColorStop(1, opt.color + '00');
      ctx.save();
      ctx.lineTo(pts[pts.length - 1][0], H);
      ctx.lineTo(pts[0][0], H);
      ctx.closePath();
      ctx.fillStyle = grad;
      ctx.fill();
      ctx.restore();

      ctx.beginPath();
      ctx.moveTo(pts[0][0], pts[0][1]);
      for (var q = 1; q < pts.length; q++) ctx.lineTo(pts[q][0], pts[q][1]);
      ctx.strokeStyle = opt.color;
      ctx.lineWidth = 1.6;
      ctx.lineJoin = 'round';
      ctx.stroke();

      var last = pts[pts.length - 1];
      ctx.beginPath();
      ctx.fillStyle = opt.color;
      ctx.arc(last[0], last[1], 2.4, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  function draw(now) {
    drawStage(now);
    drawChart(chartEls.pitch.canvas, { key: 'pitch', min: -40, max: 40, color: '#ff4e22' });
    drawChart(chartEls.speed.canvas, { key: 'speed', min: -0.5, max: 1.2, color: '#6cd696' });
    drawChart(chartEls.pwm.canvas, { key: 'pwm', min: -1000, max: 1000, color: '#7aa7ff' });
    drawChart(chartEls.batt.canvas, { key: 'batt', min: 9, max: 13, color: '#ffb340', guide: 10.5 });
    updateHud();
  }

  /* ---------------------------------- events --------------------------------- */

  function guarded(fn) {
    return function (ev) {
      if (auto) return;
      fn(ev);
    };
  }

  $('#btnArm').addEventListener('click', guarded(function () {
    B.send(state, 'CMD,ARM');
  }));

  $('#btnStop').addEventListener('click', guarded(function () {
    B.send(state, 'CMD,STOP');
    el.thr.value = '0';
    el.turn.value = '0';
    el.thrVal.textContent = '0';
    el.turnVal.textContent = '0';
  }));

  $('#btnClear').addEventListener('click', guarded(function () {
    B.send(state, 'CMD,CLEAR');
  }));

  el.thr.addEventListener('input', guarded(function () {
    el.thrVal.textContent = el.thr.value;
    B.send(state, 'CMD,DRIVE,THR=' + el.thr.value + ',TURN=' + el.turn.value);
  }));

  el.turn.addEventListener('input', guarded(function () {
    el.turnVal.textContent = el.turn.value;
    B.send(state, 'CMD,DRIVE,THR=' + el.thr.value + ',TURN=' + el.turn.value);
  }));

  el.chkBeat.addEventListener('change', guarded(function () {
    heartbeat = el.chkBeat.checked;
  }));

  el.mode.addEventListener('change', guarded(function () {
    B.send(state, 'CMD,MODE,' + el.mode.value);
  }));

  document.querySelectorAll('[data-act]').forEach(function (btn) {
    btn.addEventListener('click', guarded(function () {
      var act = btn.getAttribute('data-act');
      if (act === 'kick') {
        state.plant.disturbance = 4.0;
        later(0.1, function () { state.plant.disturbance = 0; });
        appendLine({ t: state.t, kind: 'info', text: '—— 外部扰动：4.0 m/s² / 100 ms ——' });
      } else if (act === 'tilt') {
        B.forceAttitude(state, 50, 0);
        appendLine({ t: state.t, kind: 'info', text: '—— 注入姿态：50° 倾角 ——' });
      } else if (act === 'lowbat') {
        B.setBattery(state, 10.0);
        appendLine({ t: state.t, kind: 'info', text: '—— 电池降到 10.0 V ——' });
      } else if (act === 'okbat') {
        B.setBattery(state, 12.0);
        appendLine({ t: state.t, kind: 'info', text: '—— 电池恢复到 12.0 V ——' });
      } else if (act === 'sensor') {
        state.sensorOk = false;
        appendLine({ t: state.t, kind: 'info', text: '—— 传感器失效 1.5 s ——' });
        later(1.5, function () {
          state.sensorOk = true;
          appendLine({ t: state.t, kind: 'info', text: '—— 传感器恢复 ——' });
        });
      } else if (act === 'upright') {
        B.resetPlant(state);
        B.send(state, 'CMD,CLEAR');
        appendLine({ t: state.t, kind: 'info', text: '—— 扶正复位 + 清故障 ——' });
      }
    }));
  });

  el.btnAuto.addEventListener('click', function () {
    if (auto) {
      stopAuto('已停止');
      return;
    }
    startAuto();
  });

  $('#btnClearLog').addEventListener('click', function () {
    el.log.innerHTML = '';
    logLines = 0;
  });

  document.querySelectorAll('.nav a, .cta a[href^="#"]').forEach(function (a) {
    a.addEventListener('click', function () { /* native smooth scroll */ });
  });

  /* ---------------------------------- boot ---------------------------------- */

  updateChips();
  updatePhase();
  requestAnimationFrame(loop);
})();