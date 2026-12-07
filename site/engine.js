/*
 * BB8 host-side simulation core.
 *
 * Browser port of firmware/core (protocol, safety, PID, balance, app) and
 * firmware/sim (inverted-pendulum plant). The constants, control law and
 * safety policy are kept identical to the C sources so the page can run the
 * same 13-check scenario as `python tools/bb8ctl.py demo`.
 *
 * Pure logic: no DOM access, safe to run under Node for tests.
 */
(function (global) {
  'use strict';

  var DT = 0.005;               /* 200 Hz control loop */
  var DEG = Math.PI / 180;
  var RAD = 180 / Math.PI;
  var PWM_MAX = 1000;

  var CONFIG = {
    tiltLimitDeg: 35.0,
    batteryMinV: 10.5,
    commTimeoutS: 0.5,
    sensorTimeoutS: 0.2,
    speedLimitMps: 2.0,
    telemetryPeriodS: 0.2
  };

  var PLANT = {
    lengthM: 0.5,
    maxAccelMps2: 6.0,
    drag: 2.0,
    motorTauS: 0.05,
    gravity: 9.81,
    yawGainRadS: 2.5,
    pitchDamping: 0.2,
    batteryNominalV: 12.0,
    batteryIdleDrainVs: 0.002,
    batteryFullDrainVs: 0.020
  };

  var FAULT = { NONE: 0, TILT: 1, BATTERY: 2, COMM: 4, SENSOR: 8, OVERSPEED: 16 };

  var FAULT_NAMES = ['TILT', 'BATTERY', 'COMM', 'SENSOR', 'OVERSPEED'];

  function clamp(v, lo, hi) {
    return v < lo ? lo : (v > hi ? hi : v);
  }

  function isFiniteNumber(v) {
    return typeof v === 'number' && isFinite(v);
  }

  /* CRC-8, poly 0x07, init 0x00, no reflection. crc8("123456789") === 0xF4. */
  function crc8(text) {
    var crc = 0;
    for (var i = 0; i < text.length; i++) {
      crc ^= text.charCodeAt(i) & 0xff;
      for (var bit = 0; bit < 8; bit++) {
        crc = (crc & 0x80) ? ((crc << 1) ^ 0x07) & 0xff : (crc << 1) & 0xff;
      }
    }
    return crc;
  }

  function hex2(n) {
    return (n < 16 ? '0' : '') + n.toString(16).toUpperCase();
  }

  function frame(body) {
    return '$' + body + '*' + hex2(crc8(body)) + '#';
  }

  function pid(kp, ki, kd, outMin, outMax, intMin, intMax) {
    return {
      kp: kp, ki: ki, kd: kd,
      outMin: outMin, outMax: outMax,
      intMin: intMin, intMax: intMax,
      integral: 0,
      lastOutput: 0
    };
  }

  function pidStep(p, error, rate, dt) {
    if (!isFiniteNumber(error) || !isFiniteNumber(rate) || !isFiniteNumber(dt)) {
      return 0;
    }
    if (dt <= 0) {
      return p.lastOutput;
    }
    var candidate = clamp(p.integral + error * dt, p.intMin, p.intMax);
    var output = p.kp * error + p.ki * candidate + p.kd * rate;

    if (output > p.outMax && error > 0) {
      candidate = p.integral;
      output = p.kp * error + p.ki * candidate + p.kd * rate;
    } else if (output < p.outMin && error < 0) {
      candidate = p.integral;
      output = p.kp * error + p.ki * candidate + p.kd * rate;
    }

    p.integral = candidate;
    p.lastOutput = clamp(output, p.outMin, p.outMax);
    return p.lastOutput;
  }

  function pidReset(p) {
    p.integral = 0;
    p.lastOutput = 0;
  }

  function createState() {
    return {
      t: 0,
      mode: 0,
      armed: false,
      autoReport: true,
      drive: { throttle: 0, turn: 0 },
      lastCommandAt: -1e9,
      pendingArm: false,
      sensorOk: true,
      faults: { tilt: false, battery: false, comm: false, sensor: false, overspeed: false },
      latched: { tilt: false, battery: false },
      plant: {
        pitch: 0,
        pitchRate: 0,
        speed: 0,
        position: 0,
        yaw: 0,
        yawRate: 0,
        motorLeft: 0,
        motorRight: 0,
        disturbance: 0,
        battery: PLANT.batteryNominalV
      },
      motors: { left: 0, right: 0 },
      pwm: 0,
      accelCmd: 0,
      angleRef: 0,
      targetSpeed: 0,
      telemetryAt: -1e9,
      telemetryCount: 0,
      txCount: 0,
      lastTelemetry: '',
      pids: {
        speed: pid(2.96, 0.20, 0.0, -12, 12, -10, 10),
        angle: pid(1.294, 0.0, 0.2457, -12, 12, -0.1, 0.1)
      },
      events: []
    };
  }

  function emit(st, kind, text) {
    st.events.push({ t: st.t, kind: kind, text: text });
    if (st.events.length > 400) {
      st.events.splice(0, st.events.length - 400);
    }
  }

  function faultMask(st) {
    var mask = 0;
    if (st.faults.tilt) mask |= FAULT.TILT;
    if (st.faults.battery) mask |= FAULT.BATTERY;
    if (st.faults.comm) mask |= FAULT.COMM;
    if (st.faults.sensor) mask |= FAULT.SENSOR;
    if (st.faults.overspeed) mask |= FAULT.OVERSPEED;
    return mask;
  }

  function motionAllowed(st) {
    return st.armed && faultMask(st) === 0;
  }

  function sensors(st) {
    return {
      pitchDeg: st.plant.pitch * RAD,
      gyroDps: st.plant.pitchRate * RAD,
      speedMps: st.plant.speed,
      batteryV: st.plant.battery
    };
  }

  function safetyUpdate(st) {
    var s = sensors(st);
    var prev = faultMask(st);

    if (!isFiniteNumber(s.pitchDeg) || Math.abs(s.pitchDeg) > CONFIG.tiltLimitDeg) {
      st.latched.tilt = true;
    }
    if (!isFiniteNumber(s.batteryV) || s.batteryV < CONFIG.batteryMinV) {
      st.latched.battery = true;
    }

    st.faults.tilt = st.latched.tilt;
    st.faults.battery = st.latched.battery;
    st.faults.comm = st.armed && (st.t - st.lastCommandAt) > CONFIG.commTimeoutS;
    st.faults.sensor = !st.sensorOk;
    st.faults.overspeed = !isFiniteNumber(s.speedMps) ||
      Math.abs(s.speedMps) > CONFIG.speedLimitMps;

    var now = faultMask(st);
    if (now !== prev) {
      if ((now & ~prev) !== 0) {
        emit(st, 'fault', '$ERR,FAULT,' + faultName(now) + '#');
      } else {
        emit(st, 'info', '$OK,FAULT,CLEARED#');
      }
    }
  }

  function faultName(mask) {
    var names = [];
    for (var i = 0; i < FAULT_NAMES.length; i++) {
      if (mask & (1 << i)) names.push(FAULT_NAMES[i]);
    }
    return names.length ? names.join('+') : 'NONE';
  }

  function balanceUpdate(st, s, throttle, turn, dt) {
    var maxSpeed = 1.0;
    var maxAccel = 6.0;
    var maxPwm = PWM_MAX;
    var drag = 2.0;
    var turnGain = 600.0;
    var refLimit = 12.0;
    var gravity = 9.81;

    throttle = clamp(Math.round(throttle), -100, 100);
    turn = clamp(Math.round(turn), -100, 100);

    var targetSpeed = (throttle / 100) * maxSpeed;
    var ffAccel = drag * targetSpeed;
    var ffAngle = Math.atan(ffAccel / gravity) * RAD;

    var speedCorrection = pidStep(st.pids.speed, targetSpeed - s.speedMps, 0, dt);
    var angleRef = clamp(ffAngle + speedCorrection, -refLimit, refLimit);
    var angleCorrection = pidStep(st.pids.angle, s.pitchDeg - angleRef, s.gyroDps, dt);

    st.accelCmd = ffAccel + angleCorrection;
    var pwm = clamp(st.accelCmd / maxAccel * maxPwm, -maxPwm, maxPwm);
    var diff = (turn / 100) * turnGain;

    st.targetSpeed = targetSpeed;
    st.angleRef = angleRef;
    st.pwm = pwm;
    return {
      left: clamp(pwm + diff, -maxPwm, maxPwm),
      right: clamp(pwm - diff, -maxPwm, maxPwm)
    };
  }

  function plantStep(p, motors, dt) {
    var targetLeft = clamp(motors.left, -PWM_MAX, PWM_MAX);
    var targetRight = clamp(motors.right, -PWM_MAX, PWM_MAX);

    p.motorLeft += (targetLeft - p.motorLeft) * dt / PLANT.motorTauS;
    p.motorRight += (targetRight - p.motorRight) * dt / PLANT.motorTauS;

    var average = 0.5 * (p.motorLeft + p.motorRight);
    var differential = 0.5 * (p.motorLeft - p.motorRight);

    var accel = (average / PWM_MAX) * PLANT.maxAccelMps2 + p.disturbance;
    p.speed += (accel - PLANT.drag * p.speed) * dt;
    p.position += p.speed * dt;

    var pitchAccel = (PLANT.gravity / PLANT.lengthM) * Math.sin(p.pitch);
    pitchAccel -= (accel / PLANT.lengthM) * Math.cos(p.pitch);
    pitchAccel -= PLANT.pitchDamping * p.pitchRate;
    p.pitchRate += pitchAccel * dt;
    p.pitch += p.pitchRate * dt;

    p.yawRate = (differential / PWM_MAX) * PLANT.yawGainRadS;
    p.yaw += p.yawRate * dt;

    var load = Math.abs(average) / PWM_MAX;
    var drain = PLANT.batteryIdleDrainVs +
      (PLANT.batteryFullDrainVs - PLANT.batteryIdleDrainVs) * load;
    p.battery -= drain * dt;
    if (p.battery < 0) p.battery = 0;

    if (p.pitch > 1.45) {
      p.pitch = 1.45;
      p.pitchRate = 0;
    } else if (p.pitch < -1.45) {
      p.pitch = -1.45;
      p.pitchRate = 0;
    }
  }

  function f2(v) {
    var n = Number(v.toFixed(2));
    return (n === 0 ? 0 : n).toFixed(2);
  }

  function encodeTelemetry(st) {
    var s = sensors(st);
    var body = 'T' +
      ',ANG=' + f2(s.pitchDeg) +
      ',GY=' + f2(s.gyroDps) +
      ',SL=' + f2(s.speedMps) +
      ',SR=' + f2(s.speedMps) +
      ',BAT=' + f2(s.batteryV) +
      ',DST=' + (500.0).toFixed(1) +
      ',ACC=' + (0).toFixed(2) +
      ',FAULT=' + faultMask(st) +
      ',MODE=' + st.mode +
      ',ARM=' + (st.armed ? 1 : 0);
    return frame(body);
  }

  function step(st, dt) {
    if (dt === undefined) dt = DT;
    if (!(dt > 0)) dt = DT;
    st.t += dt;

    if (st.pendingArm) {
      var s0 = sensors(st);
      var ok = !st.latched.tilt && !st.latched.battery &&
        isFiniteNumber(s0.pitchDeg) && Math.abs(s0.pitchDeg) <= CONFIG.tiltLimitDeg &&
        isFiniteNumber(s0.batteryV) && s0.batteryV >= CONFIG.batteryMinV;
      st.armed = ok;
      st.pendingArm = false;
      emit(st, ok ? 'ok' : 'err', ok ? '$OK#' : '$ERR,ARM#');
    }

    safetyUpdate(st);

    var s = sensors(st);
    if (motionAllowed(st)) {
      var throttle = st.mode === 0 ? st.drive.throttle : 0;
      var turn = st.mode === 0 ? st.drive.turn : 0;
      st.motors = balanceUpdate(st, s, throttle, turn, dt);
    } else {
      st.motors.left = 0;
      st.motors.right = 0;
      st.pwm = 0;
      pidReset(st.pids.speed);
      pidReset(st.pids.angle);
    }

    if (st.autoReport && (st.t - st.telemetryAt) >= CONFIG.telemetryPeriodS) {
      st.lastTelemetry = encodeTelemetry(st);
      st.telemetryCount++;
      st.telemetryAt = st.t;
      emit(st, 'rx', st.lastTelemetry);
    }

    plantStep(st.plant, st.motors, dt);
  }

  function parseCommand(st, body) {
    var parts = body.split(',');
    if (parts[0] !== 'CMD') return false;
    var verb = parts[1];
    var args = parts.slice(2);

    function number(tag) {
      for (var i = 0; i < args.length; i++) {
        var m = /^([A-Z]+)=(-?\d+(?:\.\d+)?)$/.exec(args[i]);
        if (m && m[1] === tag) return parseFloat(m[2]);
      }
      return null;
    }

    if (verb === 'DRIVE') {
      var thr = number('THR');
      var turn = number('TURN');
      if (thr === null && turn === null) return false;
      if (thr !== null) st.drive.throttle = clamp(Math.round(thr), -100, 100);
      if (turn !== null) st.drive.turn = clamp(Math.round(turn), -100, 100);
    } else if (verb === 'STOP') {
      st.drive.throttle = 0;
      st.drive.turn = 0;
    } else if (verb === 'ARM') {
      st.pendingArm = true;
    } else if (verb === 'CLEAR') {
      st.latched.tilt = false;
      st.latched.battery = false;
      st.faults.tilt = false;
      st.faults.battery = false;
    } else if (verb === 'AUTO') {
      var value = number('AUTO');
      if (value === null && args.length) value = parseFloat(args[0]);
      if (value === null) return false;
      st.autoReport = value !== 0;
    } else if (verb === 'MODE') {
      var mode = number('MODE');
      if (mode === null && args.length) mode = parseFloat(args[0]);
      if (mode === null) return false;
      st.mode = clamp(Math.round(mode), 0, 19);
    } else if (verb === 'SETPID' || verb === 'GETPID' || verb === 'RESETPID' ||
               verb === 'CAL') {
      /* Accepted but not used by the demo page. */
    } else {
      return false;
    }

    st.lastCommandAt = st.t;
    return true;
  }

  /* Send one ASCII frame: CRC is appended, the body is parsed locally. */
  function send(st, body) {
    st.txCount++;
    var text = frame(body);
    var ok = parseCommand(st, body);
    emit(st, ok ? 'tx' : 'err', text);
    return ok;
  }

  function resetPlant(st) {
    st.plant.pitch = 0;
    st.plant.pitchRate = 0;
    st.plant.speed = 0;
    st.plant.position = 0;
    st.plant.yaw = 0;
    st.plant.yawRate = 0;
    st.plant.motorLeft = 0;
    st.plant.motorRight = 0;
    st.plant.disturbance = 0;
  }

  function forceAttitude(st, pitchDeg, rateDps) {
    st.plant.pitch = clamp(pitchDeg * DEG, -1.45, 1.45);
    st.plant.pitchRate = (rateDps || 0) * DEG;
  }

  function setBattery(st, voltage) {
    st.plant.battery = clamp(voltage, 0, 60);
  }

  global.BB8 = {
    DT: DT,
    PWM_MAX: PWM_MAX,
    CONFIG: CONFIG,
    PLANT: PLANT,
    FAULT: FAULT,
    FAULT_NAMES: FAULT_NAMES,
    clamp: clamp,
    crc8: crc8,
    frame: frame,
    createState: createState,
    step: step,
    send: send,
    sensors: sensors,
    faultMask: faultMask,
    faultName: faultName,
    motionAllowed: motionAllowed,
    resetPlant: resetPlant,
    forceAttitude: forceAttitude,
    setBattery: setBattery
  };
})(typeof window !== 'undefined' ? window : globalThis);