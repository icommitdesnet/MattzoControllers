(() => {
  // Values mirror the sensor pin type definitions in MLC_types.h.
  const LOCAL_SENSOR_PIN_TYPE = 0x00;
  const REMOTE_SENSOR_PIN_TYPE = 0x10;
  const VIRTUAL_SENSOR_PIN_TYPE = 0x11;
  const MCP23017_SENSOR_PIN_TYPE = 0x20;
  let limits = {};
  const fixedArrays = new Set([
    "switches[].sensorIndex",
    "speedometer.sensorIndex"
  ]);
  const sections = [
    { key: "settings", title: "Settings" },
    { key: "ports", title: "Hardware - Ports" },
    { key: "ports.sensors", title: "Sensors" },
    { key: "switches", title: "Switches" },
    { key: "signals", title: "Signals" },
    { key: "levelCrossing", title: "Level crossing" },
    { key: "bridge", title: "Bridge" },
    { key: "speedometer", title: "Speedometer" }
  ];
  const templates = {
    "ports.servos": { pin: 0, pinType: 0, detachAfterUsage: true },
    "ports.motors": { pin1: 0, pin2: 2, pinType: 0, straightRun_ms: 300, turnoutRun_ms: 300 },
    "ports.leds": { pin: 0, pinType: 0 },
    "ports.sensors": {
      pin: 0,
      pinType: LOCAL_SENSOR_PIN_TYPE,
      remoteMattzoControllerId: -1
    },
    switches: {
      rocRailPort: 1, servoIndex: -1, servo2Index: -1, servo2Reverse: false,
      motorIndex: -1, motor2Index: -1, triggerSensors: false, sensorIndex: [-1, -1]
    },
    signals: {
      signalRocrailPort: 0, aspectRocrailPort: [1, 2],
      aspectLEDPort: [0, 1], aspectLEDMapping: [[1, 0], [0, 1]],
      fadeLEDduration: 0, servoIndex: [-1, -1],
      aspectServoAngle: [[0, 0], [0, 0]], overshootSensorIndex: -1
    },
    "signals[].aspectRocrailPort": 1,
    "signals[].aspectLEDPort": 0,
    "signals[].aspectLEDMapping": [0, 0],
    "signals[].aspectLEDMapping[]": 0,
    "signals[].servoIndex": -1,
    "signals[].aspectServoAngle": [0, 0],
    "signals[].aspectServoAngle[]": 0,
    "levelCrossing.boomBarriers": {
      servoIndex: 0, isPrimaryBoom: true, angleUp: 90, angleDown: 0
    },
    "levelCrossing.lights": {
      ledIndex: 0, purpose: 0, flashingPeriod_ms: 500, phaseShift_ms: 0, fading: false
    },
    "levelCrossing.sensors": { sensorIndex: 0, track: 0, purpose: 0, orientation: 0 },
    "bridge.leaves": {
      servoIndex: 0, powerUp: 50, powerUp2: 0, powerDown: -50, powerDown2: 0,
      sensorDown: 0, sensorUp: 1, delayOpen_ms: 0, delayClose_ms: 0,
      maxOpeningTime_ms: 5000, maxClosingTime_ms: 5000,
      extraTimeAfterOpened_ms: 0, extraTimeAfterClosed_ms: 0
    }
  };
  const labels = {
    settings: "Controller settings",
    ports: "Hardware assignments",
    servos: "Servos",
    motors: "Motors",
    leds: "LEDs",
    sensors: "Sensors",
    remoteSensorsEnabled: "Enable remote sensors (MQTT feedback)",
    switches: "Switches",
    signals: "Signals",
    levelCrossing: "Level crossing",
    bridge: "Bridge",
    speedometer: "Speedometer",
    pin: "Pin number",
    detachAfterUsage: "Release servo after use",
    pin1: "GPIO pin 1",
    pin2: "GPIO pin 2",
    remoteMattzoControllerId: "Remote controller ID (MQTT bus)",
    rocRailPort: "Rocrail port",
    signalRocrailPort: "Signal Rocrail port",
    aspectRocrailPort: "Aspect Rocrail ports",
    aspectLEDPort: "LED indexes by aspect",
    aspectLEDMapping: "LED actions by aspect",
    aspectServoAngle: "Servo angles by aspect",
    servoIndex: "Servo actuator 1",
    servo2Index: "Servo actuator 2",
    servo2Reverse: "Reverse second servo",
    motorIndex: "Motor actuator 1",
    motor2Index: "Motor actuator 2",
    triggerSensors: "Use sensors for feedback",
    sensorIndex: "Sensor indexes",
    straightRun_ms: "Straight run time (ms)",
    turnoutRun_ms: "Turnout run time (ms)",
    signalRiverStop: "River stop LED index",
    signalRiverPrep: "River prepare LED index",
    signalRiverGo: "River go LED index",
    signalBlinkLight: "Blink LED index",
    sensorFullyDown: "Fully-down sensor index",
    sensorFullyUp: "Fully-up sensor index",
    bbClosingPeriod_ms: "Barrier closing period (ms)",
    bbClosingDelayPrimary_ms: "Primary barrier delay (ms)",
    bbClosingDelaySecondary_ms: "Secondary barrier delay (ms)",
    bbOpeningPeriod_ms: "Barrier opening period (ms)",
    trackReleaseTimeout_ms: "Track release timeout (ms)",
    timeOut_ms: "Measurement timeout (ms)",
    timeBetweenMeasurements_ms: "Time between measurements (ms)",
    timeToShowResults_ms: "Result display time (ms)"
  };
  const editor = document.getElementById("controller-config");
  const status = document.getElementById("controller-status");
  const saveButton = document.getElementById("save-controller-config");
  saveButton.disabled = true;
  let config;
  let hardware;
  let switchActuatorTypes = [];
  let activeSection = "ports";

  const clone = value => JSON.parse(JSON.stringify(value));
  const esp8266Pins = [
    { value: 16, label: "D0 (GPIO 16)" },
    { value: 5, label: "D1 (GPIO 5)" },
    { value: 4, label: "D2 (GPIO 4)" },
    { value: 0, label: "D3 (GPIO 0)" },
    { value: 2, label: "D4 (GPIO 2)" },
    { value: 14, label: "D5 (GPIO 14)" },
    { value: 12, label: "D6 (GPIO 12)" },
    { value: 13, label: "D7 (GPIO 13)" },
    { value: 15, label: "D8 (GPIO 15)" }
  ];
  const escapeHtml = value => String(value).replace(/[&<>"']/g, char => ({
    "&": "&amp;", "<": "&lt;", ">": "&gt;", "\"": "&quot;", "'": "&#39;"
  })[char]);
  const pathKey = path => path.replace(/\.\d+(?=\.|$)/g, "[]");
  const labelFor = key => labels[key] || key.replace(/([a-z])([A-Z])/g, "$1 $2").replace(/_/g, " ");
  const showStatus = (message, error = false) =>
    window.MattzoWebFramework.setStatus(status, message, error);
  const isSensorPath = path => /^ports\.sensors\.\d+\./.test(path);
  const isServoPath = path => /^ports\.servos\.\d+\./.test(path);
  const hardwareName = pinType => {
    if (pinType === 0) return "ESP8266";
    if (pinType >= MCP23017_SENSOR_PIN_TYPE && pinType < 0x40) {
      return `MCP23017 #${pinType - MCP23017_SENSOR_PIN_TYPE + 1}`;
    }
    if (pinType >= 0x40) return `PCA9685 #${pinType - 0x40 + 1}`;
    return `Unknown hardware type ${pinType}`;
  };
  function configureLimits(values) {
    const configuredLimits = {
      "ports.servos": values.servos,
      "ports.motors": values.motors,
      "ports.leds": values.leds,
      "ports.sensors": values.sensors,
      switches: values.switches,
      signals: values.signals,
      "signals[].aspectRocrailPort": values.signalAspects,
      "signals[].aspectLEDPort": values.signalLeds,
      "signals[].aspectLEDMapping": values.signalAspects,
      "signals[].aspectLEDMapping[]": values.signalLeds,
      "signals[].servoIndex": values.signalServos,
      "signals[].aspectServoAngle": values.signalServos,
      "signals[].aspectServoAngle[]": values.signalAspects,
      "levelCrossing.boomBarriers": values.levelCrossingBoomBarriers,
      "levelCrossing.lights": values.levelCrossingLeds,
      "levelCrossing.sensors": values.levelCrossingSensors,
      "levelCrossing.numTracks": values.levelCrossingTracks,
      "bridge.leaves": values.bridgeLeaves
    };
    if (Object.values(configuredLimits).some(limit =>
      !Number.isInteger(limit) || limit < 0
    )) {
      throw new Error("Firmware configuration limits are incomplete.");
    }
    limits = configuredLimits;
  }

  function fieldLabel(path, key) {
    if (key === "pinType") return isSensorPath(path) ? "Sensor type" : "Hardware";
    if (path.startsWith("ports.motors.") && (key === "pin1" || key === "pin2")) {
      return `${key === "pin1" ? "Pin 1" : "Pin 2"} on selected hardware`;
    }
    if (key === "pin" && path.startsWith("ports.")) {
      if (isSensorPath(path)) {
        const sensor = getAt(path.slice(0, path.lastIndexOf(".")));
        if (sensor.pinType === REMOTE_SENSOR_PIN_TYPE) return "Remote sensor address (MQTT addr)";
      }
      return "Pin on selected hardware";
    }
    return labelFor(key);
  }

  function referenceType(path) {
    if (/^switches\.\d+\.servo2?Index$/.test(path) ||
        /^signals\.\d+\.servoIndex\.\d+$/.test(path) ||
        /^levelCrossing\.boomBarriers\.\d+\.servoIndex$/.test(path) ||
        /^bridge\.leaves\.\d+\.servoIndex$/.test(path)) return "servos";
    if (/^switches\.\d+\.motor2?Index$/.test(path)) return "motors";
    if (/^switches\.\d+\.sensorIndex\.\d+$/.test(path) ||
        /^signals\.\d+\.overshootSensorIndex$/.test(path) ||
        /^levelCrossing\.sensorIndex(BoomsClosed|BoomsOpened|FlipSwitch)$/.test(path) ||
        /^levelCrossing\.sensors\.\d+\.sensorIndex$/.test(path) ||
        /^bridge\.sensorFully(Down|Up)$/.test(path) ||
        /^bridge\.leaves\.\d+\.sensor(Down|Up)$/.test(path) ||
        /^speedometer\.sensorIndex\.\d+$/.test(path)) return "sensors";
    if (/^signals\.\d+\.aspectLEDPort\.\d+$/.test(path) ||
        /^levelCrossing\.lights\.\d+\.ledIndex$/.test(path) ||
        /^bridge\.signal(RiverStop|RiverPrep|RiverGo|BlinkLight)$/.test(path)) return "leds";
    return null;
  }

  function switchActuatorType(item) {
    const hasServo = item.servoIndex >= 0 || item.servo2Index >= 0;
    const hasMotor = item.motorIndex >= 0 || item.motor2Index >= 0;
    if (hasServo && hasMotor) return "mixed";
    if (hasServo) return "servo";
    if (hasMotor) return "motor";
    return "";
  }

  function referenceRequired(path) {
    if (/^switches\.\d+\.sensorIndex\.\d+$/.test(path)) {
      const switchItem = getAt(path.split(".").slice(0, 2).join("."));
      return switchItem.triggerSensors;
    }
    return /^levelCrossing\.boomBarriers\.\d+\.servoIndex$/.test(path) ||
      /^levelCrossing\.lights\.\d+\.ledIndex$/.test(path) ||
      /^levelCrossing\.sensors\.\d+\.sensorIndex$/.test(path) ||
      /^bridge\.leaves\.\d+\.(servoIndex|sensorDown|sensorUp)$/.test(path) ||
      (/^speedometer\.sensorIndex\.\d+$/.test(path) && config.speedometer.enabled);
  }

  function portLabel(kind, item, index) {
    const number = index + 1;
    if (kind === "motors") {
      const pinLabel = item.pinType === 0 ? "GPIO" : "Pin";
      return `Motor ${number} - ${hardwareName(item.pinType)} - ${pinLabel} ${item.pin1}, ${pinLabel} ${item.pin2}`;
    }
    const typeLabel = { servos: "Servo", leds: "LED", sensors: "Sensor" }[kind];
    const type = item.pinType;
    if (kind === "sensors" && type === REMOTE_SENSOR_PIN_TYPE) {
      const source = item.remoteMattzoControllerId < 0 ?
        "controller not set" : `controller ${item.remoteMattzoControllerId}`;
      return `Sensor ${number} - Remote ${source} - Address ${item.pin}`;
    }
    if (kind === "sensors" && type === VIRTUAL_SENSOR_PIN_TYPE) {
      return `Sensor ${number} - Virtual - No hardware pin`;
    }
    const localPinType = kind === "sensors" ? LOCAL_SENSOR_PIN_TYPE : 0;
    let hardwareNameForPin;
    let pin;
    if (type === localPinType) {
      hardwareNameForPin = "ESP8266";
      pin = `GPIO ${item.pin}`;
    }
    else if (type >= MCP23017_SENSOR_PIN_TYPE && type < 0x40) {
      hardwareNameForPin = hardwareName(type);
      pin = `Pin ${item.pin}`;
    } else if (type >= 0x40) {
      hardwareNameForPin = hardwareName(type);
      pin = `Pin ${item.pin}`;
    } else {
      hardwareNameForPin = `Unknown hardware type ${type}`;
      pin = `Pin ${item.pin}`;
    }
    return `${typeLabel} ${number} - ${hardwareNameForPin} - ${pin}`;
  }

  function referenceOptions(kind, path) {
    const source = config.ports[kind];
    const items = kind === "sensors" && path.startsWith("speedometer.") ?
      source.map((item, index) => ({ item, index })).filter(
        entry => entry.item.pinType === LOCAL_SENSOR_PIN_TYPE
      ) :
      source.map((item, index) => ({ item, index }));
    const required = referenceRequired(path);
    const options = [{
      value: -1,
      label: required ? `Select ${kind.slice(0, -1)}...` : "Not assigned"
    }];
    items.forEach(({ item, index }) => options.push({
      value: index,
      label: portLabel(kind, item, index)
    }));
    return options;
  }
  const optionsHtml = (value, options) => {
    if (!options.some(option => option.value === value)) {
      options.unshift({ value, label: `Unsupported value (${value})` });
    }
    return options.map(option =>
      `<option value="${option.value}" ${option.value === value ? "selected" : ""}>${escapeHtml(option.label)}</option>`
    ).join("");
  };

  function pinOptionsFor(path, key) {
    if (!path.startsWith("ports.") ||
      !["pin", "pin1", "pin2"].includes(key)) return null;
    const port = getAt(path.slice(0, path.lastIndexOf(".")));
    if (isSensorPath(path) && port.pinType === REMOTE_SENSOR_PIN_TYPE) return null;
    if (port.pinType === LOCAL_SENSOR_PIN_TYPE) {
      return esp8266Pins.map(option => ({ ...option }));
    }
    if (port.pinType >= MCP23017_SENSOR_PIN_TYPE && port.pinType < 0x40) {
      return Array.from({ length: 16 }, (_, pin) => ({
        value: pin,
        label: `${pin < 8 ? "A" : "B"}${pin % 8} (${pin})`
      }));
    }
    if (port.pinType >= 0x40) {
      return Array.from({ length: 16 }, (_, pin) => ({
        value: pin,
        label: `Channel ${pin} (${pin})`
      }));
    }
    return null;
  }

  function optionsFor(value, path, key) {
    if (key === "pinType") {
      const isSensor = isSensorPath(path);
      const options = [{
        value: isSensor ? LOCAL_SENSOR_PIN_TYPE : 0,
        label: "ESP8266"
      }];
      if (isSensor) {
        options.push(
          { value: REMOTE_SENSOR_PIN_TYPE, label: "Remote sensor (MQTT)" },
          { value: VIRTUAL_SENSOR_PIN_TYPE, label: "Virtual sensor (internal)" }
        );
      }
      if (!isServoPath(path) && hardware.mcp23017.enabled) {
        for (let board = 0; board < hardware.mcp23017.boards; board++) {
          options.push({
            value: MCP23017_SENSOR_PIN_TYPE + board,
            label: `MCP23017 #${board + 1}`
          });
        }
      }
      if (!isSensorPath(path) && hardware.pca9685.enabled) {
        for (let board = 0; board < hardware.pca9685.boards; board++) {
          options.push({ value: 64 + board, label: `PCA9685 #${board + 1}` });
        }
      }
      return options;
    }
    if (key === "purpose" && path.startsWith("levelCrossing.lights.")) {
      return [{ value: 0, label: "Stop light" }, { value: 1, label: "Control signal" }];
    }
    if (key === "purpose" && path.startsWith("levelCrossing.sensors.")) {
      return [{ value: 0, label: "Inbound" }, { value: 1, label: "Outbound" }, { value: 2, label: "Both" }];
    }
    if (key === "orientation") {
      return [{ value: 0, label: "Plus side" }, { value: 1, label: "Minus side" }];
    }
    if (key === "speedUnit") {
      return [
        { value: 0, label: "Studs per second" },
        { value: 1, label: "Millimeters per second" },
        { value: 2, label: "Kilometers per hour" },
        { value: 3, label: "Miles per hour" }
      ];
    }
    if (key === "lengthUnit") {
      return [
        { value: 0, label: "No indication" }, { value: 1, label: "Studs" },
        { value: 2, label: "Millimeters" }, { value: 3, label: "Centimeters" },
        { value: 4, label: "Meters" }
      ];
    }
    if (key.startsWith("aspectLEDMapping") && typeof value === "number") {
      return [
        { value: -1, label: "No change" }, { value: 0, label: "Off" },
        { value: 1, label: "On" }, { value: 2, label: "Blink" },
        { value: 3, label: "Blink (alternate)" }, { value: 4, label: "Flash" },
        { value: 5, label: "Flash (alternate)" }
      ];
    }
    return null;
  }

  function getAt(path) {
    return path.split(".").reduce((value, key) => value[key], config);
  }

  function setAt(path, value) {
    const parts = path.split(".");
    const key = parts.pop();
    const parent = parts.reduce((result, part) => result[part], config);
    parent[key] = value;
  }

  function inputFor(value, path, key) {
    const title = escapeHtml(fieldLabel(path, key));
    if (typeof value === "boolean") {
      return `<label class="field check"><input type="checkbox" data-path="${path}" ${value ? "checked" : ""}> ${title}</label>`;
    }
    const reference = referenceType(path);
    if (reference) {
      return `<label class="field">${title}<select data-path="${path}">${optionsHtml(value, referenceOptions(reference, path))}</select></label>`;
    }
    const pinOptions = pinOptionsFor(path, key);
    if (pinOptions) {
      return `<label class="field">${title}<select data-path="${path}">${optionsHtml(value, pinOptions)}</select></label>`;
    }
    const options = optionsFor(value, path, key);
    if (options) {
      return `<label class="field">${title}<select data-path="${path}">${optionsHtml(value, options)}</select></label>`;
    }
    const type = typeof value === "number" ? "number" : "text";
    const step = type === "number" ? ' step="1"' : "";
    let range = "";
    if (path === "levelCrossing.numTracks") {
      range = ` min="0" max="${limits[path]}"`;
    } else if (key === "remoteMattzoControllerId" && isSensorPath(path)) {
      range = ' min="0" max="65535"';
    } else if (key === "pin" && isSensorPath(path) &&
      getAt(path.slice(0, path.lastIndexOf("."))).pinType === REMOTE_SENSOR_PIN_TYPE) {
      range = ' min="0" max="127"';
    } else if ((key === "pin1" || key === "pin2") && path.startsWith("ports.motors.")) {
      const motor = getAt(path.slice(0, path.lastIndexOf(".")));
      range = motor.pinType === 0 ? ' min="0" max="16"' : ' min="0" max="15"';
    } else if (key === "pin" && path.startsWith("ports.")) {
      const port = getAt(path.slice(0, path.lastIndexOf(".")));
      range = port.pinType === 0 ? ' min="0" max="16"' : ' min="0" max="15"';
    }
    return `<label class="field">${title}<input type="${type}"${step}${range} data-path="${path}" value="${escapeHtml(value)}"></label>`;
  }

  function renderObject(value, path) {
    let entries = Object.entries(value);
    const switchMatch = /^switches\.(\d+)$/.exec(path);
    if (switchMatch) {
      const index = Number(switchMatch[1]);
      const actuatorType = switchActuatorTypes[index] ?? switchActuatorType(value);
      entries = entries.filter(([key]) => {
        if (["servoIndex", "servo2Index", "servo2Reverse"].includes(key)) return actuatorType === "servo";
        if (["motorIndex", "motor2Index"].includes(key)) return actuatorType === "motor";
        return true;
      });
      const typeSelector = `<label class="field">Actuator type<select data-action="switch-actuator-type" data-index="${index}"><option value="" disabled ${actuatorType !== "servo" && actuatorType !== "motor" ? "selected" : ""}>Choose one type</option><option value="servo" ${actuatorType === "servo" ? "selected" : ""}>Servos (up to 2)</option><option value="motor" ${actuatorType === "motor" ? "selected" : ""}>Motors (up to 2)</option></select></label>`;
      const warning = actuatorType === "mixed" ?
        `<p class="status error">This switch has both servo and motor assignments. Choose one type; assignments of the other type will be cleared.</p>` : "";
      return `<div class="fields">${typeSelector}${warning}${entries.map(([key, child]) =>
        renderValue(child, `${path}.${key}`, key)
      ).join("")}</div>`;
    } else if (/^ports\.(servos|leds)\.\d+$/.test(path)) {
      const order = ["pinType", "pin", "detachAfterUsage"];
      entries = order.map(key => entries.find(entry => entry[0] === key)).filter(Boolean)
        .concat(entries.filter(([key]) => !order.includes(key)));
    } else if (/^ports\.motors\.\d+$/.test(path)) {
      const order = ["pinType", "pin1", "pin2"];
      entries = order.map(key => entries.find(entry => entry[0] === key)).filter(Boolean)
        .concat(entries.filter(([key]) => !order.includes(key)));
    } else if (/^ports\.sensors\.\d+$/.test(path)) {
      const sensorType = value.pinType;
      entries = entries.filter(([key]) =>
        key !== "remoteMattzoControllerId" || sensorType === REMOTE_SENSOR_PIN_TYPE
      ).filter(([key]) =>
        key !== "pin" || sensorType !== VIRTUAL_SENSOR_PIN_TYPE
      );
      const order = ["pinType", "pin", "remoteMattzoControllerId"];
      entries = order.map(key => entries.find(entry => entry[0] === key)).filter(Boolean)
        .concat(entries.filter(([key]) => !order.includes(key)));
    }
    return `<div class="fields">${entries.map(([key, child]) =>
      renderValue(child, path ? `${path}.${key}` : key, key)
    ).join("")}</div>`;
  }

  function renderValue(value, path, key) {
    if (Array.isArray(value)) {
      const schema = pathKey(path);
      const fixed = fixedArrays.has(schema);
      const maximum = limits[schema] || (fixed ? value.length : 16);
      const children = value.map((item, index) => {
        const itemPath = `${path}.${index}`;
        const remove = fixed ? "" :
          `<button type="button" class="secondary" data-action="remove" data-path="${path}" data-index="${index}">Remove</button>`;
        let rendered;
        if (item !== null && typeof item === "object" && !Array.isArray(item)) {
          const portKind = path.startsWith("ports.") ? path.slice("ports.".length) : null;
          const title = portKind ? portLabel(portKind, item, index) : `${labelFor(key)} ${index + 1}`;
          rendered = `<details class="array-entry"><summary>${escapeHtml(title)}</summary>${renderObject(item, itemPath)}${remove}</details>`;
        } else {
          rendered = `${item !== null && typeof item === "object" ?
            renderValue(item, itemPath, key) : inputFor(item, itemPath, `${key} ${index + 1}`)}${remove}`;
        }
        return `<div class="array-item">${rendered}</div>`;
      }).join("");
      let add = "";
      if (!fixed && value.length < maximum) {
        if (path === "switches") {
          add = `<div class="actions"><button type="button" data-action="add-servo-switch">Add switch + servo</button><button type="button" class="secondary" data-action="add-motor-switch">Add switch + motor</button></div>`;
        } else {
          add = `<button type="button" data-action="add" data-path="${path}">Add ${escapeHtml(labelFor(key).replace(/s$/, ""))}</button>`;
        }
      }
      return `<fieldset class="array"><legend>${escapeHtml(labelFor(key))} (${value.length}/${maximum})</legend>${children}${add}</fieldset>`;
    }
    if (value !== null && typeof value === "object") {
      return `<details class="object" open><summary>${escapeHtml(labelFor(key))}</summary>${renderObject(value, path)}</details>`;
    }
    return inputFor(value, path, key);
  }

  function defaultItem(path, array) {
    const schema = pathKey(path);
    if (schema === "ports.servos") {
      const previous = array[array.length - 1];
      return { pin: nextPin(previous), pinType: previous ? previous.pinType : 0, detachAfterUsage: true };
    }
    if (schema === "ports.leds") {
      const previous = array[array.length - 1];
      return { pin: nextPin(previous), pinType: previous ? previous.pinType : 0 };
    }
    if (schema === "ports.sensors") {
      const previous = [...array].reverse().find(sensor =>
        sensor.pinType !== REMOTE_SENSOR_PIN_TYPE &&
        sensor.pinType !== VIRTUAL_SENSOR_PIN_TYPE
      );
      return {
        pin: nextPin(previous),
        pinType: LOCAL_SENSOR_PIN_TYPE,
        remoteMattzoControllerId: -1
      };
    }
    if (schema === "ports.motors") {
      const previous = array[array.length - 1];
      if (!previous) return clone(templates[schema]);
      return {
        pin1: nextPin({ pin: previous.pin1, pinType: previous.pinType }),
        pin2: nextPin({ pin: previous.pin2, pinType: previous.pinType }),
        pinType: previous.pinType,
        straightRun_ms: 300,
        turnoutRun_ms: 300
      };
    }
    if (templates[schema] !== undefined) return clone(templates[schema]);
    if (array.length) {
      const previous = array[array.length - 1];
      return typeof previous === "number" ? previous + 1 : clone(previous);
    }
    return 0;
  }

  function nextPin(previous) {
    if (!previous) return 0;
    const maximum = previous.pinType === REMOTE_SENSOR_PIN_TYPE ? 127 :
      previous.pinType === LOCAL_SENSOR_PIN_TYPE ? 16 : 15;
    return previous.pin >= maximum ? 0 : previous.pin + 1;
  }

  function nextRocRailPort() {
    return config.switches.reduce((maximum, item) => Math.max(maximum, item.rocRailPort), 0) + 1;
  }

  function portReferences(path, index) {
    const references = [];
    const add = (value, label) => {
      if (value === index) references.push(label);
    };
    if (path === "ports.servos") {
      config.switches.forEach((item, i) => {
        add(item.servoIndex, `switch ${i + 1}`);
        add(item.servo2Index, `switch ${i + 1}`);
      });
      config.signals.forEach((item, i) => item.servoIndex.forEach(value => add(value, `signal ${i + 1}`)));
      config.levelCrossing.boomBarriers.forEach((item, i) => add(item.servoIndex, `level-crossing barrier ${i + 1}`));
      config.bridge.leaves.forEach((item, i) => add(item.servoIndex, `bridge leaf ${i + 1}`));
    } else if (path === "ports.motors") {
      config.switches.forEach((item, i) => {
        add(item.motorIndex, `switch ${i + 1}`);
        add(item.motor2Index, `switch ${i + 1}`);
      });
    } else if (path === "ports.leds") {
      config.signals.forEach((item, i) => item.aspectLEDPort.forEach(value => add(value, `signal ${i + 1}`)));
      config.levelCrossing.lights.forEach((item, i) => add(item.ledIndex, `level-crossing light ${i + 1}`));
      ["signalRiverStop", "signalRiverPrep", "signalRiverGo", "signalBlinkLight"].forEach(key =>
        add(config.bridge[key], "bridge"));
    } else if (path === "ports.sensors") {
      config.switches.forEach((item, i) => item.sensorIndex.forEach(value => add(value, `switch ${i + 1}`)));
      config.signals.forEach((item, i) => add(item.overshootSensorIndex, `signal ${i + 1}`));
      ["sensorIndexBoomsClosed", "sensorIndexBoomsOpened", "sensorIndexFlipSwitch"].forEach(key =>
        add(config.levelCrossing[key], "level crossing"));
      config.levelCrossing.sensors.forEach((item, i) => add(item.sensorIndex, `level-crossing assignment ${i + 1}`));
      ["sensorFullyDown", "sensorFullyUp"].forEach(key => add(config.bridge[key], "bridge"));
      config.bridge.leaves.forEach((item, i) => {
        add(item.sensorDown, `bridge leaf ${i + 1}`);
        add(item.sensorUp, `bridge leaf ${i + 1}`);
      });
      if (config.speedometer.enabled) config.speedometer.sensorIndex.forEach(value => add(value, "speedometer"));
    }
    return references;
  }

  function shiftPortReferences(path, index) {
    const shift = (object, key) => {
      if (object[key] > index) object[key]--;
    };
    if (path === "ports.servos") {
      config.switches.forEach(item => {
        shift(item, "servoIndex");
        shift(item, "servo2Index");
      });
      config.signals.forEach(item => item.servoIndex.forEach((_, i) => {
        if (item.servoIndex[i] > index) item.servoIndex[i]--;
      }));
      config.levelCrossing.boomBarriers.forEach(item => shift(item, "servoIndex"));
      config.bridge.leaves.forEach(item => shift(item, "servoIndex"));
    } else if (path === "ports.motors") {
      config.switches.forEach(item => {
        shift(item, "motorIndex");
        shift(item, "motor2Index");
      });
    } else if (path === "ports.leds") {
      config.signals.forEach(item => item.aspectLEDPort.forEach((_, i) => {
        if (item.aspectLEDPort[i] > index) item.aspectLEDPort[i]--;
      }));
      config.levelCrossing.lights.forEach(item => shift(item, "ledIndex"));
      ["signalRiverStop", "signalRiverPrep", "signalRiverGo", "signalBlinkLight"].forEach(key =>
        shift(config.bridge, key));
    } else if (path === "ports.sensors") {
      config.switches.forEach(item => item.sensorIndex.forEach((_, i) => {
        if (item.sensorIndex[i] > index) item.sensorIndex[i]--;
      }));
      config.signals.forEach(item => shift(item, "overshootSensorIndex"));
      ["sensorIndexBoomsClosed", "sensorIndexBoomsOpened", "sensorIndexFlipSwitch"].forEach(key =>
        shift(config.levelCrossing, key));
      config.levelCrossing.sensors.forEach(item => shift(item, "sensorIndex"));
      ["sensorFullyDown", "sensorFullyUp"].forEach(key => shift(config.bridge, key));
      config.bridge.leaves.forEach(item => {
        shift(item, "sensorDown");
        shift(item, "sensorUp");
      });
      config.speedometer.sensorIndex.forEach((value, i) => {
        if (value > index) config.speedometer.sensorIndex[i]--;
      });
    }
  }

  function addSwitch(withServo) {
    if (config.switches.length >= limits.switches) {
      showStatus("The firmware switch limit has been reached.", true);
      return;
    }
    let servoIndex = -1;
    let motorIndex = -1;
    if (withServo) {
      if (config.ports.servos.length >= limits["ports.servos"]) {
        showStatus("No servo slots remain.", true);
        return;
      }
      servoIndex = config.ports.servos.length;
      config.ports.servos.push(defaultItem("ports.servos", config.ports.servos));
    } else {
      if (config.ports.motors.length >= limits["ports.motors"]) {
        showStatus("No motor slots remain.", true);
        return;
      }
      motorIndex = config.ports.motors.length;
      config.ports.motors.push(defaultItem("ports.motors", config.ports.motors));
    }
    config.switches.push({
      rocRailPort: nextRocRailPort(), servoIndex, servo2Index: -1,
      servo2Reverse: false, motorIndex, motor2Index: -1,
      triggerSensors: false, sensorIndex: [-1, -1]
    });
    switchActuatorTypes.push(withServo ? "servo" : "motor");
    render();
    showStatus(withServo ? "Added a servo and linked it to the new switch." : "Added a motor and linked it to the new switch.");
  }

  function render() {
    const section = sections.find(item => item.key === activeSection) || sections[0];
    const content = section.key === "ports" ?
      renderObject({
        servos: config.ports.servos,
        motors: config.ports.motors,
        leds: config.ports.leds
      }, "ports") :
      renderValue(getAt(section.key), section.key, section.key.split(".").pop());
    const sensorHelp = section.key === "ports.sensors" ?
      `<p>Remote sensors match MQTT feedback's controller ID (<code>bus</code>) and address (<code>addr</code>), with no local pin. Virtual sensors are triggered internally and need no hardware assignment. Enable remote sensors in Settings to receive MQTT feedback.</p>` : "";
    const pinHelp = section.key === "ports" || section.key === "ports.sensors" ?
      `<p>ESP8266 pins use D0-D8 labels with their GPIO numbers. MCP23017 pins A0-A7 map to 0-7 and B0-B7 to 8-15. PCA9685 channels are numbered 0-15.</p>` : "";
    editor.innerHTML =
      `<nav class="navigation" aria-label="Controller configuration sections">${sections.map(item =>
        `<button type="button" class="${item.key === section.key ? "active" : ""}" data-action="section" data-section="${item.key}" aria-pressed="${item.key === section.key}">${escapeHtml(item.title)}</button>`
      ).join("")}</nav><h2 class="section-title">${escapeHtml(section.title)}</h2>${pinHelp}${sensorHelp}` +
      content;
  }

  editor.addEventListener("change", event => {
    const target = event.target;
    if (target.dataset.action === "switch-actuator-type") {
      const index = Number(target.dataset.index);
      const actuatorType = target.value;
      if (!Number.isInteger(index) || !config.switches[index] ||
        (actuatorType !== "servo" && actuatorType !== "motor")) return;
      const item = config.switches[index];
      switchActuatorTypes[index] = actuatorType;
      if (actuatorType === "servo") {
        item.motorIndex = -1;
        item.motor2Index = -1;
      } else {
        item.servoIndex = -1;
        item.servo2Index = -1;
        item.servo2Reverse = false;
      }
      render();
      showStatus("Unsaved changes.");
      return;
    }
    if (!target.dataset.path) return;
    const oldValue = getAt(target.dataset.path);
    const value = target.type === "checkbox" ? target.checked :
      typeof oldValue === "number" ? Number(target.value) : target.value;
    if (typeof value === "number" && !Number.isFinite(value)) {
      showStatus("Enter a valid number.", true);
      target.value = oldValue;
      return;
    }
    setAt(target.dataset.path, value);
    if (target.dataset.path.endsWith(".pinType")) {
      if (isSensorPath(target.dataset.path)) {
        const sensor = getAt(target.dataset.path.slice(0, target.dataset.path.lastIndexOf(".")));
        if (value === VIRTUAL_SENSOR_PIN_TYPE) {
          sensor.pin = -1;
          sensor.remoteMattzoControllerId = -1;
        } else {
          const maximum = value === REMOTE_SENSOR_PIN_TYPE ? 127 :
            value === LOCAL_SENSOR_PIN_TYPE ? 16 : 15;
          if (sensor.pin < 0 || sensor.pin > maximum) sensor.pin = 0;
          if (value !== REMOTE_SENSOR_PIN_TYPE) sensor.remoteMattzoControllerId = -1;
        }
      } else {
        const port = getAt(target.dataset.path.slice(0, target.dataset.path.lastIndexOf(".")));
        const maximum = value === 0 ? 16 : 15;
        if (target.dataset.path.startsWith("ports.motors.")) {
          if (port.pin1 > maximum) port.pin1 = 0;
          if (port.pin2 > maximum) port.pin2 = 1;
        } else if (port.pin > maximum) {
          port.pin = 0;
        }
      }
      render();
    }
    showStatus("Unsaved changes.");
  });

  editor.addEventListener("click", event => {
    const button = event.target.closest("button[data-action]");
    if (!button) return;
    const { action, path, index } = button.dataset;
    if (action === "section") {
      activeSection = button.dataset.section;
      render();
      return;
    }
    if (action === "add-servo-switch") return addSwitch(true);
    if (action === "add-motor-switch") return addSwitch(false);
    const array = getAt(path);
    if (action === "add") {
      array.push(defaultItem(path, array));
      if (path === "levelCrossing.sensors") {
        config.levelCrossing.numTracks = Math.max(config.levelCrossing.numTracks, 1);
      }
    }
    if (action === "remove") {
      const itemIndex = Number(index);
      if (path === "switches") switchActuatorTypes.splice(itemIndex, 1);
      if (path.startsWith("ports.")) {
        const references = portReferences(path, itemIndex);
        if (references.length) {
          showStatus(`Cannot remove this hardware assignment; it is referenced by ${references.join(", ")}. Update those references first.`, true);
          return;
        }
        shiftPortReferences(path, itemIndex);
      }
      array.splice(itemIndex, 1);
    }
    render();
    showStatus("Unsaved changes.");
  });

  saveButton.addEventListener("click", async () => {
    const invalidActuatorSwitch = config.switches.findIndex(item =>
      switchActuatorType(item) === "mixed" || switchActuatorType(item) === ""
    );
    if (invalidActuatorSwitch !== -1) {
      showStatus(`Switch ${invalidActuatorSwitch + 1} must have one or two actuators of a single type.`, true);
      return;
    }
    const hasRemoteSensors = config.ports.sensors.some(sensor =>
      sensor.pinType === REMOTE_SENSOR_PIN_TYPE
    );
    if (hasRemoteSensors && !config.settings.remoteSensorsEnabled) {
      showStatus("Enable remote sensors in Settings before saving remote sensor assignments.", true);
      return;
    }
    const unconfiguredRemoteSensor = config.ports.sensors.findIndex(sensor =>
      sensor.pinType === REMOTE_SENSOR_PIN_TYPE &&
      (sensor.pin < 0 || sensor.remoteMattzoControllerId < 0)
    );
    if (unconfiguredRemoteSensor !== -1) {
      showStatus(`Set the remote controller ID and sensor address for Sensor ${unconfiguredRemoteSensor + 1}.`, true);
      return;
    }
    const body = JSON.stringify(config);
    if (body.length > 20000) {
      showStatus("Configuration exceeds the 20 KB upload limit.", true);
      return;
    }
    showStatus("Validating and saving...");
    try {
      const response = await fetch("/save-controller-config", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body
      });
      const responseBody = await response.text();
      const message = new DOMParser().parseFromString(responseBody, "text/html").body.textContent.trim();
      showStatus(response.ok ? "Saved. The controller will restart." : `Save failed: ${message}`, !response.ok);
    } catch (error) {
      showStatus(`Save failed: ${error.message}`, true);
    }
  });

  Promise.all([
    fetch("/config/controller_config.json").then(response => {
      if (!response.ok) throw new Error("Could not load controller configuration.");
      return response.json();
    }),
    fetch("/about/data").then(response => {
      if (!response.ok) throw new Error("Could not load compiled hardware information.");
      return response.json();
    })
  ])
    .then(([value, about]) => {
      hardware = about.hardware;
      if (!hardware ||
        !hardware.pca9685 ||
        typeof hardware.pca9685.enabled !== "boolean" ||
        !Number.isInteger(hardware.pca9685.boards) || hardware.pca9685.boards < 0 ||
        !hardware.mcp23017 ||
        typeof hardware.mcp23017.enabled !== "boolean" ||
        !Number.isInteger(hardware.mcp23017.boards) || hardware.mcp23017.boards < 0) {
        throw new Error("Compiled hardware information is incomplete.");
      }
      configureLimits(about.limits || {});
      config = value;
      switchActuatorTypes = config.switches.map(switchActuatorType);
      config.ports.motors.forEach(motor => {
        if (typeof motor.pinType !== "number") motor.pinType = 0;
      });
      render();
      saveButton.disabled = false;
      showStatus("Loaded. Changes are saved only after validation.");
    })
    .catch(error => showStatus(error.message, true));
})();
